#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESP8266WiFi.h>
#include <functional>

#include "config/AppConfig.hpp"

class NetworkService {
 public:
  NetworkService();

  void begin(const WifiConfig& config, std::function<void()> tickCallback = nullptr);
  void loop(uint32_t nowMs);

  bool isApMode() const { return apMode_; }
  bool isConnected() const;
  String ip() const;
  int rssi() const;
  const char* apSsid() const { return "MiniTicker-Setup"; }
  const char* hostname() const { return config_.hostname; }

  void scanNetworksJson(JsonArray& out) const;

 private:
  void startApMode();

  WifiConfig config_;
  DNSServer dnsServer_;
  bool apMode_;
  bool mdnsStarted_;
  uint32_t lastReconnectMs_;
};
