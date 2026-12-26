#pragma once

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

inline void copyStr(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
#if defined(__BSD_VISIBLE) || defined(ESP8266) || defined(ESP32)
  strlcpy(dst, src, cap);
#else
  strncpy(dst, src, cap - 1);
  dst[cap - 1] = '\0';
#endif
}

inline void appendStr(char* dst, size_t cap, size_t& len, const char* src) {
  if (!dst || cap == 0 || !src || len >= cap - 1) return;
  while (*src && len < cap - 1) {
    dst[len++] = *src++;
  }
  dst[len] = '\0';
}

inline void appendUrlEncoded(char* dst, size_t cap, size_t& len, const char* src) {
  if (!dst || cap == 0 || !src || len >= cap - 1) return;
  static const char kHex[] = "0123456789ABCDEF";
  for (const char* p = src; *p && len < cap - 1; ++p) {
    unsigned char c = static_cast<unsigned char>(*p);
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == ',') {
      dst[len++] = static_cast<char>(c);
    } else if (len + 3 < cap) {
      dst[len++] = '%';
      dst[len++] = kHex[(c >> 4) & 0x0F];
      dst[len++] = kHex[c & 0x0F];
    } else {
      break;
    }
  }
  dst[len] = '\0';
}
