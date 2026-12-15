// Host tests for session statistics: pio test -e native
#include <unity.h>
#include <math.h>
#include <string.h>
#include "stats.h"

void setUp() {}
void tearDown() {}

// Deterministic jitter so runs are repeatable.
static uint32_t rng = 1;
static uint32_t jitterUs(uint32_t span) {
  rng = rng * 1664525u + 1013904223u;
  return (rng >> 8) % span;
}

// Feed readings every ~35 ms (+/-3 ms) for `seconds`, current from f(t).
template <typename F>
static uint32_t run(Stats& s, uint32_t tUs, double seconds, float volts, F amps) {
  double t = 0;
  while (t < seconds) {
    uint32_t dt = 32000 + jitterUs(6000);
    tUs += dt;
    t += dt * 1e-6;
    s.add(volts, amps(t), tUs);
  }
  return tUs;
}

// ---------------- Charge and energy ----------------
static void test_one_hour_at_2A_is_2000mAh() {
  Stats s;
  run(s, 0, 3600.0, 13.2f, [](double) { return 2.0f; });
  // Acceptance test is +/-2 %; the maths alone should be far tighter.
  TEST_ASSERT_FLOAT_WITHIN(2.0f, 2000.0f, (float)s.totals().mAh);
  TEST_ASSERT_FLOAT_WITHIN(0.03f, 26.4f, (float)s.totals().Wh);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.0f, s.avgA());
}

static void test_uses_measured_dt_not_assumed() {
  // Same 1 A for 10 s, once at 35 ms steps and once at uneven 10-90 ms steps.
  Stats a, b;
  uint32_t t = 0;
  for (int i = 1; i <= 286; i++) a.add(13.0f, 1.0f, t += 35000);
  t = 0;
  b.add(13.0f, 1.0f, 0);
  while (t < 10000000) b.add(13.0f, 1.0f, t += 10000 + jitterUs(80000));
  double expectA = (286 - 1) * 0.035 / 3.6;   // first reading has no dt
  double expectB = t * 1e-6 / 3.6;
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, (float)expectA, (float)a.totals().mAh);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, (float)expectB, (float)b.totals().mAh);
}

static void test_negative_current_not_counted() {
  Stats s;
  run(s, 0, 60.0, 13.0f, [](double) { return -0.004f; });   // offset noise
  run(s, 0, 60.0, 13.0f, [](double) { return -1.5f; });     // charging
  TEST_ASSERT_EQUAL_FLOAT(0.0f, (float)s.totals().mAh);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, (float)s.totals().Wh);
}

static void test_survives_micros_wrap() {
  Stats s;
  uint32_t t = 0xFFFFFFFFu - 5 * 35000;    // wraps after 5 readings
  for (int i = 0; i < 101; i++) s.add(13.0f, 3.6f, t += 35000);
  // 100 intervals x 35 ms x 3.6 A = 3.5 mAh
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 3.5f, (float)s.totals().mAh);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 3.5f, (float)s.totals().elapsedS);
}

static void test_sensor_gap_timed_but_not_integrated() {
  Stats s;
  uint32_t t = 0;
  s.add(13.0f, 1.0f, t);
  s.add(13.0f, 1.0f, t += 1000000);   // 1 s: counted
  s.add(13.0f, 1.0f, t += 5000000);   // 5 s gap: timed only
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f / 3.6f, (float)s.totals().mAh);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 6.0f, (float)s.totals().elapsedS);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 5.0f, (float)s.totals().gapS);
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1.0f, s.avgA());   // gap left out of the average
}

// ---------------- Peaks and extremes ----------------
static void test_peak_min_max() {
  Stats s;
  uint32_t t = 0;
  s.add(13.3f, 0.4f, t += 35000);
  s.add(12.6f, 7.8f, t += 35000);   // TX peak, voltage sags
  s.add(13.4f, 0.5f, t += 35000);
  const SessionTotals& x = s.totals();
  TEST_ASSERT_EQUAL_FLOAT(7.8f, x.peakA);
  TEST_ASSERT_EQUAL_FLOAT(12.6f, x.minV);
  TEST_ASSERT_EQUAL_FLOAT(13.4f, x.maxV);
  TEST_ASSERT_EQUAL_UINT32(3, x.readings);
}

static void test_reset_clears_everything() {
  Stats s;
  run(s, 0, 30.0, 13.0f, [](double) { return 3.0f; });
  s.reset();
  const SessionTotals& x = s.totals();
  TEST_ASSERT_EQUAL_FLOAT(0.0f, (float)x.mAh);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, (float)x.elapsedS);
  TEST_ASSERT_EQUAL_UINT32(0, x.readings);
  s.add(12.0f, 0.1f, 123);   // first reading after reset sets extremes
  TEST_ASSERT_EQUAL_FLOAT(0.1f, s.totals().peakA);
  TEST_ASSERT_EQUAL_FLOAT(12.0f, s.totals().minV);
}

static void test_restore_continues_without_jump() {
  Stats s;
  run(s, 0, 600.0, 13.0f, [](double) { return 1.0f; });
  SessionTotals saved = s.totals();

  Stats r;   // power cycle: micros() restarts from a different value
  r.restore(saved);
  r.add(13.0f, 1.0f, 5000000);
  TEST_ASSERT_EQUAL_FLOAT((float)saved.mAh, (float)r.totals().mAh);  // no dt across restart
  run(r, 5000000, 60.0, 13.0f, [](double) { return 1.0f; });
  TEST_ASSERT_FLOAT_WITHIN(0.05f, (float)saved.mAh + 60.0f / 3.6f, (float)r.totals().mAh);
}

static void test_merge_adds_saved_session() {
  // 10 min at 1 A saved; after power-up, 5 s at 2 A while the prompt was up.
  Stats old;
  run(old, 0, 600.0, 13.0f, [](double) { return 1.0f; });
  old.add(12.5f, 7.0f, 600100000);   // a TX peak in the saved session
  SessionTotals saved = old.totals();

  Stats s;
  uint32_t t = run(s, 0, 5.0, 13.2f, [](double) { return 2.0f; });
  SessionTotals fresh = s.totals();
  s.merge(saved);
  const SessionTotals& x = s.totals();
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, (float)(saved.mAh + fresh.mAh), (float)x.mAh);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, (float)(saved.elapsedS + fresh.elapsedS), (float)x.elapsedS);
  TEST_ASSERT_EQUAL_UINT32(saved.readings + fresh.readings, x.readings);
  TEST_ASSERT_EQUAL_FLOAT(7.0f, x.peakA);    // peak from the saved part
  TEST_ASSERT_EQUAL_FLOAT(12.5f, x.minV);
  TEST_ASSERT_EQUAL_FLOAT(13.2f, x.maxV);    // max from the new part

  // Counting carries on from the last new reading, with no jump.
  double before = x.mAh;
  s.add(13.2f, 2.0f, t + 35000);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, (float)(before + 2.0 * 0.035 / 3.6), (float)s.totals().mAh);
}

static void test_merge_into_empty_and_of_empty() {
  Stats old;
  run(old, 0, 60.0, 13.0f, [](double) { return 1.0f; });
  Stats s;   // no readings yet since power-up
  s.merge(old.totals());
  TEST_ASSERT_EQUAL_FLOAT((float)old.totals().mAh, (float)s.totals().mAh);
  TEST_ASSERT_EQUAL_FLOAT(old.totals().peakA, s.totals().peakA);
  TEST_ASSERT_EQUAL_FLOAT(old.totals().minV, s.totals().minV);

  SessionTotals none = {};
  Stats u;
  u.add(13.0f, 0.5f, 0);
  u.merge(none);   // an empty saved session changes nothing
  TEST_ASSERT_EQUAL_FLOAT(13.0f, u.totals().minV);
  TEST_ASSERT_EQUAL_UINT32(1, u.totals().readings);
}

static void test_valid_totals() {
  Stats s;
  run(s, 0, 60.0, 13.0f, [](double) { return 1.0f; });
  SessionTotals ok = s.totals();
  TEST_ASSERT_TRUE(validTotals(ok));
  TEST_ASSERT_TRUE(validTotals(SessionTotals{}));

  SessionTotals bad = ok;  bad.mAh = -1;          TEST_ASSERT_FALSE(validTotals(bad));
  bad = ok;  bad.Wh = NAN;                        TEST_ASSERT_FALSE(validTotals(bad));
  bad = ok;  bad.minV = 14.0f;                    TEST_ASSERT_FALSE(validTotals(bad));  // min > max
  bad = ok;  bad.gapS = bad.elapsedS + 10;        TEST_ASSERT_FALSE(validTotals(bad));
  bad = ok;  bad.peakA = INFINITY;                TEST_ASSERT_FALSE(validTotals(bad));
  bad = {};  bad.mAh = 5;                         TEST_ASSERT_FALSE(validTotals(bad));  // charge, no readings
}

// ---------------- Moving average ----------------
static void test_ema_time_constant_about_10_min() {
  Stats s;
  uint32_t t = run(s, 0, 1.0, 13.0f, [](double) { return 0.0f; });
  run(s, t, 600.0, 13.0f, [](double) { return 1.0f; });
  // One time constant after a step: 1 - 1/e = 63 %
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.632f, s.emaA());
}

static void test_pile_up_moves_time_remaining_little() {
  // Issue #26: 15 min at 0.5 A, then a 3-minute pile-up averaging 2 A.
  // A 3-minute average would reach about 1.45 A and nearly halve time left;
  // the 10-minute one stays under 0.9 A.
  Stats s;
  uint32_t t = run(s, 0, 900.0, 13.0f, [](double) { return 0.5f; });
  run(s, t, 180.0, 13.0f, [](double) { return 2.0f; });
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.889f, s.emaA());
}

static void test_time_remaining_stable_under_bursty_ssb() {
  // 0.4 A receive, 6 A transmit in 2 s overs with 3 s pauses, after 10 min.
  Stats s;
  auto ssb = [](double t) { return fmod(t, 5.0) < 2.0 ? 6.0f : 0.4f; };
  uint32_t t = run(s, 0, 600.0, 13.0f, ssb);
  // Then sample time remaining every 10 s for 5 min.
  float lo = 1e9f, hi = 0;
  for (int i = 0; i < 30; i++) {
    t = run(s, t, 10.0, 13.0f, ssb);
    float h = hoursRemaining(20000.0f, 100.0f, s.totals().mAh, s.emaA());
    if (h < lo) lo = h;
    if (h > hi) hi = h;
  }
  float mid = 0.5f * (lo + hi);
  TEST_ASSERT_TRUE_MESSAGE((hi - lo) / 2 < 0.10f * mid, "time remaining varies > +/-10 %");
}

// ---------------- SoC and time remaining ----------------
static void test_soc() {
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 100.0f, socPct(2500, 100, 0));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 60.0f, socPct(2500, 100, 1000));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 40.0f, socPct(2500, 80, 1000));   // started part-charged
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.0f, socPct(2500, 50, 2000));    // clamped
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.0f, socPct(0, 100, 0));         // no capacity set
}

static void test_hours_remaining() {
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.25f, hoursRemaining(2500, 100, 0, 2.0f));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.75f, hoursRemaining(2500, 100, 1000, 2.0f));
  TEST_ASSERT_TRUE(hoursRemaining(2500, 100, 0, 0.049f) < 0);   // below 50 mA
  TEST_ASSERT_TRUE(hoursRemaining(100000, 100, 0, 1.0f) < 0);   // 100 h > 99 h
  TEST_ASSERT_EQUAL_FLOAT(0.0f, hoursRemaining(2500, 100, 3000, 1.0f));  // used up
}

static void test_formatting() {
  char b[16];
  formatHms(0, b, sizeof b);          TEST_ASSERT_EQUAL_STRING("00:00:00", b);
  formatHms(3 * 3600 + 25 * 60 + 7, b, sizeof b); TEST_ASSERT_EQUAL_STRING("03:25:07", b);
  formatHms(100 * 3600, b, sizeof b); TEST_ASSERT_EQUAL_STRING("100:00:00", b);
  formatRemaining(-1, b, sizeof b);   TEST_ASSERT_EQUAL_STRING("--:--", b);
  formatRemaining(1.25f, b, sizeof b); TEST_ASSERT_EQUAL_STRING("01:15", b);
  formatRemaining(98.999f, b, sizeof b); TEST_ASSERT_EQUAL_STRING("99:00", b);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_one_hour_at_2A_is_2000mAh);
  RUN_TEST(test_uses_measured_dt_not_assumed);
  RUN_TEST(test_negative_current_not_counted);
  RUN_TEST(test_survives_micros_wrap);
  RUN_TEST(test_sensor_gap_timed_but_not_integrated);
  RUN_TEST(test_peak_min_max);
  RUN_TEST(test_reset_clears_everything);
  RUN_TEST(test_restore_continues_without_jump);
  RUN_TEST(test_merge_adds_saved_session);
  RUN_TEST(test_merge_into_empty_and_of_empty);
  RUN_TEST(test_valid_totals);
  RUN_TEST(test_ema_time_constant_about_10_min);
  RUN_TEST(test_pile_up_moves_time_remaining_little);
  RUN_TEST(test_time_remaining_stable_under_bursty_ssb);
  RUN_TEST(test_soc);
  RUN_TEST(test_hours_remaining);
  RUN_TEST(test_formatting);
  return UNITY_END();
}
