#include "QuoteFormat.hpp"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

int8_t autoDecimals(float price) {
  float a = fabsf(price);
  if (a >= 10000.0f) return 0;
  if (a >= 1.0f) return 2;
  if (a >= 0.01f) return 4;
  return 6;
}

void insertThousandsCommas(char* buf, size_t capacity) {
  char* dot = strchr(buf, '.');
  size_t intLen = dot ? static_cast<size_t>(dot - buf) : strlen(buf);
  size_t start = (buf[0] == '-' || buf[0] == '+') ? 1 : 0;
  if (intLen <= start + 3) return;

  size_t digits = intLen - start;
  size_t commas = (digits - 1) / 3;
  size_t totalLen = strlen(buf);
  if (totalLen + commas + 1 > capacity) return;

  char tmp[48];
  if (totalLen + commas + 1 > sizeof(tmp)) return;

  size_t w = 0;
  for (size_t i = 0; i < start; ++i) tmp[w++] = buf[i];
  for (size_t i = 0; i < digits; ++i) {
    if (i > 0 && ((digits - i) % 3 == 0)) tmp[w++] = ',';
    tmp[w++] = buf[start + i];
  }
  if (dot) {
    strcpy(tmp + w, dot);
  } else {
    tmp[w] = '\0';
  }
  strncpy(buf, tmp, capacity - 1);
  buf[capacity - 1] = '\0';
}

}  // namespace

const char* quoteSign(float value) {
  if (value > 0.000001f) return "+";
  if (value < -0.000001f) return "-";
  return "";
}

void formatQuotePrice(char* out, size_t capacity, float price, int8_t decimals, bool thousands) {
  if (!out || capacity == 0) return;
  int8_t dec = decimals < 0 ? autoDecimals(price) : decimals;
  snprintf(out, capacity, "%.*f", dec, static_cast<double>(price));
  if (thousands) {
    insertThousandsCommas(out, capacity);
  }
}

void formatQuotePercent(char* out, size_t capacity, float percent) {
  if (!out || capacity == 0) return;
  snprintf(out, capacity, "%s%.2f%%", percent > 0.005f ? "+" : "", static_cast<double>(percent));
}

void formatQuoteChange(char* out, size_t capacity, float change, float price, int8_t decimals) {
  if (!out || capacity == 0) return;
  int8_t dec = decimals < 0 ? autoDecimals(price) : decimals;
  snprintf(out, capacity, "%s%.*f", change > 0.000001f ? "+" : "", dec, static_cast<double>(change));
}
