#pragma once

#include <Arduino.h>
#include <MD_MAX72xx.h>

class ScreensaverEngine {
 public:
  ScreensaverEngine();

  const char* start(uint32_t nowMs, uint8_t mode, uint8_t durationSec, MD_MAX72XX* mx);
  bool tick(uint32_t nowMs, MD_MAX72XX* mx);
  void stop() { active_ = false; }
  bool isActive() const { return active_; }

 private:
  static constexpr uint8_t kMaxSnakeLen = 14;
  static constexpr uint8_t kMatrixCols = 64;

  struct SnakeState {
    int8_t x[kMaxSnakeLen];
    int8_t y[kMaxSnakeLen];
    uint8_t len;
    int8_t foodX;
    int8_t foodY;
  };

  struct RainCol {
    int8_t y : 5;     // Range [-16, 15], covers [-14, 14]
    uint8_t len : 3;  // Range [0, 7], covers [2, 5]
  };

  struct RainState {
    RainCol cols[kMatrixCols];
  };

  void stepSnake(MD_MAX72XX* mx, uint32_t nowMs);
  void stepMatrixRain(MD_MAX72XX* mx);
  void stepSparkle(MD_MAX72XX* mx);

  bool active_;
  uint8_t activeEffect_;  // 1=Snake, 2=MatrixRain, 3=Sparkle
  uint32_t endMs_;
  uint32_t lastFrameMs_;

  // Snake and Matrix Rain never run concurrently; share their RAM via a union.
  union EffectState {
    SnakeState snake;
    RainState rain;
  } state_;
};
