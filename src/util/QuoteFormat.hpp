#pragma once

#include <stddef.h>
#include <stdint.h>

void formatQuotePrice(char* out, size_t capacity, float price, int8_t decimals, bool thousands);
void formatQuotePercent(char* out, size_t capacity, float percent);
void formatQuoteChange(char* out, size_t capacity, float change, float price, int8_t decimals);
const char* quoteSign(float value);
