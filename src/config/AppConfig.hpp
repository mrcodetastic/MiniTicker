#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef ARDUINO
#include <Arduino.h>
#include <ArduinoJson.h>
#endif

struct WifiConfig {
  char hostname[32];

  WifiConfig();
};

struct WorldClockConfig {
  bool enabled;
  char name[16];
  char timezone[40];

  WorldClockConfig();
};

struct ProxyConfig {
  static constexpr uint8_t kMaxClocks = 4;

  char baseUrl[160];
  char currency[8];
  char cryptoSymbols[64];
  char stockSymbols[64];
  char newsFeeds[48];
  uint8_t newsLimit;
  char weatherCityId[16];
  char weatherCityName[32];
  char weatherUnits[12];
  WorldClockConfig clocks[kMaxClocks];

  ProxyConfig();
};

struct DisplayConfig {
  uint16_t scrollSpeedMs;
  uint16_t pauseMs;
  uint8_t brightness;
  bool autoBrightness;
  uint16_t ldrMin;
  uint16_t ldrMax;
  bool offInDarkness;
  uint16_t darkThreshold;
  bool quietHoursEnabled;
  uint8_t quietStartHour;
  uint8_t quietEndHour;
  bool quietShowClock;
  bool use24hClock;
  bool spriteTransitions;
  uint8_t screensaverMode;  // 0=Random, 1=Snake, 2=MatrixRain, 3=Sparkle
  uint8_t screensaverSec;
  uint8_t weightClock;       // 0=Off, 1=Low, 2=Normal, 3=High
  uint8_t weightQuotes;
  uint8_t weightWeather;
  uint8_t weightNews;
  uint8_t weightCountdown;
  uint8_t weightCustom;
  uint8_t weightScreensaver;
  char customMessage[128];

  DisplayConfig();
};

struct CountdownConfig {
  char label[24];
  uint32_t targetEpoch;

  CountdownConfig();
};

struct AppConfig {
  WifiConfig wifi;
  ProxyConfig proxy;
  DisplayConfig display;
  CountdownConfig countdown;

  void resetDefaults();

#ifdef ARDUINO
  bool load();
  bool save() const;
  void toJson(JsonObject& out) const;
  void fromJson(JsonObjectConst in);
#endif
};
