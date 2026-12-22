#include "NetworkService.hpp"

#include <ESP8266mDNS.h>
#include <cstring>

extern "C" {
#include <user_interface.h>
}

namespace {

constexpr uint32_t kConnectTimeoutMs = 15000;
constexpr uint32_t kReconnectIntervalMs = 30000;
constexpr uint32_t kApRetryTimeoutMs = 5UL * 60UL * 1000UL;
constexpr byte kDnsPort = 53;

bool readStoredCredentials(char* ssidOut, size_t ssidCap, char* passOut, size_t passCap) {
  station_config conf{};
  if (!wifi_station_get_config_default(&conf)) {
    if (ssidOut && ssidCap > 0) ssidOut[0] = '\0';
    if (passOut && passCap > 0) passOut[0] = '\0';
    return false;
  }
  if (ssidOut && ssidCap > 0) {
    size_t n = strnlen(reinterpret_cast<const char*>(conf.ssid), sizeof(conf.ssid));
    if (n >= ssidCap) n = ssidCap - 1;
    memcpy(ssidOut, conf.ssid, n);
    ssidOut[n] = '\0';
  }
  if (passOut && passCap > 0) {
    size_t n = strnlen(reinterpret_cast<const char*>(conf.password), sizeof(conf.password));
    if (n >= passCap) n = passCap - 1;
    memcpy(passOut, conf.password, n);
    passOut[n] = '\0';
  }
  return ssidOut && ssidOut[0] != '\0';
}

}  // namespace

NetworkService::NetworkService()
    : apMode_(false),
      hasSavedCredentials_(false),
      mdnsStarted_(false),
      lastReconnectMs_(0),
      apStartMs_(0) {}

void NetworkService::begin(const WifiConfig& config, std::function<void()> tickCallback) {
  config_ = config;
  apMode_ = false;
  hasSavedCredentials_ = false;
  mdnsStarted_ = false;

  // Keep persistence off during routine WiFi operations so we don't wear out
  // flash or accidentally erase saved STA credentials when entering AP mode.
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);

  char ssid[33];
  char password[65];
  if (!readStoredCredentials(ssid, sizeof(ssid), password, sizeof(password))) {
    Serial.println(F("[net] no saved SSID in flash, starting AP"));
    startApMode(false);
    return;
  }

  hasSavedCredentials_ = true;
  Serial.printf("[net] connecting to '%s'...\n", ssid);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  if (config_.hostname[0] != '\0') {
    WiFi.hostname(config_.hostname);
  }
  WiFi.begin(ssid, password);

  uint32_t startMs = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - startMs) < kConnectTimeoutMs) {
    if (tickCallback) {
      tickCallback();
    }
    delay(20);
    yield();
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[net] connected! IP=%s\n", WiFi.localIP().toString().c_str());
    if (config_.hostname[0] != '\0' && MDNS.begin(config_.hostname)) {
      MDNS.addService("http", "tcp", 80);
      mdnsStarted_ = true;
    }
  } else {
    Serial.printf("[net] STA timeout (status=%d), starting AP\n", static_cast<int>(WiFi.status()));
    startApMode(true);
  }
}

bool NetworkService::saveCredentials(const char* ssid, const char* password) {
  if (!ssid || ssid[0] == '\0') {
    return false;
  }

  station_config conf{};
  size_t ssidLen = strlen(ssid);
  if (ssidLen > sizeof(conf.ssid)) {
    ssidLen = sizeof(conf.ssid);
  }
  memcpy(conf.ssid, ssid, ssidLen);

  if (password) {
    size_t passLen = strlen(password);
    if (passLen > sizeof(conf.password)) {
      passLen = sizeof(conf.password);
    }
    memcpy(conf.password, password, passLen);
  }

  // Write directly to the ESP8266 SDK non-volatile flash config without
  // tearing down SoftAP before the HTTP response is sent.
  WiFi.persistent(true);
  bool ok = wifi_station_set_config(&conf);
  WiFi.persistent(false);

  Serial.printf("[net] %s credentials for '%s' in flash\n",
                ok ? "saved" : "failed to save", ssid);
  return ok;
}

void NetworkService::clearCredentials() {
  station_config conf{};
  WiFi.persistent(true);
  wifi_station_set_config(&conf);
  WiFi.persistent(false);
  Serial.println(F("[net] cleared saved Wi-Fi credentials from flash"));
}

String NetworkService::savedSsid() const {
  char ssid[33];
  if (!readStoredCredentials(ssid, sizeof(ssid), nullptr, 0)) {
    return String();
  }
  return String(ssid);
}

void NetworkService::startApMode(bool hasSavedCredentials) {
  apMode_ = true;
  hasSavedCredentials_ = hasSavedCredentials;
  apStartMs_ = millis();
  WiFi.disconnect(false);
  WiFi.mode(WIFI_AP_STA);
  IPAddress apIp(192, 168, 4, 1);
  IPAddress netmask(255, 255, 255, 0);
  WiFi.softAPConfig(apIp, apIp, netmask);
  WiFi.softAP(apSsid());
  dnsServer_.start(kDnsPort, "*", apIp);
  Serial.printf("[net] AP started: %s (192.168.4.1)%s\n", apSsid(),
                hasSavedCredentials_ ? " [auto-retry enabled]" : "");
}

void NetworkService::loop(uint32_t nowMs) {
  if (apMode_) {
    dnsServer_.processNextRequest();
    if (hasSavedCredentials_) {
      if (WiFi.softAPgetStationNum() > 0) {
        // Defer retry while a user is connected to the setup AP.
        apStartMs_ = nowMs;
      } else if ((nowMs - apStartMs_) >= kApRetryTimeoutMs) {
        Serial.println(F("[net] AP fallback timeout, rebooting to retry Wi-Fi..."));
        delay(100);
        ESP.restart();
      }
    }
    return;
  }

  if (WiFi.status() == WL_CONNECTED) {
    if (mdnsStarted_) {
      MDNS.update();
    }
  } else if ((nowMs - lastReconnectMs_) >= kReconnectIntervalMs) {
    lastReconnectMs_ = nowMs;
    WiFi.reconnect();
  }
}

bool NetworkService::isConnected() const {
  return !apMode_ && WiFi.status() == WL_CONNECTED;
}

String NetworkService::ip() const {
  if (apMode_) {
    return WiFi.softAPIP().toString();
  }
  if (WiFi.status() == WL_CONNECTED) {
    return WiFi.localIP().toString();
  }
  return "0.0.0.0";
}

int NetworkService::rssi() const {
  if (apMode_ || WiFi.status() != WL_CONNECTED) return 0;
  return WiFi.RSSI();
}

void NetworkService::scanNetworksJson(JsonArray& out) const {
  int n = WiFi.scanNetworks(false, false);
  for (int i = 0; i < n && i < 15; ++i) {
    JsonObject item = out.createNestedObject();
    item["ssid"] = WiFi.SSID(i);
    item["rssi"] = WiFi.RSSI(i);
    item["open"] = (WiFi.encryptionType(i) == ENC_TYPE_NONE);
  }
  WiFi.scanDelete();
}
