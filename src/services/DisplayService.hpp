#pragma once

#include <Arduino.h>
#include <MD_MAX72xx.h>
#include <MD_Parola.h>

#include "config/AppConfig.hpp"
#include "services/BrightnessService.hpp"
#include "services/NetworkService.hpp"
#include "services/OtaService.hpp"
#include "services/PomodoroService.hpp"
#include "services/ProxyDataService.hpp"

class DisplayService {
 public:
  DisplayService();

  void begin(const DisplayConfig& config);
  void applyConfig(const DisplayConfig& config);
  void showBootBanner();
  void showIpBanner(const String& ip);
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
  enum class SlideKind : uint8_t {
    Clock = 0,
    Quotes,
    Weather,
    News,
    Countdown,
    Custom,
    Screensaver,
    Count
  };

  uint8_t slideWeight(SlideKind kind) const;
  void startText(const char* text, bool scroll, uint16_t pauseMs, bool allowSprite = false);
  bool buildNextSlide(const ProxyDataService& data, const CountdownConfig& countdown);
  void renderPomodoro(const PomodoroService& pomodoro);

  // Screensaver state machine (Snake, Matrix Rain, Sparkle)
  void startScreensaver(uint32_t nowMs);
  void tickScreensaver(uint32_t nowMs);
  void stepSnake(MD_MAX72XX* mx);
  void stepMatrixRain(MD_MAX72XX* mx);
  void stepSparkle(MD_MAX72XX* mx);

  MD_Parola parola_;
  DisplayConfig config_;
  char currentText_[192];
  bool idleBetweenSlides_;
  bool lastDisplayEnabled_;
  bool wasPomodoroActive_;
  uint8_t lastBrightness_;

  // Smooth weighted round-robin state
  int16_t slideAcc_[static_cast<uint8_t>(SlideKind::Count)];
  uint8_t clockIdx_;
  uint8_t quoteIdx_;
  uint8_t newsIdx_;

  uint32_t lastPomodoroDrawMs_;
  uint32_t lastQuietClockMs_;

  // Screensaver state
  bool screensaverActive_;
  uint8_t activeSaverEffect_;  // 1=Snake, 2=MatrixRain, 3=Sparkle
  uint32_t saverEndMs_;
  uint32_t saverLastFrameMs_;

  // Snake state
  static constexpr uint8_t kMaxSnakeLen = 14;
  int8_t snakeX_[kMaxSnakeLen];
  int8_t snakeY_[kMaxSnakeLen];
  uint8_t snakeLen_;
  int8_t foodX_;
  int8_t foodY_;

  // Matrix rain state (64 columns)
  int8_t rainY_[64];
  uint8_t rainLen_[64];
};
