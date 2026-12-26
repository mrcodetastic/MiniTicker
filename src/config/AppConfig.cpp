#include "AppConfig.hpp"

#include <cstring>

#include "util/StrUtil.hpp"

#ifdef ARDUINO
#include <LittleFS.h>
#include "util/Log.hpp"

namespace {

constexpr const char* kConfigPath = "/config.json";

uint8_t clampWeight(int v) {
  return static_cast<uint8_t>(constrain(v, 0, 5));
}

}  // namespace
#endif

WifiConfig::WifiConfig() {
  copyStr(hostname, sizeof(hostname), "miniticker");
}

WorldClockConfig::WorldClockConfig() : enabled(false) {
  name[0] = '\0';
  timezone[0] = '\0';
}

ProxyConfig::ProxyConfig() {
  copyStr(baseUrl, sizeof(baseUrl), "http://vibecoder.uk/iot/clarkepanel/index.php");
  copyStr(currency, sizeof(currency), "USD");
  copyStr(cryptoSymbols, sizeof(cryptoSymbols), "BTC,ETH");
  copyStr(stockSymbols, sizeof(stockSymbols), "AAPL,MSFT");
  copyStr(newsFeeds, sizeof(newsFeeds), "bbc");
  newsLimit = 6;
  weatherCityId[0] = '\0';
  copyStr(weatherCityName, sizeof(weatherCityName), "London,GB");
  copyStr(weatherUnits, sizeof(weatherUnits), "metric");

  clocks[0].enabled = true;
  copyStr(clocks[0].name, sizeof(clocks[0].name), "LON");
  copyStr(clocks[0].timezone, sizeof(clocks[0].timezone), "Europe/London");

  clocks[1].enabled = false;
  copyStr(clocks[1].name, sizeof(clocks[1].name), "NYC");
  copyStr(clocks[1].timezone, sizeof(clocks[1].timezone), "America/New_York");

  clocks[2].enabled = false;
  copyStr(clocks[2].name, sizeof(clocks[2].name), "TYO");
  copyStr(clocks[2].timezone, sizeof(clocks[2].timezone), "Asia/Tokyo");

  clocks[3].enabled = false;
  copyStr(clocks[3].name, sizeof(clocks[3].name), "SYD");
  copyStr(clocks[3].timezone, sizeof(clocks[3].timezone), "Australia/Sydney");
}

DisplayConfig::DisplayConfig()
    : scrollSpeedMs(30),
      pauseMs(1500),
      brightness(4),
      autoBrightness(true),
      ldrMin(25),
      ldrMax(900),
      offInDarkness(false),
      darkThreshold(30),
      quietHoursEnabled(false),
      quietStartHour(23),
      quietEndHour(7),
      quietShowClock(true),
      use24hClock(true),
      spriteTransitions(true),
      screensaverMode(0),
      screensaverSec(10),
      weightClock(2),
      weightQuotes(2),
      weightWeather(1),
      weightNews(1),
      weightCountdown(0),
      weightCustom(0),
      weightScreensaver(1) {
  copyStr(customMessage, sizeof(customMessage), "Hello from MiniTicker!");
}

CountdownConfig::CountdownConfig() : targetEpoch(0) {
  copyStr(label, sizeof(label), "EVENT");
}

void AppConfig::resetDefaults() {
  wifi = WifiConfig();
  proxy = ProxyConfig();
  display = DisplayConfig();
  countdown = CountdownConfig();
}

#ifdef ARDUINO
bool AppConfig::load() {
  if (!LittleFS.exists(kConfigPath)) {
    LOGLN("[cfg] /config.json not found, using defaults");
    return false;
  }
  File f = LittleFS.open(kConfigPath, "r");
  if (!f) {
    LOGLN("[cfg] failed to open /config.json for reading");
    return false;
  }

  DynamicJsonDocument doc(2560);
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    LOGF("[cfg] deserialize failed: %s\n", err.c_str());
    return false;
  }
  fromJson(doc.as<JsonObjectConst>());
  LOGF("[cfg] loaded (hostname='%s')\n", wifi.hostname);
  return true;
}

bool AppConfig::save() const {
  DynamicJsonDocument doc(2560);
  JsonObject root = doc.to<JsonObject>();
  toJson(root);

  File f = LittleFS.open(kConfigPath, "w");
  if (!f) {
    LOGLN("[cfg] failed to open /config.json for writing");
    return false;
  }
  size_t written = serializeJson(doc, f);
  f.close();
  LOGF("[cfg] saved %u bytes (hostname='%s')\n",
       static_cast<unsigned>(written), wifi.hostname);
  return written > 0;
}

void AppConfig::toJson(JsonObject& out) const {
  JsonObject w = out.createNestedObject(F("wifi"));
  w[F("hostname")] = static_cast<const char*>(wifi.hostname);

  JsonObject p = out.createNestedObject(F("proxy"));
  p[F("baseUrl")] = static_cast<const char*>(proxy.baseUrl);
  p[F("currency")] = static_cast<const char*>(proxy.currency);
  p[F("cryptoSymbols")] = static_cast<const char*>(proxy.cryptoSymbols);
  p[F("stockSymbols")] = static_cast<const char*>(proxy.stockSymbols);
  p[F("newsFeeds")] = static_cast<const char*>(proxy.newsFeeds);
  p[F("newsLimit")] = proxy.newsLimit;
  p[F("weatherCityId")] = static_cast<const char*>(proxy.weatherCityId);
  p[F("weatherCityName")] = static_cast<const char*>(proxy.weatherCityName);
  p[F("weatherUnits")] = static_cast<const char*>(proxy.weatherUnits);
  JsonArray clocksArr = p.createNestedArray(F("clocks"));
  for (uint8_t i = 0; i < ProxyConfig::kMaxClocks; ++i) {
    JsonObject co = clocksArr.createNestedObject();
    co[F("enabled")] = proxy.clocks[i].enabled;
    co[F("name")] = static_cast<const char*>(proxy.clocks[i].name);
    co[F("timezone")] = static_cast<const char*>(proxy.clocks[i].timezone);
  }

  JsonObject d = out.createNestedObject(F("display"));
  d[F("scrollSpeedMs")] = display.scrollSpeedMs;
  d[F("pauseMs")] = display.pauseMs;
  d[F("brightness")] = display.brightness;
  d[F("autoBrightness")] = display.autoBrightness;
  d[F("ldrMin")] = display.ldrMin;
  d[F("ldrMax")] = display.ldrMax;
  d[F("offInDarkness")] = display.offInDarkness;
  d[F("darkThreshold")] = display.darkThreshold;
  d[F("quietHoursEnabled")] = display.quietHoursEnabled;
  d[F("quietStartHour")] = display.quietStartHour;
  d[F("quietEndHour")] = display.quietEndHour;
  d[F("quietShowClock")] = display.quietShowClock;
  d[F("use24hClock")] = display.use24hClock;
  d[F("spriteTransitions")] = display.spriteTransitions;
  d[F("screensaverMode")] = display.screensaverMode;
  d[F("screensaverSec")] = display.screensaverSec;
  d[F("weightClock")] = display.weightClock;
  d[F("weightQuotes")] = display.weightQuotes;
  d[F("weightWeather")] = display.weightWeather;
  d[F("weightNews")] = display.weightNews;
  d[F("weightCountdown")] = display.weightCountdown;
  d[F("weightCustom")] = display.weightCustom;
  d[F("weightScreensaver")] = display.weightScreensaver;
  d[F("customMessage")] = static_cast<const char*>(display.customMessage);

  JsonObject c = out.createNestedObject(F("countdown"));
  c[F("label")] = static_cast<const char*>(countdown.label);
  c[F("targetEpoch")] = countdown.targetEpoch;
}

void AppConfig::fromJson(JsonObjectConst in) {
  if (in.containsKey(F("wifi"))) {
    JsonObjectConst w = in[F("wifi")];
    if (w.containsKey(F("hostname"))) {
      const char* h = w[F("hostname")] | "miniticker";
      if (*h) copyStr(wifi.hostname, sizeof(wifi.hostname), h);
    }
  }

  if (in.containsKey(F("proxy"))) {
    JsonObjectConst p = in[F("proxy")];
    if (p.containsKey(F("baseUrl"))) copyStr(proxy.baseUrl, sizeof(proxy.baseUrl), p[F("baseUrl")] | "");
    if (p.containsKey(F("currency"))) copyStr(proxy.currency, sizeof(proxy.currency), p[F("currency")] | "USD");
    if (p.containsKey(F("cryptoSymbols"))) copyStr(proxy.cryptoSymbols, sizeof(proxy.cryptoSymbols), p[F("cryptoSymbols")] | "");
    if (p.containsKey(F("stockSymbols"))) copyStr(proxy.stockSymbols, sizeof(proxy.stockSymbols), p[F("stockSymbols")] | "");
    if (p.containsKey(F("newsFeeds"))) copyStr(proxy.newsFeeds, sizeof(proxy.newsFeeds), p[F("newsFeeds")] | "bbc");
    if (p.containsKey(F("newsLimit"))) proxy.newsLimit = constrain((int)(p[F("newsLimit")] | 6), 1, 10);
    if (p.containsKey(F("weatherCityId"))) copyStr(proxy.weatherCityId, sizeof(proxy.weatherCityId), p[F("weatherCityId")] | "");
    if (p.containsKey(F("weatherCityName"))) copyStr(proxy.weatherCityName, sizeof(proxy.weatherCityName), p[F("weatherCityName")] | "");
    if (p.containsKey(F("weatherUnits"))) copyStr(proxy.weatherUnits, sizeof(proxy.weatherUnits), p[F("weatherUnits")] | "metric");
    if (p.containsKey(F("clocks")) && p[F("clocks")].is<JsonArrayConst>()) {
      JsonArrayConst arr = p[F("clocks")].as<JsonArrayConst>();
      uint8_t idx = 0;
      for (JsonObjectConst co : arr) {
        if (idx >= ProxyConfig::kMaxClocks) break;
        proxy.clocks[idx].enabled = co[F("enabled")] | (idx == 0);
        copyStr(proxy.clocks[idx].name, sizeof(proxy.clocks[idx].name), co[F("name")] | "");
        copyStr(proxy.clocks[idx].timezone, sizeof(proxy.clocks[idx].timezone), co[F("timezone")] | "");
        ++idx;
      }
    } else if (p.containsKey(F("timezone"))) {
      copyStr(proxy.clocks[0].timezone, sizeof(proxy.clocks[0].timezone), p[F("timezone")] | "Europe/London");
      proxy.clocks[0].enabled = true;
    }
  }

  if (in.containsKey(F("display"))) {
    JsonObjectConst d = in[F("display")];
    if (d.containsKey(F("scrollSpeedMs"))) display.scrollSpeedMs = constrain((int)(d[F("scrollSpeedMs")] | 30), 8, 120);
    if (d.containsKey(F("pauseMs"))) display.pauseMs = constrain((int)(d[F("pauseMs")] | 1500), 0, 10000);
    if (d.containsKey(F("brightness"))) display.brightness = constrain((int)(d[F("brightness")] | 4), 0, 15);
    if (d.containsKey(F("autoBrightness"))) display.autoBrightness = d[F("autoBrightness")] | true;
    if (d.containsKey(F("ldrMin"))) display.ldrMin = constrain((int)(d[F("ldrMin")] | 25), 0, 1023);
    if (d.containsKey(F("ldrMax"))) display.ldrMax = constrain((int)(d[F("ldrMax")] | 900), 1, 1024);
    if (d.containsKey(F("offInDarkness"))) display.offInDarkness = d[F("offInDarkness")] | false;
    if (d.containsKey(F("darkThreshold"))) display.darkThreshold = constrain((int)(d[F("darkThreshold")] | 30), 0, 1023);
    if (d.containsKey(F("quietHoursEnabled"))) display.quietHoursEnabled = d[F("quietHoursEnabled")] | false;
    if (d.containsKey(F("quietStartHour"))) display.quietStartHour = constrain((int)(d[F("quietStartHour")] | 23), 0, 23);
    if (d.containsKey(F("quietEndHour"))) display.quietEndHour = constrain((int)(d[F("quietEndHour")] | 7), 0, 23);
    if (d.containsKey(F("quietShowClock"))) display.quietShowClock = d[F("quietShowClock")] | true;
    if (d.containsKey(F("use24hClock"))) display.use24hClock = d[F("use24hClock")] | true;
    if (d.containsKey(F("spriteTransitions"))) display.spriteTransitions = d[F("spriteTransitions")] | true;
    if (d.containsKey(F("screensaverMode"))) display.screensaverMode = constrain((int)(d[F("screensaverMode")] | 0), 0, 3);
    if (d.containsKey(F("screensaverSec"))) display.screensaverSec = constrain((int)(d[F("screensaverSec")] | 10), 3, 60);

    // Weighted slide frequencies (with fallback to legacy boolean keys)
    if (d.containsKey(F("weightClock"))) display.weightClock = clampWeight(d[F("weightClock")] | 2);
    else if (d.containsKey(F("showClock"))) display.weightClock = (d[F("showClock")] | true) ? 2 : 0;

    if (d.containsKey(F("weightQuotes"))) display.weightQuotes = clampWeight(d[F("weightQuotes")] | 2);
    else if (d.containsKey(F("showQuotes"))) display.weightQuotes = (d[F("showQuotes")] | true) ? 2 : 0;

    if (d.containsKey(F("weightWeather"))) display.weightWeather = clampWeight(d[F("weightWeather")] | 1);
    else if (d.containsKey(F("showWeather"))) display.weightWeather = (d[F("showWeather")] | true) ? 1 : 0;

    if (d.containsKey(F("weightNews"))) display.weightNews = clampWeight(d[F("weightNews")] | 1);
    else if (d.containsKey(F("showNews"))) display.weightNews = (d[F("showNews")] | true) ? 1 : 0;

    if (d.containsKey(F("weightCountdown"))) display.weightCountdown = clampWeight(d[F("weightCountdown")] | 0);
    else if (d.containsKey(F("showCountdown"))) display.weightCountdown = (d[F("showCountdown")] | false) ? 1 : 0;

    if (d.containsKey(F("weightCustom"))) display.weightCustom = clampWeight(d[F("weightCustom")] | 0);
    else if (d.containsKey(F("showCustomMessage"))) display.weightCustom = (d[F("showCustomMessage")] | false) ? 1 : 0;

    if (d.containsKey(F("weightScreensaver"))) display.weightScreensaver = clampWeight(d[F("weightScreensaver")] | 1);
    if (d.containsKey(F("customMessage"))) copyStr(display.customMessage, sizeof(display.customMessage), d[F("customMessage")] | "");
  }

  if (in.containsKey(F("countdown"))) {
    JsonObjectConst c = in[F("countdown")];
    if (c.containsKey(F("label"))) copyStr(countdown.label, sizeof(countdown.label), c[F("label")] | "EVENT");
    if (c.containsKey(F("targetEpoch"))) countdown.targetEpoch = c[F("targetEpoch")] | 0u;
  }
}
#endif
