#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "config/AppConfig.hpp"
#include "data/TickerData.hpp"

class ProxyDataService {
 public:
  static constexpr uint8_t kMaxQuotes = 8;
  static constexpr uint8_t kMaxNews = 6;
  static constexpr uint8_t kMaxClocks = ProxyConfig::kMaxClocks;

  ProxyDataService();

  void begin(const ProxyConfig& config);
  void onConfigChanged();
  void loop(uint32_t nowMs, bool wifiConnected, bool canFetch);

  void requestRefresh();

  uint8_t quoteCount() const { return quoteCount_; }
  const QuoteItem& quote(uint8_t idx) const { return quotes_[idx]; }

  uint8_t newsCount() const { return newsCount_; }
  const NewsItem& news(uint8_t idx) const { return news_[idx]; }

  const WeatherData& weather() const { return weather_; }
  const char* weatherUnits() const { return config_ ? config_->weatherUnits : "metric"; }

  bool hasValidTime() const;
  uint32_t currentUtcEpoch() const;

  // Multi-clock helpers (0..3); index 0 is primary clock (used for Quiet Hours)
  bool isClockReady(uint8_t idx) const;
  bool getClockHm(uint8_t idx, uint8_t& hour, uint8_t& minute) const;
  const char* clockName(uint8_t idx) const;

  uint8_t currentHour() const;
  SlideDataView snapshot() const;

  const char* lastError() const { return lastError_; }
  uint32_t lastFetchMs() const { return lastFetchMs_; }
  void toJson(JsonObject& out) const;

 private:
  bool fetchJson(const char* url, DynamicJsonDocument& doc, const JsonDocument* filter = nullptr);
  bool fetchQuotes();
  bool fetchNews();
  bool fetchWeather();
  bool fetchClock(uint8_t idx);

  size_t buildBaseActionUrl(char* out, size_t cap, const char* action) const;

  const ProxyConfig* config_;
  QuoteItem quotes_[kMaxQuotes];
  uint8_t quoteCount_;
  NewsItem news_[kMaxNews];
  uint8_t newsCount_;
  WeatherData weather_;

  uint32_t syncedUtcEpoch_;
  uint32_t syncedAtMs_;
  int32_t clockOffsets_[kMaxClocks];
  bool clockValid_[kMaxClocks];
  uint32_t nextClockMs_[kMaxClocks];

  uint32_t nextQuotesMs_;
  uint32_t nextNewsMs_;
  uint32_t nextWeatherMs_;
  uint32_t lastFetchMs_;
  char lastError_[48];
};
