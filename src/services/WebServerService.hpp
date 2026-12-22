#pragma once

#include <Arduino.h>
#include <ESP8266WebServer.h>

#include "config/AppConfig.hpp"
#include "services/BrightnessService.hpp"
#include "services/DisplayService.hpp"
#include "services/NetworkService.hpp"
#include "services/OtaService.hpp"
#include "services/PomodoroService.hpp"
#include "services/ProxyDataService.hpp"

class WebServerService {
 public:
  WebServerService();

  void begin(AppConfig& config,
             NetworkService& network,
             ProxyDataService& data,
             BrightnessService& brightness,
             PomodoroService& pomodoro,
             OtaService& ota,
             DisplayService& display);

  void loop();

 private:
  void registerRoutes();
  bool serveStaticFile(const char* path, const char* contentType);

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
  AppConfig* config_;
  NetworkService* network_;
  ProxyDataService* data_;
  BrightnessService* brightness_;
  PomodoroService* pomodoro_;
  OtaService* ota_;
  DisplayService* display_;
};
