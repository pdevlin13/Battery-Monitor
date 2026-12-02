#pragma once
// Session log format: CSV rows, the 10 s averages that go in them, and the
// per-session file names. No Arduino code, so it is tested on the host.
//
// One file per session, "/s0001.csv" etc., starting with LOG_HEADER:
//   t_s   seconds since the session started (carries on after Resume)
//   V A W averages over the 10 s before t_s; empty when there were no readings
//   mAh   used so far
//   alarm 0 none, 1 warning, 2 critical

#include <stddef.h>
#include <stdint.h>

constexpr const char* LOG_HEADER = "t_s,V,A,W,mAh,alarm";

// Averages V, A and W (mean of V x A, not mean V x mean A) between rows.
class LogAverager {
 public:
  void add(float v, float a);
  // Averages since the last take(); false (and zeros) when there were none.
  bool take(float* v, float* a, float* w);

 private:
  double sumV_ = 0, sumA_ = 0, sumW_ = 0;
  uint32_t n_ = 0;
};

// One row including its '\n'. have = false leaves V, A and W empty.
// Returns the length written, or 0 if it didn't fit.
size_t formatLogRow(char* buf, size_t len, uint32_t tS, bool have, float v, float a, float w,
                    double mAh, int alarm);

// "s0001.csv" (no leading slash). Ids above 9999 get more digits.
void logFileName(uint32_t id, char* buf, size_t len);
// Accepts "s0001.csv" or "/s0001.csv"; false for anything else.
bool parseLogFileName(const char* name, uint32_t* id);
