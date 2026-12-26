#pragma once

#include <Arduino.h>

#include "config/AppConfig.hpp"

class BrightnessService {
 public:
  BrightnessService();

  void begin(const DisplayConfig& config);
  void onConfigChanged();
  void loop(uint32_t nowMs, bool timeValid, uint8_t currentHour);

  uint8_t targetBrightness() const { return targetBrightness_; }
  bool isQuietHours() const { return quietHoursActive_; }
  bool isDarkOff() const { return darkOffActive_; }
  bool displayEnabled() const { return displayEnabled_; }
  int ldrAverage() const { return ldrAvg_; }

 private:
  void recalculate(bool timeValid, uint8_t currentHour);

  const DisplayConfig* config_;
  int16_t readings_[6];
  uint8_t readIdx_;
  int32_t readSum_;
  int16_t ldrAvg_;
  uint32_t lastSampleMs_;
  uint8_t targetBrightness_;
  uint8_t lastHour_;
  bool lastTimeValid_;
  bool dirty_;
  bool quietHoursActive_;
  bool darkOffActive_;
  bool displayEnabled_;
};
