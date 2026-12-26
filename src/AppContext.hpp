#pragma once

#include "config/AppConfig.hpp"
#include "services/BrightnessService.hpp"
#include "services/DisplayService.hpp"
#include "services/NetworkService.hpp"
#include "services/OtaService.hpp"
#include "services/PomodoroService.hpp"
#include "services/ProxyDataService.hpp"

struct AppContext {
  AppConfig& config;
  NetworkService& network;
  ProxyDataService& data;
  BrightnessService& brightness;
  PomodoroService& pomodoro;
  OtaService& ota;
  DisplayService& display;

  void notifyConfigChanged() {
    display.onConfigChanged();
    brightness.onConfigChanged();
    data.onConfigChanged();
    network.onConfigChanged();
    ota.onConfigChanged();
  }
};
