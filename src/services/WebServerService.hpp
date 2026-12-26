#pragma once

#include <Arduino.h>
#include <ESP8266WebServer.h>

#include "AppContext.hpp"

class WebServerService {
 public:
  WebServerService();

  void begin(AppContext& ctx);
  void loop();

 private:
  void registerRoutes();

  void handleStatus();
  void handleGetConfig();
  void handlePostConfig();
  void handleWifiScan();
  void handleWifiSave();
  void handlePomodoro();
  void handleRefresh();
  void handleReboot();
  void handleFactoryReset();
  void handleNotFound();

  ESP8266WebServer server_;
  AppContext* ctx_;
};
