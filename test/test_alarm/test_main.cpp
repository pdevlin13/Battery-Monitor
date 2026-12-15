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
  return UNITY_END();
}
