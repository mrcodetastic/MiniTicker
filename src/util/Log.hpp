#pragma once

#include <Arduino.h>

#if defined(DEBUG_MODE) && DEBUG_MODE
#define LOGF(fmt, ...) Serial.printf_P(PSTR(fmt), ##__VA_ARGS__)
#define LOGLN(msg) Serial.println(F(msg))
#else
#define LOGF(fmt, ...) ((void)0)
#define LOGLN(msg) ((void)0)
#endif
