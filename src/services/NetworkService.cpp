#include "NetworkService.hpp"

#include <ESP8266mDNS.h>

namespace {

constexpr uint32_t kConnectTimeoutMs = 15000;
constexpr uint32_t kReconnectIntervalMs = 30000;
constexpr byte kDnsPort = 53;

}  // namespace

NetworkService::NetworkService()
    : apMode_(false), mdnsStarted_(false), lastReconnectMs_(0) {}

void NetworkService::begin(const WifiConfig& config, std::function<void()> tickCallback) {
  config_ = config;
  apMode_ = false;
  mdnsStarted_ = false;

  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);

  if (config_.ssid[0] == '\0') {
    Serial.println(F("[net] no SSID configured, starting AP"));
    startApMode();
    return;
  }

  Serial.printf("[net] connecting to '%s'...\n", config_.ssid);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  if (config_.hostname[0] != '\0') {
    WiFi.hostname(config_.hostname);
  }
  WiFi.begin(config_.ssid, config_.password);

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
    startApMode();
  }
}

void NetworkService::startApMode() {
  apMode_ = true;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP_STA);
  IPAddress apIp(192, 168, 4, 1);
  IPAddress netmask(255, 255, 255, 0);
  WiFi.softAPConfig(apIp, apIp, netmask);
  WiFi.softAP(apSsid());
  dnsServer_.start(kDnsPort, "*", apIp);
  Serial.printf("[net] AP started: %s (192.168.4.1)\n", apSsid());
}

void NetworkService::loop(uint32_t nowMs) {
  if (apMode_) {
    dnsServer_.processNextRequest();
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
