#include "PomodoroService.hpp"

PomodoroService::PomodoroService()
    : state_(PomodoroState::Idle),
      pausedFrom_(PomodoroState::Work),
      workDurationMs_(25UL * 60UL * 1000UL),
      breakDurationMs_(5UL * 60UL * 1000UL),
      phaseDurationMs_(25UL * 60UL * 1000UL),
      phaseStartMs_(0),
      remainingOnPauseMs_(0) {}

void PomodoroService::start(uint16_t workMin, uint16_t breakMin) {
  workDurationMs_ = static_cast<uint32_t>(constrain(workMin, 1, 120)) * 60UL * 1000UL;
  breakDurationMs_ = static_cast<uint32_t>(constrain(breakMin, 1, 60)) * 60UL * 1000UL;
  state_ = PomodoroState::Work;
  phaseDurationMs_ = workDurationMs_;
  phaseStartMs_ = millis();
  remainingOnPauseMs_ = 0;
}

void PomodoroService::pause() {
  if (state_ == PomodoroState::Work || state_ == PomodoroState::Break) {
    uint32_t elapsed = millis() - phaseStartMs_;
    remainingOnPauseMs_ = (elapsed < phaseDurationMs_) ? (phaseDurationMs_ - elapsed) : 0;
    pausedFrom_ = state_;
    state_ = PomodoroState::Paused;
  }
}

void PomodoroService::resume() {
  if (state_ == PomodoroState::Paused) {
    state_ = pausedFrom_;
    phaseStartMs_ = millis() - (phaseDurationMs_ - remainingOnPauseMs_);
  }
}

void PomodoroService::reset() {
  state_ = PomodoroState::Idle;
  remainingOnPauseMs_ = 0;
}

void PomodoroService::loop(uint32_t nowMs) {
  if (state_ != PomodoroState::Work && state_ != PomodoroState::Break) {
    return;
  }
  uint32_t elapsed = nowMs - phaseStartMs_;
  if (elapsed >= phaseDurationMs_) {
    if (state_ == PomodoroState::Work) {
      state_ = PomodoroState::Break;
      phaseDurationMs_ = breakDurationMs_;
      phaseStartMs_ = nowMs;
    } else {
      state_ = PomodoroState::Work;
      phaseDurationMs_ = workDurationMs_;
      phaseStartMs_ = nowMs;
    }
  }
}

uint32_t PomodoroService::remainingSec() const {
  if (state_ == PomodoroState::Idle) return 0;
  if (state_ == PomodoroState::Paused) return (remainingOnPauseMs_ + 999) / 1000;
  uint32_t elapsed = millis() - phaseStartMs_;
  if (elapsed >= phaseDurationMs_) return 0;
  return ((phaseDurationMs_ - elapsed) + 999) / 1000;
}

float PomodoroService::progressFraction() const {
  if (state_ == PomodoroState::Idle || phaseDurationMs_ == 0) return 0.0f;
  uint32_t remMs = 0;
  if (state_ == PomodoroState::Paused) {
    remMs = remainingOnPauseMs_;
  } else {
    uint32_t elapsed = millis() - phaseStartMs_;
    remMs = (elapsed < phaseDurationMs_) ? (phaseDurationMs_ - elapsed) : 0;
  }
  float frac = 1.0f - (static_cast<float>(remMs) / static_cast<float>(phaseDurationMs_));
  if (frac < 0.0f) frac = 0.0f;
  if (frac > 1.0f) frac = 1.0f;
  return frac;
}

void PomodoroService::toJson(JsonObject& out) const {
  const char* s = "idle";
  if (state_ == PomodoroState::Work) s = "work";
  else if (state_ == PomodoroState::Break) s = "break";
  else if (state_ == PomodoroState::Paused) s = "paused";

  out[F("state")] = s;
  out[F("remainingSec")] = remainingSec();
  out[F("progress")] = progressFraction();
}
