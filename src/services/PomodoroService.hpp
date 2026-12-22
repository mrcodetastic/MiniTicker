#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

enum class PomodoroState : uint8_t { Idle, Work, Break, Paused };

class PomodoroService {
 public:
  PomodoroService();

  void start(uint16_t workMin = 25, uint16_t breakMin = 5);
  void pause();
  void resume();
  void reset();
  void loop(uint32_t nowMs);

  bool isActive() const { return state_ != PomodoroState::Idle; }
  PomodoroState state() const { return state_; }
  uint32_t remainingSec() const;
  float progressFraction() const;

  void toJson(JsonObject& out) const;

 private:
  PomodoroState state_;
  PomodoroState pausedFrom_;
  uint32_t workDurationMs_;
  uint32_t breakDurationMs_;
  uint32_t phaseDurationMs_;
  uint32_t phaseStartMs_;
  uint32_t remainingOnPauseMs_;
};
