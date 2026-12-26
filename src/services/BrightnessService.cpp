#include "BrightnessService.hpp"

namespace {

constexpr uint32_t kSampleIntervalMs = 1000;
constexpr int kDarkHysteresis = 5;

}  // namespace

BrightnessService::BrightnessService()
    : config_(nullptr),
      readIdx_(0),
      readSum_(0),
      ldrAvg_(512),
      lastSampleMs_(0),
      targetBrightness_(4),
      lastHour_(255),
      lastTimeValid_(false),
      dirty_(true),
      quietHoursActive_(false),
      darkOffActive_(false),
      displayEnabled_(true) {
  for (int i = 0; i < 6; ++i) {
    readings_[i] = 512;
    readSum_ += 512;
  }
}

void BrightnessService::begin(const DisplayConfig& config) {
  config_ = &config;
  targetBrightness_ = config_->brightness;
  dirty_ = true;
  recalculate(false, 0);
}

void BrightnessService::onConfigChanged() {
  darkOffActive_ = false;
  dirty_ = true;
}

void BrightnessService::recalculate(bool timeValid, uint8_t currentHour) {
  if (!config_) return;

  quietHoursActive_ = false;
  if (config_->quietHoursEnabled && timeValid) {
    uint8_t s = config_->quietStartHour;
    uint8_t e = config_->quietEndHour;
    if (s < e) {
      quietHoursActive_ = (currentHour >= s && currentHour < e);
    } else if (s > e) {
      quietHoursActive_ = (currentHour >= s || currentHour < e);
    }
  }

  if (config_->offInDarkness) {
    int thresh = static_cast<int>(config_->darkThreshold);
    if (!darkOffActive_ && ldrAvg_ <= thresh) {
      darkOffActive_ = true;
    } else if (darkOffActive_ && ldrAvg_ >= (thresh + kDarkHysteresis)) {
      darkOffActive_ = false;
    }
  } else {
    darkOffActive_ = false;
  }

  if (darkOffActive_) {
    targetBrightness_ = 0;
    displayEnabled_ = false;
    return;
  }

  if (quietHoursActive_) {
    targetBrightness_ = 0;
    displayEnabled_ = config_->quietShowClock;
    return;
  }

  displayEnabled_ = true;
  if (config_->autoBrightness) {
    int lo = config_->ldrMin;
    int hi = config_->ldrMax;
    if (hi <= lo) hi = lo + 1;
    int clamped = constrain(static_cast<int>(ldrAvg_), lo, hi);
    targetBrightness_ = static_cast<uint8_t>(map(clamped, lo, hi, 0, 15));
  } else {
    targetBrightness_ = constrain(config_->brightness, 0, 15);
  }
}

void BrightnessService::loop(uint32_t nowMs, bool timeValid, uint8_t currentHour) {
  bool sampled = false;
  if ((nowMs - lastSampleMs_) >= kSampleIntervalMs) {
    lastSampleMs_ = nowMs;
    int16_t raw = static_cast<int16_t>(analogRead(A0));
    readSum_ = readSum_ - readings_[readIdx_] + raw;
    readings_[readIdx_] = raw;
    readIdx_ = (readIdx_ + 1) % 6;
    ldrAvg_ = static_cast<int16_t>(readSum_ / 6);
    sampled = true;
  }

  if (sampled || dirty_ || timeValid != lastTimeValid_ || currentHour != lastHour_) {
    dirty_ = false;
    lastTimeValid_ = timeValid;
    lastHour_ = currentHour;
    recalculate(timeValid, currentHour);
  }
}
