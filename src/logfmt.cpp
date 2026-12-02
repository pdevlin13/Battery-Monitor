#include "logfmt.h"

#include <stdio.h>
#include <string.h>

void LogAverager::add(float v, float a) {
  sumV_ += v;
  sumA_ += a;
  sumW_ += (double)v * a;
  n_++;
}

bool LogAverager::take(float* v, float* a, float* w) {
  bool have = n_ > 0;
  *v = have ? (float)(sumV_ / n_) : 0.0f;
  *a = have ? (float)(sumA_ / n_) : 0.0f;
  *w = have ? (float)(sumW_ / n_) : 0.0f;
  sumV_ = sumA_ = sumW_ = 0;
  n_ = 0;
  return have;
}

size_t formatLogRow(char* buf, size_t len, uint32_t tS, bool have, float v, float a, float w,
                    double mAh, int alarm) {
  if (have && a > -0.0005f && a < 0.0005f) a = 0.0f;   // no "-0.000"
  if (have && w > -0.005f && w < 0.005f) w = 0.0f;     // shown to 0.01 W
  int n = have ? snprintf(buf, len, "%lu,%.3f,%.3f,%.2f,%.1f,%d\n", (unsigned long)tS, v, a, w,
                          mAh, alarm)
               : snprintf(buf, len, "%lu,,,,%.1f,%d\n", (unsigned long)tS, mAh, alarm);
  return n > 0 && (size_t)n < len ? (size_t)n : 0;
}

void logFileName(uint32_t id, char* buf, size_t len) {
  snprintf(buf, len, "s%04lu.csv", (unsigned long)id);
}

bool parseLogFileName(const char* name, uint32_t* id) {
  if (name[0] == '/') name++;
  if (name[0] != 's') return false;
  const char* p = name + 1;
  uint32_t v = 0;
  int digits = 0;
  while (*p >= '0' && *p <= '9') {
    if (++digits > 9) return false;
    v = v * 10 + (uint32_t)(*p++ - '0');
  }
  if (digits == 0 || strcmp(p, ".csv") != 0) return false;
  *id = v;
  return true;
}
