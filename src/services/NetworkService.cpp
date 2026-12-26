#include "NetworkService.hpp"

#include <ESP8266mDNS.h>
#include <cstdio>
#include <cstring>

#include "util/Log.hpp"
#include "util/StrUtil.hpp"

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

void formatIPAddress(const IPAddress& addr, char* out, size_t cap) {
  if (!out || cap == 0) return;
  snprintf_P(out, cap, PSTR("%u.%u.%u.%u"), addr[0], addr[1], addr[2], addr[3]);
}

}  // namespace

NetworkService::NetworkService()
    : config_(nullptr),
      apMode_(false),
      hasSavedCredentials_(false),
      mdnsStarted_(false),
      lastReconnectMs_(0),
      apStartMs_(0) {}

void NetworkService::begin(const WifiConfig& config, TickCallback tickCallback) {
  config_ = &config;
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
    LOGLN("[net] no saved SSID in flash, starting AP");
    startApMode(false);
    return;
  }

  hasSavedCredentials_ = true;
  LOGF("[net] connecting to '%s'...\n", ssid);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  if (config_->hostname[0] != '\0') {
    WiFi.hostname(config_->hostname);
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
    char ipBuf[16];
    formatIPAddress(WiFi.localIP(), ipBuf, sizeof(ipBuf));
    LOGF("[net] connected! IP=%s\n", ipBuf);
    if (config_->hostname[0] != '\0' && MDNS.begin(config_->hostname)) {
      MDNS.addService("http", "tcp", 80);
      mdnsStarted_ = true;
    }
  } else {
    LOGF("[net] STA timeout (status=%d), starting AP\n", static_cast<int>(WiFi.status()));
    startApMode(true);
  }
}

void NetworkService::onConfigChanged() {
  if (!config_ || config_->hostname[0] == '\0' || apMode_) {
    return;
  }
  WiFi.hostname(config_->hostname);
  if (WiFi.status() == WL_CONNECTED) {
    if (mdnsStarted_) {
      MDNS.end();
      mdnsStarted_ = false;
    }
    if (MDNS.begin(config_->hostname)) {
      MDNS.addService("http", "tcp", 80);
      mdnsStarted_ = true;
    }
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

  LOGF("[net] %s credentials for '%s' in flash\n",
       ok ? "saved" : "failed to save", ssid);
  return ok;
}

void NetworkService::clearCredentials() {
  station_config conf{};
  WiFi.persistent(true);
  wifi_station_set_config(&conf);
  WiFi.persistent(false);
  LOGLN("[net] cleared saved Wi-Fi credentials from flash");
}

bool NetworkService::getSavedSsid(char* out, size_t cap) const {
  return readStoredCredentials(out, cap, nullptr, 0);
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
  LOGF("[net] AP started: %s (192.168.4.1)%s\n", apSsid(),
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
        LOGLN("[net] AP fallback timeout, rebooting to retry Wi-Fi...");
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

void NetworkService::formatIp(char* out, size_t cap) const {
  if (apMode_) {
    formatIPAddress(WiFi.softAPIP(), out, cap);
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    formatIPAddress(WiFi.localIP(), out, cap);
    return;
  }
  copyStr(out, cap, "0.0.0.0");
}

int NetworkService::rssi() const {
  if (apMode_ || WiFi.status() != WL_CONNECTED) return 0;
  return WiFi.RSSI();
}

WifiScanState NetworkService::pollScanNetworksJson(JsonArray& out) const {
  int8_t res = WiFi.scanComplete();
  if (res == WIFI_SCAN_RUNNING) {
    return WifiScanState::Scanning;
  }
  if (res == WIFI_SCAN_FAILED) {
    int8_t started = WiFi.scanNetworks(true, false);
    return (started == WIFI_SCAN_RUNNING) ? WifiScanState::Scanning : WifiScanState::Failed;
  }

  for (int i = 0; i < res && i < 15; ++i) {
    JsonObject item = out.createNestedObject();
    item[F("ssid")] = WiFi.SSID(i);
    item[F("rssi")] = WiFi.RSSI(i);
    item[F("open")] = (WiFi.encryptionType(i) == ENC_TYPE_NONE);
  }
  WiFi.scanDelete();
  return WifiScanState::Ready;
}
