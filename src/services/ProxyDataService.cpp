#include "ProxyDataService.hpp"

#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <cstdio>
#include <cstring>

#include "util/Log.hpp"
#include "util/StrUtil.hpp"

namespace {

constexpr uint32_t kQuotesIntervalMs = 5UL * 60UL * 1000UL;
constexpr uint32_t kNewsIntervalMs = 30UL * 60UL * 1000UL;
constexpr uint32_t kWeatherIntervalMs = 30UL * 60UL * 1000UL;
constexpr uint32_t kTimeIntervalMs = 60UL * 60UL * 1000UL;
constexpr uint32_t kRetryDelayMs = 60UL * 1000UL;
constexpr size_t kUrlBufCap = 320;

}  // namespace

ProxyDataService::ProxyDataService()
    : config_(nullptr),
      quoteCount_(0),
      newsCount_(0),
      syncedUtcEpoch_(0),
      syncedAtMs_(0),
      nextQuotesMs_(0),
      nextNewsMs_(0),
      nextWeatherMs_(0),
      lastFetchMs_(0) {
  memset(quotes_, 0, sizeof(quotes_));
  memset(news_, 0, sizeof(news_));
  memset(&weather_, 0, sizeof(weather_));
  memset(clockOffsets_, 0, sizeof(clockOffsets_));
  memset(clockValid_, 0, sizeof(clockValid_));
  memset(nextClockMs_, 0, sizeof(nextClockMs_));
  lastError_[0] = '\0';
}

void ProxyDataService::begin(const ProxyConfig& config) {
  config_ = &config;
  requestRefresh();
}

void ProxyDataService::onConfigChanged() {
  memset(clockValid_, 0, sizeof(clockValid_));
  requestRefresh();
}

void ProxyDataService::requestRefresh() {
  uint32_t nowMs = millis();
  for (uint8_t i = 0; i < kMaxClocks; ++i) {
    nextClockMs_[i] = nowMs;
  }
  nextQuotesMs_ = nowMs;
  nextNewsMs_ = nowMs;
  nextWeatherMs_ = nowMs;
}

void ProxyDataService::loop(uint32_t nowMs, bool wifiConnected, bool canFetch) {
  if (!config_ || !wifiConnected || !canFetch || config_->baseUrl[0] == '\0') {
    return;
  }

  // Fetch at most one endpoint per idle gap so animations never stutter.
  for (uint8_t i = 0; i < kMaxClocks; ++i) {
    bool needed = (i == 0) || config_->clocks[i].enabled;
    if (needed && config_->clocks[i].timezone[0] != '\0' &&
        static_cast<int32_t>(nowMs - nextClockMs_[i]) >= 0) {
      bool ok = fetchClock(i);
      nextClockMs_[i] = nowMs + (ok ? kTimeIntervalMs : kRetryDelayMs);
      return;
    }
  }

  if (static_cast<int32_t>(nowMs - nextQuotesMs_) >= 0) {
    bool ok = fetchQuotes();
    nextQuotesMs_ = nowMs + (ok ? kQuotesIntervalMs : kRetryDelayMs);
    return;
  }

  if (static_cast<int32_t>(nowMs - nextWeatherMs_) >= 0) {
    bool ok = fetchWeather();
    nextWeatherMs_ = nowMs + (ok ? kWeatherIntervalMs : kRetryDelayMs);
    return;
  }

  if (static_cast<int32_t>(nowMs - nextNewsMs_) >= 0) {
    bool ok = fetchNews();
    nextNewsMs_ = nowMs + (ok ? kNewsIntervalMs : kRetryDelayMs);
    return;
  }
}

size_t ProxyDataService::buildBaseActionUrl(char* out, size_t cap, const char* action) const {
  if (!out || cap == 0 || !config_) return 0;
  size_t len = 0;
  out[0] = '\0';
  appendStr(out, cap, len, config_->baseUrl);
  appendStr(out, cap, len, strchr(config_->baseUrl, '?') ? "&action=" : "?action=");
  appendStr(out, cap, len, action);
  return len;
}

bool ProxyDataService::fetchJson(const char* url, DynamicJsonDocument& doc, const JsonDocument* filter) {
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(3500);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

  LOGF("[proxy] GET %s (heap=%u)\n", url, static_cast<unsigned>(ESP.getFreeHeap()));
  yield();

  auto executeRequest = [&](WiFiClient& client) -> bool {
    if (!http.begin(client, url)) {
      LOGLN("[proxy] http.begin failed");
      copyStr(lastError_, sizeof(lastError_), "http begin failed");
      return false;
    }

    int code = http.GET();
    yield();

    if (code == HTTP_CODE_MOVED_PERMANENTLY || code == HTTP_CODE_FOUND ||
        code == HTTP_CODE_TEMPORARY_REDIRECT || code == HTTP_CODE_PERMANENT_REDIRECT) {
      LOGF("[proxy] redirect %d -> %s\n", code, http.getLocation().c_str());
      copyStr(lastError_, sizeof(lastError_), "redirect");
      http.end();
      return false;
    }

    if (code != HTTP_CODE_OK) {
      LOGF("[proxy] HTTP %d\n", code);
      snprintf_P(lastError_, sizeof(lastError_), PSTR("HTTP %d"), code);
      http.end();
      return false;
    }

    DeserializationError err = filter
        ? deserializeJson(doc, http.getStream(), DeserializationOption::Filter(*filter))
        : deserializeJson(doc, http.getStream());
    http.end();
    yield();

    if (err) {
      LOGF("[proxy] JSON err: %s\n", err.c_str());
      snprintf_P(lastError_, sizeof(lastError_), PSTR("JSON: %s"), err.c_str());
      return false;
    }

    if (!(doc[F("ok")] | false)) {
      copyStr(lastError_, sizeof(lastError_), doc[F("error")] | "proxy error");
      LOGF("[proxy] API error: %s\n", lastError_);
      return false;
    }

    LOGF("[proxy] ok (heap=%u)\n", static_cast<unsigned>(ESP.getFreeHeap()));
    lastError_[0] = '\0';
    lastFetchMs_ = millis();
    return true;
  };

  if (strncmp_P(url, PSTR("https://"), 8) == 0) {
    WiFiClientSecure secureClient;
    secureClient.setInsecure();
    // Shrink BearSSL RX/TX buffers from default ~32 KB to ~4.5 KB for ESP8266 heap safety.
    secureClient.setBufferSizes(4096, 512);
    return executeRequest(secureClient);
  }
  WiFiClient plainClient;
  return executeRequest(plainClient);
}

bool ProxyDataService::fetchQuotes() {
  if (!config_) return false;
  if (config_->cryptoSymbols[0] == '\0' && config_->stockSymbols[0] == '\0') {
    quoteCount_ = 0;
    return true;
  }

  char url[kUrlBufCap];
  size_t len = buildBaseActionUrl(url, sizeof(url), "quotes");
  appendStr(url, sizeof(url), len, "&currency=");
  appendUrlEncoded(url, sizeof(url), len, config_->currency);
  if (config_->cryptoSymbols[0] != '\0') {
    appendStr(url, sizeof(url), len, "&crypto=");
    appendUrlEncoded(url, sizeof(url), len, config_->cryptoSymbols);
  }
  if (config_->stockSymbols[0] != '\0') {
    appendStr(url, sizeof(url), len, "&stock=");
    appendUrlEncoded(url, sizeof(url), len, config_->stockSymbols);
  }

  StaticJsonDocument<256> filter;
  filter[F("ok")] = true;
  filter[F("error")] = true;
  JsonObject qf = filter[F("data")].createNestedObject();
  qf[F("symbol")] = true;
  qf[F("price")] = true;
  qf[F("pct")] = true;

  DynamicJsonDocument doc(2048);
  if (!fetchJson(url, doc, &filter)) {
    return false;
  }

  JsonArrayConst arr = doc[F("data")].as<JsonArrayConst>();
  uint8_t count = 0;
  for (JsonObjectConst obj : arr) {
    if (count >= kMaxQuotes) break;
    QuoteItem& q = quotes_[count++];
    q.price = obj[F("price")] | 0.0f;
    q.pct = obj[F("pct")] | 0.0f;
    copyStr(q.symbol, sizeof(q.symbol), obj[F("symbol")] | "");
  }
  quoteCount_ = count;
  return true;
}

bool ProxyDataService::fetchNews() {
  if (!config_) return false;
  char url[kUrlBufCap];
  size_t len = buildBaseActionUrl(url, sizeof(url), "news");
  appendStr(url, sizeof(url), len, "&feed=");
  appendUrlEncoded(url, sizeof(url), len, config_->newsFeeds);
  char limBuf[16];
  snprintf_P(limBuf, sizeof(limBuf), PSTR("&limit=%u"), static_cast<unsigned>(config_->newsLimit));
  appendStr(url, sizeof(url), len, limBuf);

  StaticJsonDocument<256> filter;
  filter[F("ok")] = true;
  filter[F("error")] = true;
  JsonObject nf = filter[F("data")].createNestedObject();
  nf[F("source")] = true;
  nf[F("title")] = true;

  DynamicJsonDocument doc(2048);
  if (!fetchJson(url, doc, &filter)) {
    return false;
  }

  JsonArrayConst arr = doc[F("data")].as<JsonArrayConst>();
  uint8_t count = 0;
  for (JsonObjectConst obj : arr) {
    if (count >= kMaxNews) break;
    NewsItem& item = news_[count++];
    copyStr(item.source, sizeof(item.source), obj[F("source")] | "News");
    copyStr(item.title, sizeof(item.title), obj[F("title")] | "");
  }
  newsCount_ = count;
  return true;
}

bool ProxyDataService::fetchWeather() {
  if (!config_) return false;
  char url[kUrlBufCap];
  size_t len = buildBaseActionUrl(url, sizeof(url), "weather");
  if (config_->weatherCityId[0] != '\0') {
    appendStr(url, sizeof(url), len, "&city_id=");
    appendUrlEncoded(url, sizeof(url), len, config_->weatherCityId);
  } else if (config_->weatherCityName[0] != '\0') {
    appendStr(url, sizeof(url), len, "&city_name=");
    appendUrlEncoded(url, sizeof(url), len, config_->weatherCityName);
  }
  appendStr(url, sizeof(url), len, "&units=");
  appendUrlEncoded(url, sizeof(url), len, config_->weatherUnits);

  StaticJsonDocument<256> filter;
  filter[F("ok")] = true;
  filter[F("error")] = true;
  JsonObject wf = filter[F("data")].createNestedObject();
  wf[F("name")] = true;
  wf[F("temp")] = true;
  wf[F("summary")] = true;

  DynamicJsonDocument doc(768);
  if (!fetchJson(url, doc, &filter)) {
    return false;
  }

  JsonArrayConst arr = doc[F("data")].as<JsonArrayConst>();
  if (arr.size() == 0) {
    return false;
  }
  JsonObjectConst w = arr[0];
  weather_.valid = true;
  weather_.temp = w[F("temp")] | 0.0f;
  copyStr(weather_.name, sizeof(weather_.name), w[F("name")] | "");
  copyStr(weather_.summary, sizeof(weather_.summary), w[F("summary")] | "");
  return true;
}

bool ProxyDataService::fetchClock(uint8_t idx) {
  if (!config_ || idx >= kMaxClocks) return false;
  char url[kUrlBufCap];
  size_t len = buildBaseActionUrl(url, sizeof(url), "time");
  appendStr(url, sizeof(url), len, "&timezone=");
  appendUrlEncoded(url, sizeof(url), len, config_->clocks[idx].timezone);

  StaticJsonDocument<256> filter;
  filter[F("ok")] = true;
  filter[F("error")] = true;
  JsonObject tf = filter.createNestedObject(F("data"));
  tf[F("timestamp")] = true;
  tf[F("timestamp_offset")] = true;

  DynamicJsonDocument doc(512);
  if (!fetchJson(url, doc, &filter)) {
    return false;
  }

  JsonObjectConst data = doc[F("data")];
  uint32_t ts = data[F("timestamp")] | 0u;
  int32_t offset = data[F("timestamp_offset")] | 0;
  if (ts > 1700000000u) {
    syncedUtcEpoch_ = ts;
    syncedAtMs_ = millis();
    clockOffsets_[idx] = offset;
    clockValid_[idx] = true;
    return true;
  }
  return false;
}

bool ProxyDataService::hasValidTime() const {
  return syncedUtcEpoch_ > 1700000000u;
}

uint32_t ProxyDataService::currentUtcEpoch() const {
  if (!hasValidTime()) return 0;
  uint32_t elapsedSec = (millis() - syncedAtMs_) / 1000u;
  return syncedUtcEpoch_ + elapsedSec;
}

bool ProxyDataService::isClockReady(uint8_t idx) const {
  if (!config_ || idx >= kMaxClocks || !hasValidTime()) return false;
  return config_->clocks[idx].enabled && clockValid_[idx];
}

bool ProxyDataService::getClockHm(uint8_t idx, uint8_t& hour, uint8_t& minute) const {
  if (idx >= kMaxClocks || !hasValidTime()) {
    hour = 0;
    minute = 0;
    return false;
  }
  int64_t local = static_cast<int64_t>(currentUtcEpoch()) + clockOffsets_[idx];
  uint32_t secOfDay = static_cast<uint32_t>(((local % 86400LL) + 86400LL) % 86400LL);
  hour = static_cast<uint8_t>(secOfDay / 3600u);
  minute = static_cast<uint8_t>((secOfDay % 3600u) / 60u);
  return true;
}

uint8_t ProxyDataService::currentHour() const {
  uint8_t h = 0;
  uint8_t m = 0;
  getClockHm(0, h, m);
  return h;
}

const char* ProxyDataService::clockName(uint8_t idx) const {
  if (!config_ || idx >= kMaxClocks) return "";
  return config_->clocks[idx].name;
}

SlideDataView ProxyDataService::snapshot() const {
  SlideDataView view{};
  view.hasValidTime = hasValidTime();
  view.currentUtcEpoch = view.hasValidTime ? currentUtcEpoch() : 0;
  for (uint8_t i = 0; i < kMaxClocks; ++i) {
    view.clocks[i].ready = isClockReady(i);
    view.clocks[i].name = clockName(i);
    if (view.clocks[i].ready) {
      int64_t local = static_cast<int64_t>(view.currentUtcEpoch) + clockOffsets_[i];
      uint32_t secOfDay = static_cast<uint32_t>(((local % 86400LL) + 86400LL) % 86400LL);
      view.clocks[i].hour = static_cast<uint8_t>(secOfDay / 3600u);
      view.clocks[i].minute = static_cast<uint8_t>((secOfDay % 3600u) / 60u);
    } else {
      view.clocks[i].hour = 0;
      view.clocks[i].minute = 0;
    }
  }
  view.quotes = quotes_;
  view.quoteCount = quoteCount_;
  view.news = news_;
  view.newsCount = newsCount_;
  view.weather = &weather_;
  view.weatherUnits = weatherUnits();
  return view;
}

void ProxyDataService::toJson(JsonObject& out) const {
  out[F("quotes")] = quoteCount_;
  out[F("news")] = newsCount_;
  out[F("weatherValid")] = weather_.valid;
  out[F("timeSynced")] = hasValidTime();
  out[F("lastError")] = static_cast<const char*>(lastError_);
}
