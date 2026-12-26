#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESP8266WebServer.h>

#include "config/AppConfig.hpp"

class OtaService {
 public:
  using ProgressCallback = void (*)(uint8_t);

  OtaService();

  void begin(const WifiConfig& wifiConfig, ProgressCallback progressCb = nullptr);
  void onConfigChanged();
  void loop();

  void handleUploadChunk(ESP8266WebServer& server);
  void handleUploadComplete(ESP8266WebServer& server);

  bool busy() const { return uploadActive_ || arduinoOtaActive_; }
  uint8_t progressPercent() const { return lastPercent_; }
  void toJson(JsonObject& out) const;

 private:
  void notifyProgress(uint8_t pct);
  void remountFsIfNeeded();

  const WifiConfig* wifiConfig_;
  ProgressCallback progressCb_;
  bool arduinoOtaActive_;
  bool uploadActive_;
  bool uploadIsFs_;
  bool uploadOk_;
  bool uploadNeedsReboot_;
  size_t uploadWritten_;
  size_t uploadTotal_;
  uint8_t lastPercent_;
  char status_[32];
  char error_[64];
};
