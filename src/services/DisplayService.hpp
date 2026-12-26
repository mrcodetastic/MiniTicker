#pragma once

#include <Arduino.h>
#include <MD_MAX72xx.h>
#include <MD_Parola.h>

#include "config/AppConfig.hpp"
#include "display/ScreensaverEngine.hpp"
#include "display/SlideBuilder.hpp"
#include "services/BrightnessService.hpp"
#include "services/NetworkService.hpp"
#include "services/OtaService.hpp"
#include "services/PomodoroService.hpp"
#include "services/ProxyDataService.hpp"

class DisplayService {
 public:
  DisplayService();

  void begin(const DisplayConfig& config);
  void onConfigChanged();
  void showBootBanner();
  void showIpBanner(const char* ip);
  void showOtaProgress(uint8_t percent);
  void tickAnimation();

  void loop(uint32_t nowMs,
            const NetworkService& network,
            const ProxyDataService& data,
            const BrightnessService& brightness,
            const PomodoroService& pomodoro,
            const OtaService& ota,
            const CountdownConfig& countdown);

  bool isIdleBetweenSlides() const { return idleBetweenSlides_; }
  const char* currentText() const { return currentText_; }

 private:
  void startText(const char* text, bool scroll, uint16_t pauseMs, bool allowSprite = false);
  void renderPomodoro(const PomodoroService& pomodoro);

  MD_Parola parola_;
  const DisplayConfig* config_;
  ScreensaverEngine screensaver_;
  SlideBuilder slideBuilder_;

  char currentText_[192];
  bool idleBetweenSlides_;
  bool lastDisplayEnabled_;
  bool wasPomodoroActive_;
  uint8_t lastBrightness_;

  uint32_t lastPomodoroDrawMs_;
  uint32_t lastQuietClockMs_;
};
