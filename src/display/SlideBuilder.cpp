#include "SlideBuilder.hpp"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "util/QuoteFormat.hpp"
#include "util/StrUtil.hpp"

SlideBuilder::SlideBuilder() {
  reset();
}

void SlideBuilder::reset() {
  memset(slideAcc_, 0, sizeof(slideAcc_));
  clockIdx_ = 0;
  quoteIdx_ = 0;
  newsIdx_ = 0;
}

uint8_t SlideBuilder::slideWeight(const DisplayConfig& cfg, SlideKind kind) {
  switch (kind) {
    case SlideKind::Clock:       return cfg.weightClock;
    case SlideKind::Quotes:      return cfg.weightQuotes;
    case SlideKind::Weather:     return cfg.weightWeather;
    case SlideKind::News:        return cfg.weightNews;
    case SlideKind::Countdown:   return cfg.weightCountdown;
    case SlideKind::Custom:      return cfg.weightCustom;
    case SlideKind::Screensaver: return cfg.weightScreensaver;
    default:                     return 0;
  }
}

bool SlideBuilder::isReady(const DisplayConfig& cfg,
                           const CountdownConfig& countdown,
                           const SlideDataView& data,
                           SlideKind kind) {
  if (slideWeight(cfg, kind) == 0) return false;
  switch (kind) {
    case SlideKind::Clock:
      if (!data.hasValidTime) return false;
      for (uint8_t c = 0; c < SlideDataView::kMaxClocks; ++c) {
        if (data.clocks[c].ready) return true;
      }
      return false;
    case SlideKind::Quotes:      return data.quotes != nullptr && data.quoteCount > 0;
    case SlideKind::Weather:     return data.weather != nullptr && data.weather->valid;
    case SlideKind::News:        return data.news != nullptr && data.newsCount > 0;
    case SlideKind::Countdown:   return countdown.targetEpoch > 0 && data.hasValidTime;
    case SlideKind::Custom:      return cfg.customMessage[0] != '\0';
    case SlideKind::Screensaver: return true;
    default:                     return false;
  }
}

bool SlideBuilder::buildQuoteSlide(const SlideDataView& data, SlideSpec& out) {
  if (!data.quotes || data.quoteCount == 0) {
    quoteIdx_ = 0;
    return false;
  }
  if (quoteIdx_ >= data.quoteCount) quoteIdx_ = 0;
  const QuoteItem& q = data.quotes[quoteIdx_];

  char priceBuf[24];
  char pctBuf[16];
  formatQuotePrice(priceBuf, sizeof(priceBuf), q.price, -1, true);
  formatQuotePercent(pctBuf, sizeof(pctBuf), q.pct);

  snprintf(out.text, sizeof(out.text), "%s %s %s", q.symbol, priceBuf, pctBuf);
  out.scroll = true;
  out.pauseMs = 0;
  out.allowSprite = false;
  out.isScreensaver = false;

  quoteIdx_++;
  if (quoteIdx_ >= data.quoteCount) quoteIdx_ = 0;
  return true;
}

bool SlideBuilder::buildNewsSlide(const SlideDataView& data, SlideSpec& out) {
  if (!data.news || data.newsCount == 0) {
    newsIdx_ = 0;
    return false;
  }
  if (newsIdx_ >= data.newsCount) newsIdx_ = 0;
  const NewsItem& n = data.news[newsIdx_];

  snprintf(out.text, sizeof(out.text), "[%s] %s", n.source, n.title);
  out.scroll = true;
  out.pauseMs = 0;
  out.allowSprite = false;
  out.isScreensaver = false;

  newsIdx_++;
  if (newsIdx_ >= data.newsCount) newsIdx_ = 0;
  return true;
}

bool SlideBuilder::buildNext(const DisplayConfig& displayCfg,
                             const CountdownConfig& countdownCfg,
                             const SlideDataView& data,
                             SlideSpec& out) {
  constexpr uint8_t kCount = static_cast<uint8_t>(SlideKind::Count);

  out.text[0] = '\0';
  out.pauseMs = 0;
  out.scroll = false;
  out.allowSprite = false;
  out.isScreensaver = false;

  // Finish an in-progress batch of quotes or news before scheduling a new slot.
  if (quoteIdx_ > 0 && slideWeight(displayCfg, SlideKind::Quotes) > 0 && buildQuoteSlide(data, out)) {
    return true;
  }
  if (newsIdx_ > 0 && slideWeight(displayCfg, SlideKind::News) > 0 && buildNewsSlide(data, out)) {
    return true;
  }

  // Smooth Weighted Round-Robin: spreads high-weight slides evenly across the cycle
  // instead of repeating them back-to-back.
  int16_t totalWeight = 0;
  int bestIdx = -1;
  for (uint8_t i = 0; i < kCount; ++i) {
    SlideKind k = static_cast<SlideKind>(i);
    if (!isReady(displayCfg, countdownCfg, data, k)) continue;
    uint8_t w = slideWeight(displayCfg, k);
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
    int found = -1;
    for (uint8_t step = 0; step < SlideDataView::kMaxClocks; ++step) {
      uint8_t c = static_cast<uint8_t>((clockIdx_ + step) % SlideDataView::kMaxClocks);
      if (data.clocks[c].ready) {
        found = c;
        break;
      }
    }
    if (found < 0) return false;

    uint8_t idx = static_cast<uint8_t>(found);
    uint8_t h = data.clocks[idx].hour;
    uint8_t m = data.clocks[idx].minute;
    const char* name = data.clocks[idx].name;

    char timeBuf[12];
    if (displayCfg.use24hClock) {
      snprintf(timeBuf, sizeof(timeBuf), "%02u:%02u", h, m);
    } else {
      uint8_t h12 = h % 12;
      if (h12 == 0) h12 = 12;
      snprintf(timeBuf, sizeof(timeBuf), "%u:%02u%s", h12, m, h >= 12 ? "p" : "a");
    }

    if (name && name[0] != '\0') {
      snprintf(out.text, sizeof(out.text), "%s %s", name, timeBuf);
    } else {
      copyStr(out.text, sizeof(out.text), timeBuf);
    }

    uint16_t doubled = static_cast<uint16_t>(displayCfg.pauseMs * 2);
    out.pauseMs = (doubled < 3500) ? 3500 : doubled;
    out.scroll = false;
    out.allowSprite = true;
    clockIdx_ = static_cast<uint8_t>((idx + 1) % SlideDataView::kMaxClocks);
    return true;
  }

  if (chosen == SlideKind::Quotes) {
    return buildQuoteSlide(data, out);
  }

  if (chosen == SlideKind::Weather) {
    const WeatherData& w = *data.weather;
    const char* units = data.weatherUnits ? data.weatherUnits : "metric";
    char unitChar = (strcasecmp(units, "imperial") == 0) ? 'F' : 'C';
    snprintf(out.text, sizeof(out.text), "%s %.0f%c %s",
             w.name, static_cast<double>(w.temp), unitChar, w.summary);
    out.scroll = true;
    return true;
  }

  if (chosen == SlideKind::News) {
    return buildNewsSlide(data, out);
  }

  if (chosen == SlideKind::Countdown) {
    uint32_t nowSec = data.currentUtcEpoch;
    if (countdownCfg.targetEpoch > nowSec) {
      uint32_t diff = countdownCfg.targetEpoch - nowSec;
      uint32_t days = diff / 86400u;
      uint32_t hours = (diff % 86400u) / 3600u;
      snprintf(out.text, sizeof(out.text), "%s: %lud %luh", countdownCfg.label,
               static_cast<unsigned long>(days), static_cast<unsigned long>(hours));
    } else {
      snprintf(out.text, sizeof(out.text), "%s: NOW!", countdownCfg.label);
    }
    out.scroll = true;
    return true;
  }

  if (chosen == SlideKind::Custom) {
    copyStr(out.text, sizeof(out.text), displayCfg.customMessage);
    out.scroll = true;
    return true;
  }

  if (chosen == SlideKind::Screensaver) {
    out.isScreensaver = true;
    return true;
  }

  return false;
}
