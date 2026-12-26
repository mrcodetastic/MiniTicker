#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config/AppConfig.hpp"
#include "data/TickerData.hpp"

struct SlideSpec {
  char text[192];
  uint16_t pauseMs;
  bool scroll;
  bool allowSprite;
  bool isScreensaver;
};

class SlideBuilder {
 public:
  SlideBuilder();

  void reset();
  bool buildNext(const DisplayConfig& displayCfg,
                 const CountdownConfig& countdownCfg,
                 const SlideDataView& data,
                 SlideSpec& out);

 private:
  enum class SlideKind : uint8_t {
    Clock = 0,
    Quotes,
    Weather,
    News,
    Countdown,
    Custom,
    Screensaver,
    Count
  };

  static uint8_t slideWeight(const DisplayConfig& cfg, SlideKind kind);
  static bool isReady(const DisplayConfig& cfg,
                      const CountdownConfig& countdown,
                      const SlideDataView& data,
                      SlideKind kind);
  bool buildQuoteSlide(const SlideDataView& data, SlideSpec& out);
  bool buildNewsSlide(const SlideDataView& data, SlideSpec& out);

  int16_t slideAcc_[static_cast<uint8_t>(SlideKind::Count)];
  uint8_t clockIdx_;
  uint8_t quoteIdx_;
  uint8_t newsIdx_;
};
