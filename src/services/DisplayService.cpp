#include "DisplayService.hpp"

#include <cstdio>
#include <cstring>

#include "util/StrUtil.hpp"

namespace {

constexpr uint8_t kCsPin = D8;
constexpr uint8_t kMaxDevices = 8;
constexpr MD_MAX72XX::moduleType_t kHardwareType = MD_MAX72XX::FC16_HW;

// Classic sprites restored from Crypto-News-Ticker/src/CustomParola.hpp
constexpr uint8_t kPacmanFrames = 6;
constexpr uint8_t kPacmanWidth = 8;
const uint8_t PROGMEM kPacmanSprite[kPacmanFrames * kPacmanWidth] = {
    0x00, 0x81, 0xc3, 0xe7, 0xff, 0x7e, 0x7e, 0x3c,
    0x00, 0x42, 0xe7, 0xe7, 0xff, 0xff, 0x7e, 0x3c,
    0x24, 0x66, 0xe7, 0xff, 0xff, 0xff, 0x7e, 0x3c,
    0x3c, 0x7e, 0xff, 0xff, 0xff, 0xff, 0x7e, 0x3c,
    0x24, 0x66, 0xe7, 0xff, 0xff, 0xff, 0x7e, 0x3c,
    0x00, 0x42, 0xe7, 0xe7, 0xff, 0xff, 0x7e, 0x3c,
};

constexpr uint8_t kRocketFrames = 2;
constexpr uint8_t kRocketWidth = 11;
const uint8_t PROGMEM kRocketSprite[kRocketFrames * kRocketWidth] = {
    0x18, 0x24, 0x42, 0x81, 0x99, 0x18, 0x99, 0x18, 0xa5, 0x5a, 0x81,
    0x18, 0x24, 0x42, 0x81, 0x18, 0x99, 0x18, 0x99, 0x24, 0x42, 0x99,
};

}  // namespace

DisplayService::DisplayService()
    : parola_(kHardwareType, kCsPin, kMaxDevices),
      config_(nullptr),
      idleBetweenSlides_(true),
      lastDisplayEnabled_(true),
      wasPomodoroActive_(false),
      lastBrightness_(4),
      lastPomodoroDrawMs_(0),
      lastQuietClockMs_(0) {
  currentText_[0] = '\0';
}

void DisplayService::begin(const DisplayConfig& config) {
  config_ = &config;
  parola_.begin();
  parola_.setIntensity(constrain(config_->brightness, 0, 15));
  parola_.displayClear();
}

void DisplayService::onConfigChanged() {
  if (!config_) return;
  parola_.setSpeed(config_->scrollSpeedMs);
}

void DisplayService::showBootBanner() {
  parola_.displayText("MiniTicker", PA_CENTER, 40, 600, PA_OPENING_CURSOR, PA_NO_EFFECT);
  while (!parola_.displayAnimate()) {
    yield();
  }
}

void DisplayService::showIpBanner(const char* ip) {
  char buf[40];
  snprintf_P(buf, sizeof(buf), PSTR("IP: %s"), ip ? ip : "0.0.0.0");
  parola_.displayText(buf, PA_LEFT, 28, 0, PA_SCROLL_LEFT, PA_SCROLL_LEFT);
  while (!parola_.displayAnimate()) {
    yield();
  }
}

void DisplayService::showOtaProgress(uint8_t percent) {
  snprintf_P(currentText_, sizeof(currentText_), PSTR("OTA %u%%"), percent);
  parola_.displayClear();
  parola_.displayText(currentText_, PA_CENTER, 0, 0, PA_PRINT, PA_NO_EFFECT);
  parola_.displayAnimate();
}

void DisplayService::tickAnimation() {
  parola_.displayAnimate();
}

void DisplayService::startText(const char* text, bool scroll, uint16_t pauseMs, bool allowSprite) {
  copyStr(currentText_, sizeof(currentText_), text);
  idleBetweenSlides_ = false;
  uint16_t speed = config_ ? config_->scrollSpeedMs : 30;
  bool spritesEnabled = config_ ? config_->spriteTransitions : true;

  if (scroll || strlen(currentText_) > 11) {
    parola_.displayText(currentText_, PA_LEFT, speed, pauseMs, PA_SCROLL_LEFT, PA_SCROLL_LEFT);
  } else if (allowSprite && spritesEnabled && (random(100) < 35)) {
    if (random(2) == 0) {
      parola_.setSpriteData(kPacmanSprite, kPacmanWidth, kPacmanFrames,
                            kPacmanSprite, kPacmanWidth, kPacmanFrames);
    } else {
      parola_.setSpriteData(kRocketSprite, kRocketWidth, kRocketFrames,
                            kRocketSprite, kRocketWidth, kRocketFrames);
    }
    parola_.displayText(currentText_, PA_CENTER, speed, pauseMs, PA_PRINT, PA_SPRITE);
  } else {
    parola_.displayText(currentText_, PA_CENTER, speed, pauseMs, PA_PRINT, PA_NO_EFFECT);
  }
}

void DisplayService::renderPomodoro(const PomodoroService& pomodoro) {
  uint32_t rem = pomodoro.remainingSec();
  uint16_t mins = rem / 60;
  uint16_t secs = rem % 60;
  const char* tag = "W";
  if (pomodoro.state() == PomodoroState::Break) tag = "B";
  else if (pomodoro.state() == PomodoroState::Paused) tag = "P";

  snprintf_P(currentText_, sizeof(currentText_), PSTR("%s %02u:%02u"), tag, mins, secs);
  parola_.displayClear();
  parola_.displayText(currentText_, PA_CENTER, 0, 0, PA_PRINT, PA_NO_EFFECT);
  parola_.displayAnimate();

  // Draw 64-pixel progress bar on bottom row (row 7)
  MD_MAX72XX* mx = parola_.getGraphicObject();
  if (mx) {
    int filledCols = static_cast<int>(pomodoro.progressFraction() * 64.0f + 0.5f);
    mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
    for (int col = 0; col < 64; ++col) {
      mx->setPoint(7, col, col < filledCols);
    }
    mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::ON);
  }
  // Keep false so blocking proxy fetches do not stall the 1-second Pomodoro countdown.
  idleBetweenSlides_ = false;
}

void DisplayService::loop(uint32_t nowMs,
                          const NetworkService& network,
                          const ProxyDataService& data,
                          const BrightnessService& brightness,
                          const PomodoroService& pomodoro,
                          const OtaService& ota,
                          const CountdownConfig& countdown) {
  if (!config_) return;

  bool enabled = brightness.displayEnabled() || ota.busy() || network.isApMode() || pomodoro.isActive();
  if (enabled != lastDisplayEnabled_) {
    lastDisplayEnabled_ = enabled;
    parola_.displayShutdown(!enabled);
    if (enabled) {
      parola_.displayClear();
      lastBrightness_ = 255;  // Force intensity re-apply on wake (helps clone MAX7219s)
      idleBetweenSlides_ = true;
    }
  }
  if (!enabled) {
    idleBetweenSlides_ = true;
    return;
  }

  uint8_t targetB = brightness.targetBrightness();
  if (targetB != lastBrightness_) {
    lastBrightness_ = targetB;
    parola_.setIntensity(targetB);
  }

  if (ota.busy()) {
    screensaver_.stop();
    char buf[24];
    snprintf_P(buf, sizeof(buf), PSTR("OTA %u%%"), ota.progressPercent());
    if (strcmp(currentText_, buf) != 0) {
      startText(buf, false, 0);
    }
    parola_.displayAnimate();
    return;
  }

  if (network.isApMode()) {
    screensaver_.stop();
    if (parola_.displayAnimate() || currentText_[0] == '\0') {
      char buf[80];
      snprintf_P(buf, sizeof(buf), PSTR("SETUP: %s  192.168.4.1"), network.apSsid());
      startText(buf, true, 0);
    }
    return;
  }

  if (pomodoro.isActive()) {
    screensaver_.stop();
    wasPomodoroActive_ = true;
    idleBetweenSlides_ = false;
    if ((nowMs - lastPomodoroDrawMs_) >= 500) {
      lastPomodoroDrawMs_ = nowMs;
      renderPomodoro(pomodoro);
    }
    return;
  } else if (wasPomodoroActive_) {
    wasPomodoroActive_ = false;
    parola_.displayClear();
    idleBetweenSlides_ = true;
  }

  if (brightness.isQuietHours()) {
    screensaver_.stop();
    if ((nowMs - lastQuietClockMs_) >= 5000) {
      lastQuietClockMs_ = nowMs;
      uint8_t h = 0;
      uint8_t m = 0;
      if (data.getClockHm(0, h, m)) {
        char buf[16];
        snprintf_P(buf, sizeof(buf), PSTR("%02u:%02u"), h, m);
        if (strcmp(currentText_, buf) != 0) {
          startText(buf, false, 0);
        }
      }
    }
    parola_.displayAnimate();
    idleBetweenSlides_ = true;
    return;
  }

  if (screensaver_.isActive()) {
    if (!screensaver_.tick(nowMs, parola_.getGraphicObject())) {
      parola_.displayClear();
      idleBetweenSlides_ = true;
    }
    return;
  }

  if (idleBetweenSlides_ || currentText_[0] == '\0') {
    SlideSpec next;
    SlideDataView view = data.snapshot();
    if (slideBuilder_.buildNext(*config_, countdown, view, next)) {
      if (next.isScreensaver) {
        const char* label = screensaver_.start(
            nowMs, config_->screensaverMode, config_->screensaverSec, parola_.getGraphicObject());
        copyStr(currentText_, sizeof(currentText_), label);
        idleBetweenSlides_ = false;
      } else {
        startText(next.text, next.scroll, next.pauseMs, next.allowSprite);
      }
    } else {
      startText("MiniTicker", false, 2000, true);
    }
    return;
  }

  if (parola_.displayAnimate()) {
    idleBetweenSlides_ = true;
  }
}
