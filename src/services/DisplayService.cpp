#include "DisplayService.hpp"

#include <cstdio>
#include <cstring>

#include "util/QuoteFormat.hpp"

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
      idleBetweenSlides_(true),
      lastDisplayEnabled_(true),
      wasPomodoroActive_(false),
      lastBrightness_(4),
      clockIdx_(0),
      quoteIdx_(0),
      newsIdx_(0),
      lastPomodoroDrawMs_(0),
      lastQuietClockMs_(0),
      screensaverActive_(false),
      activeSaverEffect_(1),
      saverEndMs_(0),
      saverLastFrameMs_(0),
      snakeLen_(6),
      foodX_(32),
      foodY_(4) {
  currentText_[0] = '\0';
  memset(slideAcc_, 0, sizeof(slideAcc_));
  memset(snakeX_, 0, sizeof(snakeX_));
  memset(snakeY_, 0, sizeof(snakeY_));
  memset(rainY_, -1, sizeof(rainY_));
  memset(rainLen_, 3, sizeof(rainLen_));
}

void DisplayService::begin(const DisplayConfig& config) {
  config_ = config;
  parola_.begin();
  parola_.setIntensity(constrain(config_.brightness, 0, 15));
  parola_.displayClear();
}

void DisplayService::applyConfig(const DisplayConfig& config) {
  config_ = config;
  parola_.setSpeed(config_.scrollSpeedMs);
}

void DisplayService::showBootBanner() {
  parola_.displayText("MiniTicker", PA_CENTER, 40, 600, PA_OPENING_CURSOR, PA_NO_EFFECT);
  while (!parola_.displayAnimate()) {
    yield();
  }
}

void DisplayService::showIpBanner(const String& ip) {
  char buf[40];
  snprintf(buf, sizeof(buf), "IP: %s", ip.c_str());
  parola_.displayText(buf, PA_LEFT, 28, 0, PA_SCROLL_LEFT, PA_SCROLL_LEFT);
  while (!parola_.displayAnimate()) {
    yield();
  }
}

void DisplayService::showOtaProgress(uint8_t percent) {
  char buf[24];
  snprintf(buf, sizeof(buf), "OTA %u%%", percent);
  strncpy(currentText_, buf, sizeof(currentText_) - 1);
  currentText_[sizeof(currentText_) - 1] = '\0';
  parola_.displayClear();
  parola_.displayText(currentText_, PA_CENTER, 0, 0, PA_PRINT, PA_NO_EFFECT);
  parola_.displayAnimate();
}

void DisplayService::tickAnimation() {
  parola_.displayAnimate();
}

uint8_t DisplayService::slideWeight(SlideKind kind) const {
  switch (kind) {
    case SlideKind::Clock:       return config_.weightClock;
    case SlideKind::Quotes:      return config_.weightQuotes;
    case SlideKind::Weather:     return config_.weightWeather;
    case SlideKind::News:        return config_.weightNews;
    case SlideKind::Countdown:   return config_.weightCountdown;
    case SlideKind::Custom:      return config_.weightCustom;
    case SlideKind::Screensaver: return config_.weightScreensaver;
    default:                     return 0;
  }
}

void DisplayService::startText(const char* text, bool scroll, uint16_t pauseMs, bool allowSprite) {
  strncpy(currentText_, text ? text : "", sizeof(currentText_) - 1);
  currentText_[sizeof(currentText_) - 1] = '\0';
  idleBetweenSlides_ = false;

  if (scroll || strlen(currentText_) > 11) {
    parola_.displayText(currentText_, PA_LEFT, config_.scrollSpeedMs, pauseMs, PA_SCROLL_LEFT, PA_SCROLL_LEFT);
  } else if (allowSprite && config_.spriteTransitions && (random(100) < 35)) {
    if (random(2) == 0) {
      parola_.setSpriteData(kPacmanSprite, kPacmanWidth, kPacmanFrames,
                            kPacmanSprite, kPacmanWidth, kPacmanFrames);
    } else {
      parola_.setSpriteData(kRocketSprite, kRocketWidth, kRocketFrames,
                            kRocketSprite, kRocketWidth, kRocketFrames);
    }
    parola_.displayText(currentText_, PA_CENTER, config_.scrollSpeedMs, pauseMs, PA_PRINT, PA_SPRITE);
  } else {
    parola_.displayText(currentText_, PA_CENTER, config_.scrollSpeedMs, pauseMs, PA_PRINT, PA_NO_EFFECT);
  }
}

void DisplayService::renderPomodoro(const PomodoroService& pomodoro) {
  uint32_t rem = pomodoro.remainingSec();
  uint16_t mins = rem / 60;
  uint16_t secs = rem % 60;
  const char* tag = "W";
  if (pomodoro.state() == PomodoroState::Break) tag = "B";
  else if (pomodoro.state() == PomodoroState::Paused) tag = "P";

  snprintf(currentText_, sizeof(currentText_), "%s %02u:%02u", tag, mins, secs);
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
  idleBetweenSlides_ = true;
}

void DisplayService::startScreensaver(uint32_t nowMs) {
  screensaverActive_ = true;
  idleBetweenSlides_ = false;
  saverEndMs_ = nowMs + static_cast<uint32_t>(constrain(config_.screensaverSec, 3, 60)) * 1000UL;
  saverLastFrameMs_ = 0;

  if (config_.screensaverMode == 0) {
    activeSaverEffect_ = static_cast<uint8_t>(random(1, 4));  // 1..3
  } else {
    activeSaverEffect_ = constrain(config_.screensaverMode, 1, 3);
  }

  MD_MAX72XX* mx = parola_.getGraphicObject();
  if (mx) {
    mx->clear();
  }

  if (activeSaverEffect_ == 1) {
    strncpy(currentText_, "[Snake]", sizeof(currentText_) - 1);
    snakeLen_ = 6;
    for (uint8_t i = 0; i < snakeLen_; ++i) {
      snakeX_[i] = 10 - i;
      snakeY_[i] = 4;
    }
    foodX_ = random(0, 64);
    foodY_ = random(0, 8);
  } else if (activeSaverEffect_ == 2) {
    strncpy(currentText_, "[Matrix Rain]", sizeof(currentText_) - 1);
    for (int c = 0; c < 64; ++c) {
      rainY_[c] = -static_cast<int8_t>(random(0, 14));
      rainLen_[c] = static_cast<uint8_t>(random(2, 6));
    }
  } else {
    strncpy(currentText_, "[Sparkle]", sizeof(currentText_) - 1);
  }
}

void DisplayService::stepSnake(MD_MAX72XX* mx) {
  static const int8_t dx[4] = {1, -1, 0, 0};
  static const int8_t dy[4] = {0, 0, 1, -1};

  int8_t headX = snakeX_[0];
  int8_t headY = snakeY_[0];

  int bestDist = 999;
  int8_t bestX = headX;
  int8_t bestY = headY;
  bool found = false;

  for (int d = 0; d < 4; ++d) {
    int8_t nx = (headX + dx[d] + 64) % 64;
    int8_t ny = headY + dy[d];
    if (ny < 0 || ny >= 8) continue;

    bool hitBody = false;
    for (uint8_t i = 0; i < snakeLen_ - 1; ++i) {
      if (snakeX_[i] == nx && snakeY_[i] == ny) {
        hitBody = true;
        break;
      }
    }
    if (hitBody) continue;

    int dist = abs(nx - foodX_) + abs(ny - foodY_);
    if (dist < bestDist) {
      bestDist = dist;
      bestX = nx;
      bestY = ny;
      found = true;
    }
  }

  if (!found) {
    // Reset snake if cornered
    snakeLen_ = 6;
    bestX = (headX + 1) % 64;
    bestY = headY;
  }

  bool ate = (bestX == foodX_ && bestY == foodY_);
  if (ate && snakeLen_ < kMaxSnakeLen) {
    snakeLen_++;
  }
  for (int i = snakeLen_ - 1; i > 0; --i) {
    snakeX_[i] = snakeX_[i - 1];
    snakeY_[i] = snakeY_[i - 1];
  }
  snakeX_[0] = bestX;
  snakeY_[0] = bestY;

  if (ate) {
    foodX_ = random(0, 64);
    foodY_ = random(0, 8);
  }

  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
  mx->clear();
  for (uint8_t i = 0; i < snakeLen_; ++i) {
    mx->setPoint(snakeY_[i], snakeX_[i], true);
  }
  mx->setPoint(foodY_, foodX_, (millis() / 150) % 2 == 0);
  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::ON);
}

void DisplayService::stepMatrixRain(MD_MAX72XX* mx) {
  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
  mx->clear();
  for (int c = 0; c < 64; ++c) {
    rainY_[c]++;
    if (rainY_[c] - rainLen_[c] > 8) {
      rainY_[c] = -static_cast<int8_t>(random(1, 10));
      rainLen_[c] = static_cast<uint8_t>(random(2, 6));
    }
    for (int k = 0; k < rainLen_[c]; ++k) {
      int y = rainY_[c] - k;
      if (y >= 0 && y < 8) {
        mx->setPoint(y, c, true);
      }
    }
  }
  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::ON);
}

void DisplayService::stepSparkle(MD_MAX72XX* mx) {
  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
  for (int i = 0; i < 6; ++i) {
    mx->setPoint(random(0, 8), random(0, 64), random(0, 100) < 35);
  }
  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::ON);
}

void DisplayService::tickScreensaver(uint32_t nowMs) {
  if (static_cast<int32_t>(nowMs - saverEndMs_) >= 0) {
    screensaverActive_ = false;
    parola_.displayClear();
    idleBetweenSlides_ = true;
    return;
  }

  uint16_t frameMs = (activeSaverEffect_ == 1) ? 75 : (activeSaverEffect_ == 2 ? 90 : 80);
  if ((nowMs - saverLastFrameMs_) < frameMs) {
    return;
  }
  saverLastFrameMs_ = nowMs;

  MD_MAX72XX* mx = parola_.getGraphicObject();
  if (!mx) return;

  if (activeSaverEffect_ == 1) {
    stepSnake(mx);
  } else if (activeSaverEffect_ == 2) {
    stepMatrixRain(mx);
  } else {
    stepSparkle(mx);
  }
}

bool DisplayService::buildNextSlide(const ProxyDataService& data, const CountdownConfig& countdown) {
  constexpr uint8_t kCount = static_cast<uint8_t>(SlideKind::Count);

  // If we are mid-sequence through quotes or news, finish the current batch first.
  auto showQuoteItem = [&]() -> bool {
    if (data.quoteCount() == 0) {
      quoteIdx_ = 0;
      return false;
    }
    if (quoteIdx_ >= data.quoteCount()) quoteIdx_ = 0;
    const QuoteItem& q = data.quote(quoteIdx_);
    char priceBuf[24];
    char pctBuf[16];
    formatQuotePrice(priceBuf, sizeof(priceBuf), q.price, -1, true);
    formatQuotePercent(pctBuf, sizeof(pctBuf), q.pct);

    char buf[72];
    snprintf(buf, sizeof(buf), "%s %s %s", q.symbol, priceBuf, pctBuf);
    startText(buf, true, 0);

    quoteIdx_++;
    if (quoteIdx_ >= data.quoteCount()) quoteIdx_ = 0;
    return true;
  };

  auto showNewsItem = [&]() -> bool {
    if (data.newsCount() == 0) {
      newsIdx_ = 0;
      return false;
    }
    if (newsIdx_ >= data.newsCount()) newsIdx_ = 0;
    const NewsItem& n = data.news(newsIdx_);
    char buf[180];
    snprintf(buf, sizeof(buf), "[%s] %s", n.source, n.title);
    startText(buf, true, 0);

    newsIdx_++;
    if (newsIdx_ >= data.newsCount()) newsIdx_ = 0;
    return true;
  };

  if (quoteIdx_ > 0 && slideWeight(SlideKind::Quotes) > 0 && showQuoteItem()) return true;
  if (newsIdx_ > 0 && slideWeight(SlideKind::News) > 0 && showNewsItem()) return true;

  auto isReady = [&](SlideKind kind) -> bool {
    if (slideWeight(kind) == 0) return false;
    switch (kind) {
      case SlideKind::Clock:
        if (!data.hasValidTime()) return false;
        for (uint8_t c = 0; c < ProxyDataService::kMaxClocks; ++c) {
          if (data.isClockReady(c)) return true;
        }
        return false;
      case SlideKind::Quotes:      return data.quoteCount() > 0;
      case SlideKind::Weather:     return data.weather().valid;
      case SlideKind::News:        return data.newsCount() > 0;
      case SlideKind::Countdown:   return countdown.targetEpoch > 0 && data.hasValidTime();
      case SlideKind::Custom:      return config_.customMessage[0] != '\0';
      case SlideKind::Screensaver: return true;
      default:                     return false;
    }
  };

  // Smooth Weighted Round-Robin: spreads high-weight slides evenly across the cycle
  // instead of repeating them back-to-back.
  int16_t totalWeight = 0;
  int bestIdx = -1;
  for (uint8_t i = 0; i < kCount; ++i) {
    SlideKind k = static_cast<SlideKind>(i);
    if (!isReady(k)) continue;
    uint8_t w = slideWeight(k);
    slideAcc_[i] += w;
    totalWeight += w;
    if (bestIdx < 0 || slideAcc_[i] > slideAcc_[bestIdx]) {
      bestIdx = i;
    }
  }

  if (bestIdx < 0) return false;
  slideAcc_[bestIdx] -= totalWeight;

  SlideKind chosen = static_cast<SlideKind>(bestIdx);

  if (chosen == SlideKind::Clock) {
    // Show ONE enabled clock for longer, then advance clockIdx_ for the next Clock slot
    int found = -1;
    for (uint8_t step = 0; step < ProxyDataService::kMaxClocks; ++step) {
      uint8_t c = (clockIdx_ + step) % ProxyDataService::kMaxClocks;
      if (data.isClockReady(c)) {
        found = c;
        break;
      }
    }
    if (found >= 0) {
      uint8_t idx = static_cast<uint8_t>(found);
      uint8_t h = data.clockHour(idx);
      uint8_t m = data.clockMinute(idx);
      const char* name = data.clockName(idx);
      char timeBuf[12];
      if (config_.use24hClock) {
        snprintf(timeBuf, sizeof(timeBuf), "%02u:%02u", h, m);
      } else {
        uint8_t h12 = h % 12;
        if (h12 == 0) h12 = 12;
        snprintf(timeBuf, sizeof(timeBuf), "%u:%02u%s", h12, m, h >= 12 ? "p" : "a");
      }

      char buf[36];
      if (name && name[0] != '\0') {
        snprintf(buf, sizeof(buf), "%s %s", name, timeBuf);
      } else {
        snprintf(buf, sizeof(buf), "%s", timeBuf);
      }
      uint16_t holdMs = (config_.pauseMs * 2 < 3500) ? 3500 : (config_.pauseMs * 2);
      startText(buf, false, holdMs, true);
      clockIdx_ = (idx + 1) % ProxyDataService::kMaxClocks;
      return true;
    }
    return false;
  }

  if (chosen == SlideKind::Quotes) {
    return showQuoteItem();
  }

  if (chosen == SlideKind::Weather) {
    const WeatherData& w = data.weather();
    char unitChar = (strcasecmp(data.weatherUnits(), "imperial") == 0) ? 'F' : 'C';
    char buf[80];
    snprintf(buf, sizeof(buf), "%s %.0f%c %s", w.name, static_cast<double>(w.temp), unitChar, w.summary);
    startText(buf, true, 0);
    return true;
  }

  if (chosen == SlideKind::News) {
    return showNewsItem();
  }

  if (chosen == SlideKind::Countdown) {
    uint32_t nowSec = data.currentUtcEpoch();
    char buf[64];
    if (countdown.targetEpoch > nowSec) {
      uint32_t diff = countdown.targetEpoch - nowSec;
      uint32_t days = diff / 86400u;
      uint32_t hours = (diff % 86400u) / 3600u;
      snprintf(buf, sizeof(buf), "%s: %lud %luh", countdown.label,
               static_cast<unsigned long>(days), static_cast<unsigned long>(hours));
    } else {
      snprintf(buf, sizeof(buf), "%s: NOW!", countdown.label);
    }
    startText(buf, true, 0);
    return true;
  }

  if (chosen == SlideKind::Custom) {
    startText(config_.customMessage, true, 0);
    return true;
  }

  if (chosen == SlideKind::Screensaver) {
    startScreensaver(millis());
    return true;
  }

  return false;
}

void DisplayService::loop(uint32_t nowMs,
                          const NetworkService& network,
                          const ProxyDataService& data,
                          const BrightnessService& brightness,
                          const PomodoroService& pomodoro,
                          const OtaService& ota,
                          const CountdownConfig& countdown) {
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
    screensaverActive_ = false;
    char buf[24];
    snprintf(buf, sizeof(buf), "OTA %u%%", ota.progressPercent());
    if (strcmp(currentText_, buf) != 0) {
      startText(buf, false, 0);
    }
    parola_.displayAnimate();
    return;
  }

  if (network.isApMode()) {
    screensaverActive_ = false;
    if (parola_.displayAnimate() || currentText_[0] == '\0') {
      char buf[80];
      snprintf(buf, sizeof(buf), "SETUP: %s  192.168.4.1", network.apSsid());
      startText(buf, true, 0);
    }
    return;
  }

  if (pomodoro.isActive()) {
    screensaverActive_ = false;
    wasPomodoroActive_ = true;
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
    screensaverActive_ = false;
    if ((nowMs - lastQuietClockMs_) >= 5000) {
      lastQuietClockMs_ = nowMs;
      if (data.hasValidTime()) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%02u:%02u", data.currentHour(), data.currentMinute());
        if (strcmp(currentText_, buf) != 0) {
          startText(buf, false, 0);
        }
      }
    }
    parola_.displayAnimate();
    idleBetweenSlides_ = true;
    return;
  }

  if (screensaverActive_) {
    tickScreensaver(nowMs);
    return;
  }

  if (idleBetweenSlides_ || currentText_[0] == '\0') {
    if (!buildNextSlide(data, countdown)) {
      startText("MiniTicker", false, 2000, true);
    }
    return;
  }

  if (parola_.displayAnimate()) {
    idleBetweenSlides_ = true;
  }
}
