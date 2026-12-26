#pragma once

#include <stddef.h>
#include <stdint.h>

struct QuoteItem {
  float price;
  float pct;
  char symbol[12];
};

struct NewsItem {
  char source[24];
  char title[140];
};

struct WeatherData {
  bool valid;
  float temp;
  char name[28];
  char summary[24];
};

struct ClockSnapshot {
  bool ready;
  uint8_t hour;
  uint8_t minute;
  const char* name;
};

struct SlideDataView {
  static constexpr uint8_t kMaxClocks = 4;

  bool hasValidTime;
  uint32_t currentUtcEpoch;
  ClockSnapshot clocks[kMaxClocks];

  const QuoteItem* quotes;
  uint8_t quoteCount;

  const NewsItem* news;
  uint8_t newsCount;

  const WeatherData* weather;
  const char* weatherUnits;
};
