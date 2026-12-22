#include "ProxyDataService.hpp"

#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <cstring>
#include <ctime>

namespace {

constexpr uint32_t kQuotesIntervalMs = 5UL * 60UL * 1000UL;
constexpr uint32_t kNewsIntervalMs = 30UL * 60UL * 1000UL;
constexpr uint32_t kWeatherIntervalMs = 30UL * 60UL * 1000UL;
constexpr uint32_t kTimeIntervalMs = 60UL * 60UL * 1000UL;
constexpr uint32_t kRetryDelayMs = 60UL * 1000UL;

void copyStr(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  strncpy(dst, src, cap - 1);
  dst[cap - 1] = '\0';
}

}  // namespace

ProxyDataService::ProxyDataService()
    : quoteCount_(0),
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
  config_ = config;
  requestRefresh();
}

void ProxyDataService::applyConfig(const ProxyConfig& config) {
  config_ = config;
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
  if (!wifiConnected || !canFetch || config_.baseUrl[0] == '\0') {
    return;
  }

  // Fetch at most one endpoint per idle gap so animations never stutter.
  for (uint8_t i = 0; i < kMaxClocks; ++i) {
    bool needed = (i == 0) || config_.clocks[i].enabled;
    if (needed && config_.clocks[i].timezone[0] != '\0' &&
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

String ProxyDataService::urlEncode(const char* str) {
  String out;
  if (!str) return out;
  for (const char* p = str; *p; ++p) {
    char c = *p;
    if (isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' || c == '~' || c == ',') {
      out += c;
    } else {
      char buf[4];
      snprintf(buf, sizeof(buf), "%%%02X", static_cast<unsigned char>(c));
      out += buf;
    }
  }
  return out;
}

String ProxyDataService::buildUrl(const char* action) const {
  String url = config_.baseUrl;
  url += (url.indexOf('?') >= 0) ? "&action=" : "?action=";
  url += action;
  return url;
}

bool ProxyDataService::fetchJson(const String& url, DynamicJsonDocument& doc, const JsonDocument* filter) {
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(3500);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

  Serial.printf("[proxy] GET %s (heap=%u)\n", url.c_str(), static_cast<unsigned>(ESP.getFreeHeap()));
  yield();

  auto executeRequest = [&](WiFiClient& client) -> bool {
    if (!http.begin(client, url)) {
      Serial.println(F("[proxy] http.begin failed"));
      copyStr(lastError_, sizeof(lastError_), "http begin failed");
      return false;
    }

    int code = http.GET();
    yield();

    if (code == HTTP_CODE_MOVED_PERMANENTLY || code == HTTP_CODE_FOUND ||
        code == HTTP_CODE_TEMPORARY_REDIRECT || code == HTTP_CODE_PERMANENT_REDIRECT) {
      Serial.printf("[proxy] redirect %d -> %s\n", code, http.getLocation().c_str());
      copyStr(lastError_, sizeof(lastError_), "redirect");
      http.end();
      return false;
    }

    if (code != HTTP_CODE_OK) {
      Serial.printf("[proxy] HTTP %d\n", code);
      snprintf(lastError_, sizeof(lastError_), "HTTP %d", code);
      http.end();
      return false;
    }

    DeserializationError err = filter
        ? deserializeJson(doc, http.getStream(), DeserializationOption::Filter(*filter))
        : deserializeJson(doc, http.getStream());
    http.end();
    yield();

    if (err) {
      Serial.printf("[proxy] JSON err: %s\n", err.c_str());
      snprintf(lastError_, sizeof(lastError_), "JSON: %s", err.c_str());
      return false;
    }

    if (!(doc["ok"] | false)) {
      copyStr(lastError_, sizeof(lastError_), doc["error"] | "proxy error");
      Serial.printf("[proxy] API error: %s\n", lastError_);
      return false;
    }

    Serial.printf("[proxy] ok (heap=%u)\n", static_cast<unsigned>(ESP.getFreeHeap()));
    lastError_[0] = '\0';
    lastFetchMs_ = millis();
    return true;
  };

  if (url.startsWith("https://")) {
    WiFiClientSecure secureClient;
    secureClient.setInsecure();
    return executeRequest(secureClient);
  }
  WiFiClient plainClient;
  return executeRequest(plainClient);
}

bool ProxyDataService::fetchQuotes() {
  if (config_.cryptoSymbols[0] == '\0' && config_.stockSymbols[0] == '\0') {
    quoteCount_ = 0;
    return true;
  }

  String url = buildUrl("quotes");
  url += "&currency=" + urlEncode(config_.currency);
  if (config_.cryptoSymbols[0] != '\0') {
    url += "&crypto=" + urlEncode(config_.cryptoSymbols);
  }
  if (config_.stockSymbols[0] != '\0') {
    url += "&stock=" + urlEncode(config_.stockSymbols);
  }

  StaticJsonDocument<256> filter;
  filter["ok"] = true;
  filter["error"] = true;
  JsonObject qf = filter["data"].createNestedObject();
  qf["type"] = true;
  qf["symbol"] = true;
  qf["price"] = true;
  qf["change"] = true;
  qf["pct"] = true;

  DynamicJsonDocument doc(2048);
  if (!fetchJson(url, doc, &filter)) {
    return false;
  }

  JsonArrayConst arr = doc["data"].as<JsonArrayConst>();
  uint8_t count = 0;
  for (JsonObjectConst obj : arr) {
    if (count >= kMaxQuotes) break;
    QuoteItem& q = quotes_[count++];
    q.valid = true;
    q.isCrypto = (strcmp(obj["type"] | "crypto", "crypto") == 0);
    q.price = obj["price"] | 0.0f;
    q.change = obj["change"] | 0.0f;
    q.pct = obj["pct"] | 0.0f;
    copyStr(q.symbol, sizeof(q.symbol), obj["symbol"] | "");
  }
  quoteCount_ = count;
  return true;
}

bool ProxyDataService::fetchNews() {
  String url = buildUrl("news");
  url += "&feed=" + urlEncode(config_.newsFeeds);
  url += "&limit=" + String(config_.newsLimit);

  StaticJsonDocument<256> filter;
  filter["ok"] = true;
  filter["error"] = true;
  JsonObject nf = filter["data"].createNestedObject();
  nf["source"] = true;
  nf["title"] = true;

  DynamicJsonDocument doc(2048);
  if (!fetchJson(url, doc, &filter)) {
    return false;
  }

  JsonArrayConst arr = doc["data"].as<JsonArrayConst>();
  uint8_t count = 0;
  for (JsonObjectConst obj : arr) {
    if (count >= kMaxNews) break;
    NewsItem& item = news_[count++];
    copyStr(item.source, sizeof(item.source), obj["source"] | "News");
    copyStr(item.title, sizeof(item.title), obj["title"] | "");
  }
  newsCount_ = count;
  return true;
}

bool ProxyDataService::fetchWeather() {
  String url = buildUrl("weather");
  if (config_.weatherCityId[0] != '\0') {
    url += "&city_id=" + urlEncode(config_.weatherCityId);
  } else if (config_.weatherCityName[0] != '\0') {
    url += "&city_name=" + urlEncode(config_.weatherCityName);
  }
  url += "&units=" + urlEncode(config_.weatherUnits);

  StaticJsonDocument<256> filter;
  filter["ok"] = true;
  filter["error"] = true;
  JsonObject wf = filter["data"].createNestedObject();
  wf["name"] = true;
  wf["temp"] = true;
  wf["humidity"] = true;
  wf["summary"] = true;

  DynamicJsonDocument doc(768);
  if (!fetchJson(url, doc, &filter)) {
    return false;
  }

  JsonArrayConst arr = doc["data"].as<JsonArrayConst>();
  if (arr.size() == 0) {
    return false;
  }
  JsonObjectConst w = arr[0];
  weather_.valid = true;
  weather_.temp = w["temp"] | 0.0f;
  weather_.humidity = w["humidity"] | 0.0f;
  copyStr(weather_.name, sizeof(weather_.name), w["name"] | "");
  copyStr(weather_.summary, sizeof(weather_.summary), w["summary"] | "");
  return true;
}

bool ProxyDataService::fetchClock(uint8_t idx) {
  if (idx >= kMaxClocks) return false;
  String url = buildUrl("time");
  url += "&timezone=" + urlEncode(config_.clocks[idx].timezone);

  StaticJsonDocument<256> filter;
  filter["ok"] = true;
  filter["error"] = true;
  JsonObject tf = filter.createNestedObject("data");
  tf["timestamp"] = true;
  tf["timestamp_offset"] = true;

  DynamicJsonDocument doc(512);
  if (!fetchJson(url, doc, &filter)) {
    return false;
  }

  JsonObjectConst data = doc["data"];
  uint32_t ts = data["timestamp"] | 0u;
  int32_t offset = data["timestamp_offset"] | 0;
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
  if (idx >= kMaxClocks || !hasValidTime()) return false;
  return config_.clocks[idx].enabled && clockValid_[idx];
}

uint8_t ProxyDataService::clockHour(uint8_t idx) const {
  if (idx >= kMaxClocks || !hasValidTime()) return 0;
  uint32_t local = static_cast<uint32_t>(static_cast<int64_t>(currentUtcEpoch()) + clockOffsets_[idx]);
  time_t t = static_cast<time_t>(local);
  struct tm* tmInfo = gmtime(&t);
  return tmInfo ? static_cast<uint8_t>(tmInfo->tm_hour) : 0;
}

uint8_t ProxyDataService::clockMinute(uint8_t idx) const {
  if (idx >= kMaxClocks || !hasValidTime()) return 0;
  uint32_t local = static_cast<uint32_t>(static_cast<int64_t>(currentUtcEpoch()) + clockOffsets_[idx]);
  time_t t = static_cast<time_t>(local);
  struct tm* tmInfo = gmtime(&t);
  return tmInfo ? static_cast<uint8_t>(tmInfo->tm_min) : 0;
}

const char* ProxyDataService::clockName(uint8_t idx) const {
  if (idx >= kMaxClocks) return "";
  return config_.clocks[idx].name;
}

void ProxyDataService::toJson(JsonObject& out) const {
  out["quotes"] = quoteCount_;
  out["news"] = newsCount_;
  out["weatherValid"] = weather_.valid;
  out["timeSynced"] = hasValidTime();
  out["lastError"] = lastError_;
}
