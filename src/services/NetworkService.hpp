#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESP8266WiFi.h>

#include "config/AppConfig.hpp"

enum class WifiScanState : uint8_t {
  Scanning,
  Ready,
  Failed
};

class NetworkService {
 public:
  using TickCallback = void (*)();

  NetworkService();

  void begin(const WifiConfig& config, TickCallback tickCallback = nullptr);
  void onConfigChanged();
  void loop(uint32_t nowMs);

  bool isApMode() const { return apMode_; }
  bool isConnected() const;
  void formatIp(char* out, size_t cap) const;
  int rssi() const;
  const char* apSsid() const { return "MiniTicker-Setup"; }
  const char* hostname() const { return config_ ? config_->hostname : "miniticker"; }

  bool saveCredentials(const char* ssid, const char* password);
  void clearCredentials();
  bool getSavedSsid(char* out, size_t cap) const;

  WifiScanState pollScanNetworksJson(JsonArray& out) const;

 private:
  void startApMode(bool hasSavedCredentials);

  const WifiConfig* config_;
  DNSServer dnsServer_;
  bool apMode_;
  bool hasSavedCredentials_;
  bool mdnsStarted_;
  uint32_t lastReconnectMs_;
  uint32_t apStartMs_;
};
