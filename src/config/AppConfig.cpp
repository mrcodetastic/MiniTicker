#include "AppConfig.hpp"

#include <LittleFS.h>
#include <cstring>

namespace {

constexpr const char* kConfigPath = "/config.json";

void copyStr(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  strncpy(dst, src, cap - 1);
  dst[cap - 1] = '\0';
}

uint8_t clampWeight(int v) {
  return static_cast<uint8_t>(constrain(v, 0, 5));
}

}  // namespace

WifiConfig::WifiConfig() {
  ssid[0] = '\0';
  password[0] = '\0';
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

bool AppConfig::load() {
  if (!LittleFS.exists(kConfigPath)) {
    Serial.println(F("[cfg] /config.json not found, using defaults"));
    return false;
  }
  File f = LittleFS.open(kConfigPath, "r");
  if (!f) {
    Serial.println(F("[cfg] failed to open /config.json for reading"));
    return false;
  }

  DynamicJsonDocument doc(2560);
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    Serial.printf("[cfg] deserialize failed: %s\n", err.c_str());
    return false;
  }
  fromJson(doc.as<JsonObjectConst>());
  Serial.printf("[cfg] loaded (ssid='%s')\n", wifi.ssid);
  return true;
}

bool AppConfig::save() const {
  DynamicJsonDocument doc(2560);
  JsonObject root = doc.to<JsonObject>();
  toJson(root, false);

  File f = LittleFS.open(kConfigPath, "w");
  if (!f) {
    Serial.println(F("[cfg] failed to open /config.json for writing"));
    return false;
  }
  size_t written = serializeJson(doc, f);
  f.close();
  Serial.printf("[cfg] saved %u bytes (ssid='%s')\n", static_cast<unsigned>(written), wifi.ssid);
  return written > 0;
}

void AppConfig::toJson(JsonObject& out, bool maskPassword) const {
  JsonObject w = out.createNestedObject("wifi");
  w["ssid"] = wifi.ssid;
  w["password"] = (maskPassword && wifi.password[0] != '\0') ? "********" : wifi.password;
  w["hostname"] = wifi.hostname;

  JsonObject p = out.createNestedObject("proxy");
  p["baseUrl"] = proxy.baseUrl;
  p["currency"] = proxy.currency;
  p["cryptoSymbols"] = proxy.cryptoSymbols;
  p["stockSymbols"] = proxy.stockSymbols;
  p["newsFeeds"] = proxy.newsFeeds;
  p["newsLimit"] = proxy.newsLimit;
  p["weatherCityId"] = proxy.weatherCityId;
  p["weatherCityName"] = proxy.weatherCityName;
  p["weatherUnits"] = proxy.weatherUnits;
  JsonArray clocksArr = p.createNestedArray("clocks");
  for (uint8_t i = 0; i < ProxyConfig::kMaxClocks; ++i) {
    JsonObject co = clocksArr.createNestedObject();
    co["enabled"] = proxy.clocks[i].enabled;
    co["name"] = proxy.clocks[i].name;
    co["timezone"] = proxy.clocks[i].timezone;
  }

  JsonObject d = out.createNestedObject("display");
  d["scrollSpeedMs"] = display.scrollSpeedMs;
  d["pauseMs"] = display.pauseMs;
  d["brightness"] = display.brightness;
  d["autoBrightness"] = display.autoBrightness;
  d["ldrMin"] = display.ldrMin;
  d["ldrMax"] = display.ldrMax;
  d["offInDarkness"] = display.offInDarkness;
  d["darkThreshold"] = display.darkThreshold;
  d["quietHoursEnabled"] = display.quietHoursEnabled;
  d["quietStartHour"] = display.quietStartHour;
  d["quietEndHour"] = display.quietEndHour;
  d["quietShowClock"] = display.quietShowClock;
  d["use24hClock"] = display.use24hClock;
  d["spriteTransitions"] = display.spriteTransitions;
  d["screensaverMode"] = display.screensaverMode;
  d["screensaverSec"] = display.screensaverSec;
  d["weightClock"] = display.weightClock;
  d["weightQuotes"] = display.weightQuotes;
  d["weightWeather"] = display.weightWeather;
  d["weightNews"] = display.weightNews;
  d["weightCountdown"] = display.weightCountdown;
  d["weightCustom"] = display.weightCustom;
  d["weightScreensaver"] = display.weightScreensaver;
  d["customMessage"] = display.customMessage;

  JsonObject c = out.createNestedObject("countdown");
  c["label"] = countdown.label;
  c["targetEpoch"] = countdown.targetEpoch;
}

void AppConfig::fromJson(JsonObjectConst in) {
  if (in.containsKey("wifi")) {
    JsonObjectConst w = in["wifi"];
    if (w.containsKey("ssid")) copyStr(wifi.ssid, sizeof(wifi.ssid), w["ssid"] | "");
    if (w.containsKey("password")) {
      const char* pw = w["password"] | "";
      if (strcmp(pw, "********") != 0) {
        copyStr(wifi.password, sizeof(wifi.password), pw);
      }
    }
    if (w.containsKey("hostname")) {
      const char* h = w["hostname"] | "miniticker";
      if (*h) copyStr(wifi.hostname, sizeof(wifi.hostname), h);
    }
  }

  if (in.containsKey("proxy")) {
    JsonObjectConst p = in["proxy"];
    if (p.containsKey("baseUrl")) copyStr(proxy.baseUrl, sizeof(proxy.baseUrl), p["baseUrl"] | "");
    if (p.containsKey("currency")) copyStr(proxy.currency, sizeof(proxy.currency), p["currency"] | "USD");
    if (p.containsKey("cryptoSymbols")) copyStr(proxy.cryptoSymbols, sizeof(proxy.cryptoSymbols), p["cryptoSymbols"] | "");
    if (p.containsKey("stockSymbols")) copyStr(proxy.stockSymbols, sizeof(proxy.stockSymbols), p["stockSymbols"] | "");
    if (p.containsKey("newsFeeds")) copyStr(proxy.newsFeeds, sizeof(proxy.newsFeeds), p["newsFeeds"] | "bbc");
    if (p.containsKey("newsLimit")) proxy.newsLimit = constrain((int)(p["newsLimit"] | 6), 1, 10);
    if (p.containsKey("weatherCityId")) copyStr(proxy.weatherCityId, sizeof(proxy.weatherCityId), p["weatherCityId"] | "");
    if (p.containsKey("weatherCityName")) copyStr(proxy.weatherCityName, sizeof(proxy.weatherCityName), p["weatherCityName"] | "");
    if (p.containsKey("weatherUnits")) copyStr(proxy.weatherUnits, sizeof(proxy.weatherUnits), p["weatherUnits"] | "metric");
    if (p.containsKey("clocks") && p["clocks"].is<JsonArrayConst>()) {
      JsonArrayConst arr = p["clocks"].as<JsonArrayConst>();
      uint8_t idx = 0;
      for (JsonObjectConst co : arr) {
        if (idx >= ProxyConfig::kMaxClocks) break;
        proxy.clocks[idx].enabled = co["enabled"] | (idx == 0);
        copyStr(proxy.clocks[idx].name, sizeof(proxy.clocks[idx].name), co["name"] | "");
        copyStr(proxy.clocks[idx].timezone, sizeof(proxy.clocks[idx].timezone), co["timezone"] | "");
        ++idx;
      }
    } else if (p.containsKey("timezone")) {
      copyStr(proxy.clocks[0].timezone, sizeof(proxy.clocks[0].timezone), p["timezone"] | "Europe/London");
      proxy.clocks[0].enabled = true;
    }
  }

  if (in.containsKey("display")) {
    JsonObjectConst d = in["display"];
    if (d.containsKey("scrollSpeedMs")) display.scrollSpeedMs = constrain((int)(d["scrollSpeedMs"] | 30), 8, 120);
    if (d.containsKey("pauseMs")) display.pauseMs = constrain((int)(d["pauseMs"] | 1500), 0, 10000);
    if (d.containsKey("brightness")) display.brightness = constrain((int)(d["brightness"] | 4), 0, 15);
    if (d.containsKey("autoBrightness")) display.autoBrightness = d["autoBrightness"] | true;
    if (d.containsKey("ldrMin")) display.ldrMin = constrain((int)(d["ldrMin"] | 25), 0, 1023);
    if (d.containsKey("ldrMax")) display.ldrMax = constrain((int)(d["ldrMax"] | 900), 1, 1024);
    if (d.containsKey("offInDarkness")) display.offInDarkness = d["offInDarkness"] | false;
    if (d.containsKey("darkThreshold")) display.darkThreshold = constrain((int)(d["darkThreshold"] | 30), 0, 1023);
    if (d.containsKey("quietHoursEnabled")) display.quietHoursEnabled = d["quietHoursEnabled"] | false;
    if (d.containsKey("quietStartHour")) display.quietStartHour = constrain((int)(d["quietStartHour"] | 23), 0, 23);
    if (d.containsKey("quietEndHour")) display.quietEndHour = constrain((int)(d["quietEndHour"] | 7), 0, 23);
    if (d.containsKey("quietShowClock")) display.quietShowClock = d["quietShowClock"] | true;
    if (d.containsKey("use24hClock")) display.use24hClock = d["use24hClock"] | true;
    if (d.containsKey("spriteTransitions")) display.spriteTransitions = d["spriteTransitions"] | true;
    if (d.containsKey("screensaverMode")) display.screensaverMode = constrain((int)(d["screensaverMode"] | 0), 0, 3);
    if (d.containsKey("screensaverSec")) display.screensaverSec = constrain((int)(d["screensaverSec"] | 10), 3, 60);

    // Weighted slide frequencies (with fallback to legacy boolean keys)
    if (d.containsKey("weightClock")) display.weightClock = clampWeight(d["weightClock"] | 2);
    else if (d.containsKey("showClock")) display.weightClock = (d["showClock"] | true) ? 2 : 0;

    if (d.containsKey("weightQuotes")) display.weightQuotes = clampWeight(d["weightQuotes"] | 2);
    else if (d.containsKey("showQuotes")) display.weightQuotes = (d["showQuotes"] | true) ? 2 : 0;

    if (d.containsKey("weightWeather")) display.weightWeather = clampWeight(d["weightWeather"] | 1);
    else if (d.containsKey("showWeather")) display.weightWeather = (d["showWeather"] | true) ? 1 : 0;

    if (d.containsKey("weightNews")) display.weightNews = clampWeight(d["weightNews"] | 1);
    else if (d.containsKey("showNews")) display.weightNews = (d["showNews"] | true) ? 1 : 0;

    if (d.containsKey("weightCountdown")) display.weightCountdown = clampWeight(d["weightCountdown"] | 0);
    else if (d.containsKey("showCountdown")) display.weightCountdown = (d["showCountdown"] | false) ? 1 : 0;

    if (d.containsKey("weightCustom")) display.weightCustom = clampWeight(d["weightCustom"] | 0);
    else if (d.containsKey("showCustomMessage")) display.weightCustom = (d["showCustomMessage"] | false) ? 1 : 0;

    if (d.containsKey("weightScreensaver")) display.weightScreensaver = clampWeight(d["weightScreensaver"] | 1);
    if (d.containsKey("customMessage")) copyStr(display.customMessage, sizeof(display.customMessage), d["customMessage"] | "");
  }

  if (in.containsKey("countdown")) {
    JsonObjectConst c = in["countdown"];
    if (c.containsKey("label")) copyStr(countdown.label, sizeof(countdown.label), c["label"] | "EVENT");
    if (c.containsKey("targetEpoch")) countdown.targetEpoch = c["targetEpoch"] | 0u;
  }
}
