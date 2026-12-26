#include <Arduino.h>
#include <LittleFS.h>

#include "AppContext.hpp"
#include "config/AppConfig.hpp"
#include "services/BrightnessService.hpp"
#include "services/DisplayService.hpp"
#include "services/NetworkService.hpp"
#include "services/OtaService.hpp"
#include "services/PomodoroService.hpp"
#include "services/ProxyDataService.hpp"
#include "services/WebServerService.hpp"
#include "util/Log.hpp"

namespace {

AppConfig gConfig;
DisplayService gDisplay;
NetworkService gNetwork;
ProxyDataService gData;
BrightnessService gBrightness;
PomodoroService gPomodoro;
OtaService gOta;
WebServerService gWebServer;

AppContext gContext{
    gConfig,
    gNetwork,
    gData,
    gBrightness,
    gPomodoro,
    gOta,
    gDisplay,
};

bool mountFilesystem() {
  if (LittleFS.begin()) {
    return true;
  }
  LOGLN("[fs] LittleFS mount failed, retrying once...");
  delay(100);
  return LittleFS.begin();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(100);
  LOGLN("\n[boot] MiniTicker starting...");

  if (mountFilesystem()) {
    LOGLN("[fs] LittleFS mounted");
  } else {
    // Do NOT auto-format on transient boot failures (e.g. USB brownout),
    // which would permanently wipe /www/* UI assets and /config.json.
    LOGLN("[fs] LittleFS unavailable, running with in-RAM defaults");
  }

  bool cfgLoaded = gConfig.load();
  LOGF("[boot] config loaded=%s\n", cfgLoaded ? "true" : "false");
  gDisplay.begin(gConfig.display);
  gDisplay.showBootBanner();

  gBrightness.begin(gConfig.display);
  gNetwork.begin(gConfig.wifi, []() { gDisplay.tickAnimation(); });

  char ipBuf[16];
  gNetwork.formatIp(ipBuf, sizeof(ipBuf));
  if (gNetwork.isConnected()) {
    gDisplay.showIpBanner(ipBuf);
  }

  gData.begin(gConfig.proxy);
  gOta.begin(gConfig.wifi, [](uint8_t pct) { gDisplay.showOtaProgress(pct); });
  gWebServer.begin(gContext);
  LOGF("[boot] ready! Open http://%s/ (freeHeap=%u)\n",
       ipBuf, static_cast<unsigned>(ESP.getFreeHeap()));
}

void loop() {
  uint32_t nowMs = millis();

  gNetwork.loop(nowMs);
  gOta.loop();
  gWebServer.loop();
  gPomodoro.loop(nowMs);
  gBrightness.loop(nowMs, gData.hasValidTime(), gData.currentHour());
  gDisplay.loop(nowMs, gNetwork, gData, gBrightness, gPomodoro, gOta, gConfig.countdown);
  gData.loop(nowMs,
             gNetwork.isConnected(),
             gDisplay.isIdleBetweenSlides() && !gOta.busy() && !gPomodoro.isActive());

  yield();
}
