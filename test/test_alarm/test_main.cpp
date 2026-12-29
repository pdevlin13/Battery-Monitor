// Host tests for the low-voltage alarm: pio test -e native
#include <unity.h>
#include <math.h>
#include "alarm.h"

void setUp() {}
void tearDown() {}

static const AlarmConfig kCfg = {12.4f, 12.0f, 0.1f, 5000};

// Feed readings every 35 ms from `from` to `to` ms; v(t) gives volts.
// Returns the first time the level reached `watch`, or 0 if it never did.
template <typename F>
static uint32_t feed(Alarm& a, uint32_t from, uint32_t to, F v,
                     AlarmLevel watch = AlarmLevel::Crit) {
  uint32_t hit = 0;
  for (uint32_t ms = from; ms < to; ms += 35) {
    a.add(v(ms), ms);
    if (!hit && a.level() >= watch) hit = ms;
  }
  return hit;
}

// ---------------- Filter ----------------
static void test_filter_is_10s_average() {
  VoltFilter f(10);
  TEST_ASSERT_FALSE(f.valid());
  uint32_t ms = 0;
  for (; ms < 20000; ms += 35) f.add(13.0f, ms);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 13.0f, f.value());
  for (; ms < 25000; ms += 35) f.add(12.0f, ms);   // 5 s of a 1 V step
  TEST_ASSERT_FLOAT_WITHIN(0.06f, 12.52f, f.value());   // ~half way
  for (; ms < 37000; ms += 35) f.add(12.0f, ms);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 12.0f, f.value());    // old readings gone
}

static void test_filter_forgets_after_long_silence() {
  VoltFilter f(10);
  for (uint32_t ms = 0; ms < 5000; ms += 35) f.add(13.0f, ms);
  f.add(12.0f, 60000);   // a minute later
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 12.0f, f.value());
}

static void test_filter_weights_each_reading_equally() {
  // Documents the weighting: per reading, not per second. The INA226
  // delivers at a steady ~28/s, so in practice this is a time average.
  VoltFilter f(10);
  uint32_t ms = 0;
  for (; ms < 5000; ms += 10) f.add(13.0f, ms);    // 100 readings/s
  for (; ms < 10000; ms += 100) f.add(12.0f, ms);  // 10 readings/s
  // Reading-weighted: (500*13 + 50*12) / 550 = 12.909
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.909f, f.value());
}

// ---------------- Hold time ----------------
static void test_warn_after_5s_below() {
  // Drop straight to 12.3 V: the filter takes a few seconds to cross
  // 12.4 V, then the warning must wait 5 s more, and no longer.
  Alarm a(kCfg);
  feed(a, 0, 20000, [](uint32_t) { return 13.2f; });
  uint32_t crossed = 0;
  for (uint32_t ms = 20000; ms < 40000; ms += 35) {
    a.add(12.3f, ms);
    if (!crossed && a.filteredV() < 12.4f) crossed = ms;
    if (a.level() == AlarmLevel::Warn) {
      TEST_ASSERT_TRUE(crossed > 0);
      TEST_ASSERT_UINT32_WITHIN(40, crossed + 5000, ms);   // 5 s, +/- one reading
      return;
    }
  }
  TEST_FAIL_MESSAGE("warning never raised");
}

static void test_filtered_dip_shorter_than_hold_ignored() {
  // 12.42 V, then 3 s at 12.3 V, then 12.5 V: the filtered value is under
  // 12.4 V for about 3 s, less than the 5 s hold.
  Alarm a(kCfg);
  feed(a, 0, 20000, [](uint32_t) { return 12.42f; });
  bool dipped = false;
  uint32_t hit = 0;
  for (uint32_t ms = 20000; ms < 60000; ms += 35) {
    a.add(ms < 23000 ? 12.3f : 12.5f, ms);
    if (a.filteredV() < 12.4f) dipped = true;
    if (a.level() != AlarmLevel::None) hit = ms;
  }
  TEST_ASSERT_TRUE(dipped);
  TEST_ASSERT_EQUAL_UINT32(0, hit);
}

// ---------------- Hysteresis ----------------
static void test_warn_clears_only_above_threshold_plus_hysteresis() {
  Alarm a(kCfg);
  feed(a, 0, 30000, [](uint32_t) { return 12.3f; });
  TEST_ASSERT_EQUAL(AlarmLevel::Warn, a.level());
  feed(a, 30000, 60000, [](uint32_t) { return 12.48f; });   // above 12.4, below 12.5
  TEST_ASSERT_EQUAL(AlarmLevel::Warn, a.level());
  feed(a, 60000, 80000, [](uint32_t) { return 12.55f; });
  TEST_ASSERT_EQUAL(AlarmLevel::None, a.level());
}

static void test_critical_then_partial_recovery() {
  Alarm a(kCfg);
  feed(a, 0, 30000, [](uint32_t) { return 11.9f; });
  TEST_ASSERT_EQUAL(AlarmLevel::Crit, a.level());
  feed(a, 30000, 60000, [](uint32_t) { return 12.05f; });   // < 12.1: still critical
  TEST_ASSERT_EQUAL(AlarmLevel::Crit, a.level());
  feed(a, 60000, 90000, [](uint32_t) { return 12.2f; });    // critical clears, warning stays
  TEST_ASSERT_EQUAL(AlarmLevel::Warn, a.level());
}

static void test_no_flapping_at_threshold() {
  // Noise of +/-30 mV around 12.4 V for 10 minutes: once raised, it stays.
  Alarm a(kCfg);
  int changes = 0;
  AlarmLevel last = AlarmLevel::None;
  for (uint32_t ms = 0; ms < 600000; ms += 35) {
    a.add(12.4f + 0.03f * sinf(ms * 0.0013f), ms);
    if (a.level() != last) { changes++; last = a.level(); }
  }
  TEST_ASSERT_TRUE(changes <= 1);
}

// ---------------- Brief acceptance: no trigger from TX pulses ----------------
static void test_no_trigger_from_6A_tx_pulses() {
  // Bench PSU at 12.6 V, 50 mOhm of leads: 6 A pulses sag to 12.3 V,
  // below the 12.4 V warning, for 2 s in every 5 s over 10 minutes.
  Alarm a(kCfg);
  uint32_t hit = feed(a, 0, 600000, [](uint32_t ms) {
    bool tx = ms % 5000 < 2000;
    return 12.6f - (tx ? 6.0f * 0.05f : 0.4f * 0.05f);
  }, AlarmLevel::Warn);
  TEST_ASSERT_EQUAL_UINT32(0, hit);
}

static void test_real_low_battery_still_triggers_during_tx() {
  // Same pulses, but resting voltage has fallen to 12.35 V.
  Alarm a(kCfg);
  uint32_t hit = feed(a, 0, 120000, [](uint32_t ms) {
    bool tx = ms % 5000 < 2000;
    return 12.35f - (tx ? 6.0f * 0.05f : 0.4f * 0.05f);
  }, AlarmLevel::Warn);
  TEST_ASSERT_TRUE(hit > 0);
  TEST_ASSERT_EQUAL(AlarmLevel::Warn, a.level());   // not critical
}

static void test_thresholds_adjustable() {
  Alarm a({13.0f, 12.8f, 0.1f, 5000});   // e.g. an SLA preset
  feed(a, 0, 30000, [](uint32_t) { return 12.9f; });
  TEST_ASSERT_EQUAL(AlarmLevel::Warn, a.level());
}

// ---------------- No battery ----------------
static void test_no_battery_is_not_an_alarm() {
  Alarm a(kCfg, 10, 5.0f);
  feed(a, 0, 60000, [](uint32_t) { return 0.0f; });
  TEST_ASSERT_TRUE(a.noBattery());
  TEST_ASSERT_EQUAL(AlarmLevel::None, a.level());
}

static void test_unplugging_clears_an_alarm_at_once() {
  Alarm a(kCfg, 10, 5.0f);
  feed(a, 0, 30000, [](uint32_t) { return 11.5f; });
  TEST_ASSERT_EQUAL(AlarmLevel::Crit, a.level());
  a.add(0.0f, 30035);
  TEST_ASSERT_TRUE(a.noBattery());
  TEST_ASSERT_EQUAL(AlarmLevel::None, a.level());
}

static void test_reconnecting_raises_no_false_alarm() {
  // Without a fresh start, 0 V readings in the 10 s average would pull it
  // below 12.4 V for ~9 s after connecting, past the 5 s hold.
  Alarm a(kCfg, 10, 5.0f);
  feed(a, 0, 20000, [](uint32_t) { return 0.0f; });
  uint32_t hit = feed(a, 20000, 60000, [](uint32_t) { return 13.2f; }, AlarmLevel::Warn);
  TEST_ASSERT_EQUAL_UINT32(0, hit);
  TEST_ASSERT_FALSE(a.noBattery());
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 13.2f, a.filteredV());
}

static void test_flat_battery_still_alarms() {
  // A deeply discharged pack is still far above 5 V.
  Alarm a(kCfg, 10, 5.0f);
  feed(a, 0, 30000, [](uint32_t) { return 10.5f; });
  TEST_ASSERT_FALSE(a.noBattery());
  TEST_ASSERT_EQUAL(AlarmLevel::Crit, a.level());
}

// ---------------- High-current alarm ----------------
static const CurrentAlarmConfig kHi = {10.0f, 2, 8.0f, 30000, 10000, 5000};

// Readings every 35 ms; amps(t). Returns the first time the state was `watch`, or 0.
template <typename F>
static uint32_t feedA(CurrentAlarm& h, uint32_t from, uint32_t to, F amps,
                      HighCurrent watch = HighCurrent::Peak) {
  uint32_t hit = 0;
  for (uint32_t ms = from; ms < to; ms += 35) {
    h.add(amps(ms), ms);
    if (!hit && h.state(ms) == watch) hit = ms;
  }
  return hit;
}

static void test_hi_single_reading_over_10A_ignored() {
  CurrentAlarm h(kHi);
  h.add(1.2f, 0);
  h.add(13.6f, 35);   // plug-in inrush: one reading
  h.add(1.2f, 70);
  TEST_ASSERT_EQUAL(HighCurrent::None, h.state(70));
}

static void test_hi_two_readings_over_10A_raise_peak() {
  CurrentAlarm h(kHi);
  h.add(10.4f, 0);
  TEST_ASSERT_EQUAL(HighCurrent::None, h.state(0));
  h.add(10.6f, 35);
  TEST_ASSERT_EQUAL(HighCurrent::Peak, h.state(35));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 10.6f, h.maxA());
  TEST_ASSERT_EQUAL(HighCurrent::None, CurrentAlarm(kHi).state(0));
}

static void test_hi_exactly_10A_is_within_the_rating() {
  CurrentAlarm h(kHi);
  TEST_ASSERT_EQUAL(0, feedA(h, 0, 2000, [](uint32_t) { return 10.0f; }));
}

static void test_hi_peak_holds_10s_then_clears() {
  CurrentAlarm h(kHi);
  h.add(11.0f, 0);
  h.add(11.0f, 35);
  feedA(h, 70, 10000, [](uint32_t) { return 1.2f; });
  TEST_ASSERT_EQUAL(HighCurrent::Peak, h.state(10000));
  TEST_ASSERT_EQUAL(HighCurrent::Peak, h.state(10034));
  TEST_ASSERT_EQUAL(HighCurrent::None, h.state(10035));
  // Clears even with no readings at all (sensor gone).
  CurrentAlarm g(kHi);
  g.add(11.0f, 0);
  g.add(11.0f, 35);
  TEST_ASSERT_EQUAL(HighCurrent::None, g.state(20000));
}

static void test_hi_continuous_after_30s_over_8A() {
  CurrentAlarm h(kHi);
  uint32_t hit = feedA(h, 0, 40000, [](uint32_t) { return 8.3f; }, HighCurrent::Continuous);
  TEST_ASSERT_UINT32_WITHIN(70, 30000, hit);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 8.3f, h.maxA());
}

static void test_hi_8A_or_under_never_raises() {
  CurrentAlarm h(kHi);
  TEST_ASSERT_EQUAL(0, feedA(h, 0, 120000, [](uint32_t) { return 8.0f; }, HighCurrent::Continuous));
  TEST_ASSERT_EQUAL(0, feedA(h, 120000, 240000, [](uint32_t) { return 7.9f; }, HighCurrent::Continuous));
}

static void test_hi_jitter_around_8A_does_not_restart_the_time() {
  // A steady 8 A load reading 7.98 to 8.04 A: every few readings dip to 8 A or under.
  CurrentAlarm h(kHi);
  uint32_t hit = feedA(h, 0, 40000, [](uint32_t t) { return (t / 35) % 4 == 0 ? 7.98f : 8.04f; },
                       HighCurrent::Continuous);
  TEST_ASSERT_UINT32_WITHIN(70, 30000, hit);
}

static void test_hi_dip_over_1s_restarts_the_time() {
  CurrentAlarm h(kHi);
  // 20 s over 8 A, 2 s on receive between overs, then 20 s over again: neither run reaches 30 s.
  auto amps = [](uint32_t t) { return t < 20000 || t >= 22000 ? 8.5f : 1.2f; };
  TEST_ASSERT_EQUAL(0, feedA(h, 0, 42000, amps, HighCurrent::Continuous));
}

static void test_hi_short_pause_in_readings_keeps_the_time() {
  // Found on the monitor: the main loop pauses about a second at each 60 s
  // save. A 1.5 s gap in the middle of a steady 8.4 A over mustn't restart the 30 s.
  CurrentAlarm h(kHi);
  uint32_t hit = 0;
  for (uint32_t ms = 0; ms < 40000; ms += 35) {
    if (ms > 12000 && ms < 13500) continue;   // no readings
    h.add(8.4f, ms);
    if (!hit && h.state(ms) == HighCurrent::Continuous) hit = ms;
  }
  TEST_ASSERT_UINT32_WITHIN(70, 30000, hit);
}

static void test_hi_long_gap_in_readings_restarts_the_time() {
  CurrentAlarm h(kHi);
  uint32_t hit = 0;
  for (uint32_t ms = 0; ms < 60000; ms += 35) {
    if (ms > 20000 && ms < 27000) continue;   // sensor lost for 7 s
    h.add(8.4f, ms);
    if (!hit && h.state(ms) == HighCurrent::Continuous) hit = ms;
  }
  TEST_ASSERT_UINT32_WITHIN(70, 57000, hit);
}

static void test_hi_bursty_ssb_does_not_raise() {
  // SSB: peaks to 9 A with short gaps, never two readings over 10 A, average well under 8 A.
  CurrentAlarm h(kHi);
  auto amps = [](uint32_t t) { return (t / 35) % 3 == 0 ? 9.0f : 2.0f; };
  TEST_ASSERT_EQUAL(0, feedA(h, 0, 120000, amps));
  TEST_ASSERT_EQUAL(HighCurrent::None, h.state(120000));
}

static void test_hi_continuous_not_downgraded_by_a_peak() {
  CurrentAlarm h(kHi);
  feedA(h, 0, 31000, [](uint32_t) { return 8.5f; });
  TEST_ASSERT_EQUAL(HighCurrent::Continuous, h.state(31000));
  h.add(10.5f, 31035);
  h.add(10.5f, 31070);
  TEST_ASSERT_EQUAL(HighCurrent::Continuous, h.state(31070));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 10.5f, h.maxA());
}

static void test_hi_charging_current_counts() {
  CurrentAlarm h(kHi);
  h.add(-10.5f, 0);
  h.add(-10.5f, 35);
  TEST_ASSERT_EQUAL(HighCurrent::Peak, h.state(35));
}

static void test_hi_new_banner_starts_with_a_fresh_max() {
  CurrentAlarm h(kHi);
  h.add(12.0f, 0);
  h.add(12.0f, 35);
  feedA(h, 70, 20000, [](uint32_t) { return 1.0f; });
  TEST_ASSERT_EQUAL(HighCurrent::None, h.state(20000));
  h.add(10.3f, 20035);
  h.add(10.3f, 20070);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 10.3f, h.maxA());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_filter_is_10s_average);
  RUN_TEST(test_filter_forgets_after_long_silence);
  RUN_TEST(test_filter_weights_each_reading_equally);
  RUN_TEST(test_warn_after_5s_below);
  RUN_TEST(test_filtered_dip_shorter_than_hold_ignored);
  RUN_TEST(test_warn_clears_only_above_threshold_plus_hysteresis);
  RUN_TEST(test_critical_then_partial_recovery);
  RUN_TEST(test_no_flapping_at_threshold);
  RUN_TEST(test_no_trigger_from_6A_tx_pulses);
  RUN_TEST(test_real_low_battery_still_triggers_during_tx);
  RUN_TEST(test_thresholds_adjustable);
  RUN_TEST(test_no_battery_is_not_an_alarm);
  RUN_TEST(test_unplugging_clears_an_alarm_at_once);
  RUN_TEST(test_reconnecting_raises_no_false_alarm);
  RUN_TEST(test_flat_battery_still_alarms);
  RUN_TEST(test_hi_single_reading_over_10A_ignored);
  RUN_TEST(test_hi_two_readings_over_10A_raise_peak);
  RUN_TEST(test_hi_exactly_10A_is_within_the_rating);
  RUN_TEST(test_hi_peak_holds_10s_then_clears);
  RUN_TEST(test_hi_continuous_after_30s_over_8A);
  RUN_TEST(test_hi_8A_or_under_never_raises);
  RUN_TEST(test_hi_jitter_around_8A_does_not_restart_the_time);
  RUN_TEST(test_hi_dip_over_1s_restarts_the_time);
  RUN_TEST(test_hi_short_pause_in_readings_keeps_the_time);
  RUN_TEST(test_hi_long_gap_in_readings_restarts_the_time);
  RUN_TEST(test_hi_bursty_ssb_does_not_raise);
  RUN_TEST(test_hi_continuous_not_downgraded_by_a_peak);
  RUN_TEST(test_hi_charging_current_counts);
  RUN_TEST(test_hi_new_banner_starts_with_a_fresh_max);
  return UNITY_END();
}
