#include "ScreensaverEngine.hpp"

#include <cstring>

ScreensaverEngine::ScreensaverEngine()
    : active_(false),
      activeEffect_(1),
      endMs_(0),
      lastFrameMs_(0) {
  memset(&state_, 0, sizeof(state_));
}

const char* ScreensaverEngine::start(uint32_t nowMs, uint8_t mode, uint8_t durationSec, MD_MAX72XX* mx) {
  active_ = true;
  endMs_ = nowMs + static_cast<uint32_t>(constrain(durationSec, 3, 60)) * 1000UL;
  lastFrameMs_ = 0;

  if (mode == 0) {
    activeEffect_ = static_cast<uint8_t>(random(1, 4));  // 1..3
  } else {
    activeEffect_ = constrain(mode, 1, 3);
  }

  if (mx) {
    mx->clear();
  }

  if (activeEffect_ == 1) {
    state_.snake.len = 6;
    for (uint8_t i = 0; i < state_.snake.len; ++i) {
      state_.snake.x[i] = static_cast<int8_t>(10 - i);
      state_.snake.y[i] = 4;
    }
    state_.snake.foodX = static_cast<int8_t>(random(0, 64));
    state_.snake.foodY = static_cast<int8_t>(random(0, 8));
    return "[Snake]";
  }

  if (activeEffect_ == 2) {
    for (uint8_t c = 0; c < kMatrixCols; ++c) {
      state_.rain.cols[c].y = -static_cast<int8_t>(random(0, 14));
      state_.rain.cols[c].len = static_cast<uint8_t>(random(2, 6));
    }
    return "[Matrix Rain]";
  }

  return "[Sparkle]";
}

bool ScreensaverEngine::tick(uint32_t nowMs, MD_MAX72XX* mx) {
  if (!active_) return false;
  if (static_cast<int32_t>(nowMs - endMs_) >= 0) {
    active_ = false;
    return false;
  }

  uint16_t frameMs = (activeEffect_ == 1) ? 75 : (activeEffect_ == 2 ? 90 : 80);
  if ((nowMs - lastFrameMs_) < frameMs) {
    return true;
  }
  lastFrameMs_ = nowMs;

  if (!mx) return true;

  if (activeEffect_ == 1) {
    stepSnake(mx, nowMs);
  } else if (activeEffect_ == 2) {
    stepMatrixRain(mx);
  } else {
    stepSparkle(mx);
  }
  return true;
}

void ScreensaverEngine::stepSnake(MD_MAX72XX* mx, uint32_t nowMs) {
  static const int8_t dx[4] = {1, -1, 0, 0};
  static const int8_t dy[4] = {0, 0, 1, -1};

  SnakeState& s = state_.snake;
  int8_t headX = s.x[0];
  int8_t headY = s.y[0];

  int bestDist = 999;
  int8_t bestX = headX;
  int8_t bestY = headY;
  bool found = false;

  for (int d = 0; d < 4; ++d) {
    int8_t nx = static_cast<int8_t>((headX + dx[d] + 64) % 64);
    int8_t ny = static_cast<int8_t>(headY + dy[d]);
    if (ny < 0 || ny >= 8) continue;

    bool hitBody = false;
    for (uint8_t i = 0; i < s.len - 1; ++i) {
      if (s.x[i] == nx && s.y[i] == ny) {
        hitBody = true;
        break;
      }
    }
    if (hitBody) continue;

    int dist = abs(nx - s.foodX) + abs(ny - s.foodY);
    if (dist < bestDist) {
      bestDist = dist;
      bestX = nx;
      bestY = ny;
      found = true;
    }
  }

  if (!found) {
    // Reset snake if cornered
    s.len = 6;
    bestX = static_cast<int8_t>((headX + 1) % 64);
    bestY = headY;
  }

  bool ate = (bestX == s.foodX && bestY == s.foodY);
  if (ate && s.len < kMaxSnakeLen) {
    s.len++;
  }
  for (int i = s.len - 1; i > 0; --i) {
    s.x[i] = s.x[i - 1];
    s.y[i] = s.y[i - 1];
  }
  s.x[0] = bestX;
  s.y[0] = bestY;

  if (ate) {
    s.foodX = static_cast<int8_t>(random(0, 64));
    s.foodY = static_cast<int8_t>(random(0, 8));
  }

  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
  mx->clear();
  for (uint8_t i = 0; i < s.len; ++i) {
    mx->setPoint(s.y[i], s.x[i], true);
  }
  mx->setPoint(s.foodY, s.foodX, (nowMs / 150) % 2 == 0);
  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::ON);
}

void ScreensaverEngine::stepMatrixRain(MD_MAX72XX* mx) {
  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
  mx->clear();
  for (uint8_t c = 0; c < kMatrixCols; ++c) {
    int8_t y = static_cast<int8_t>(state_.rain.cols[c].y + 1);
    uint8_t len = state_.rain.cols[c].len;
    if (y - static_cast<int8_t>(len) > 8) {
      y = -static_cast<int8_t>(random(1, 10));
      len = static_cast<uint8_t>(random(2, 6));
      state_.rain.cols[c].len = len;
    }
    state_.rain.cols[c].y = y;

    for (uint8_t k = 0; k < len; ++k) {
      int py = y - static_cast<int>(k);
      if (py >= 0 && py < 8) {
        mx->setPoint(py, c, true);
      }
    }
  }
  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::ON);
}

void ScreensaverEngine::stepSparkle(MD_MAX72XX* mx) {
  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
  for (int i = 0; i < 6; ++i) {
    mx->setPoint(random(0, 8), random(0, 64), random(0, 100) < 35);
  }
  mx->control(MD_MAX72XX::UPDATE, MD_MAX72XX::ON);
}
