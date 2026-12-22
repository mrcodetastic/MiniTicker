#include <Arduino.h>
#include <LittleFS.h>

#include "config/AppConfig.hpp"
#include "services/BrightnessService.hpp"
#include "services/DisplayService.hpp"
#include "services/NetworkService.hpp"
#include "services/OtaService.hpp"
#include "services/PomodoroService.hpp"
#include "services/ProxyDataService.hpp"
#include "services/WebServerService.hpp"

namespace {

AppConfig gConfig;
DisplayService gDisplay;
NetworkService gNetwork;
ProxyDataService gData;
BrightnessService gBrightness;
PomodoroService gPomodoro;
OtaService gOta;
WebServerService gWebServer;

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println(F("\n[boot] MiniTicker starting..."));

  if (!LittleFS.begin()) {
    Serial.println(F("[fs] LittleFS mount failed, formatting..."));
    LittleFS.format();
    if (!LittleFS.begin()) {
      Serial.println(F("[fs] LittleFS mount failed after format!"));
    }
  } else {
    Serial.println(F("[fs] LittleFS mounted"));
  }

  bool cfgLoaded = gConfig.load();
  Serial.printf("[boot] config loaded=%s\n", cfgLoaded ? "true" : "false");
  gDisplay.begin(gConfig.display);
  gDisplay.showBootBanner();

  gBrightness.begin(gConfig.display);
  gNetwork.begin(gConfig.wifi, []() { gDisplay.tickAnimation(); });
  if (gNetwork.isConnected()) {
    gDisplay.showIpBanner(gNetwork.ip());
  }
  gData.begin(gConfig.proxy);
  gOta.begin(gConfig.wifi.hostname, [](uint8_t pct) { gDisplay.showOtaProgress(pct); });
  gWebServer.begin(gConfig, gNetwork, gData, gBrightness, gPomodoro, gOta, gDisplay);
  Serial.printf("[boot] ready! Open http://%s/ (freeHeap=%u)\n",
                gNetwork.ip().c_str(), static_cast<unsigned>(ESP.getFreeHeap()));
}

void loop() {
  uint32_t nowMs = millis();

  gNetwork.loop(nowMs);
  gOta.loop();
  gWebServer.loop();
  gPomodoro.loop(nowMs);
  gBrightness.loop(nowMs, gData.hasValidTime(), gData.currentHour());
  gDisplay.loop(nowMs, gNetwork, gData, gBrightness, gPomodoro, gOta, gConfig.countdown);
  gData.loop(nowMs, gNetwork.isConnected(), gDisplay.isIdleBetweenSlides() && !gOta.busy());

  yield();
}
