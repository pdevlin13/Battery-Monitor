// Host tests for settings, presets and menu editing: pio test -e native
#include <unity.h>
#include <math.h>
#include <string.h>
#include "settings.h"

void setUp() {}
void tearDown() {}

static void test_defaults_match_brief() {
  Settings s = defaultSettings();
  TEST_ASSERT_EQUAL_UINT32(2500, s.capacityMah);
  TEST_ASSERT_EQUAL_UINT8(100, s.startPct);
  TEST_ASSERT_EQUAL(Chemistry::LiFePO4_4S, s.chemistry);
  TEST_ASSERT_EQUAL_FLOAT(12.4f, s.warnV);
  TEST_ASSERT_EQUAL_FLOAT(12.0f, s.critV);
  TEST_ASSERT_EQUAL_FLOAT(0.005f, s.shuntOhm);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, s.currentGain);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, s.cellGain);
  TEST_ASSERT_TRUE(validate(s));
}

static void test_chemistry_step_applies_preset() {
  Settings s = defaultSettings();
  menu::step(s, menu::Chem, +1);
  TEST_ASSERT_EQUAL(Chemistry::LiIon_3S, s.chemistry);
  TEST_ASSERT_EQUAL_FLOAT(10.8f, s.warnV);
  TEST_ASSERT_EQUAL_FLOAT(10.2f, s.critV);
  menu::step(s, menu::Chem, +1);
  TEST_ASSERT_EQUAL(Chemistry::SLA_12V, s.chemistry);
  menu::step(s, menu::Chem, +1);   // wraps
  TEST_ASSERT_EQUAL(Chemistry::LiFePO4_4S, s.chemistry);
  TEST_ASSERT_EQUAL_FLOAT(12.4f, s.warnV);
  menu::step(s, menu::Chem, -1);   // and backwards
  TEST_ASSERT_EQUAL(Chemistry::SLA_12V, s.chemistry);
}

static void test_warning_stays_above_critical() {
  Settings s = defaultSettings();   // 12.4 / 12.0
  for (int i = 0; i < 20; i++) menu::step(s, menu::WarnV, -1);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 12.1f, s.warnV);
  for (int i = 0; i < 20; i++) menu::step(s, menu::CritV, +1);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 12.0f, s.critV);
  TEST_ASSERT_TRUE(s.critV < s.warnV);
}

static void test_voltage_steps_do_not_drift() {
  Settings s = defaultSettings();
  for (int i = 0; i < 7; i++) menu::step(s, menu::WarnV, +1);
  for (int i = 0; i < 7; i++) menu::step(s, menu::WarnV, -1);
  char b[16];
  menu::format(s, menu::WarnV, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("12.4 V", b);
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 12.4f, s.warnV);
}

static void test_capacity_steps_through_list() {
  Settings s = defaultSettings();
  menu::step(s, menu::Capacity, +1);
  TEST_ASSERT_EQUAL_UINT32(3000, s.capacityMah);
  menu::step(s, menu::Capacity, -1);
  menu::step(s, menu::Capacity, -1);
  TEST_ASSERT_EQUAL_UINT32(2000, s.capacityMah);
  for (int i = 0; i < 50; i++) menu::step(s, menu::Capacity, +1);
  TEST_ASSERT_EQUAL_UINT32(20000, s.capacityMah);   // clamps at the top
  s.capacityMah = 2600;                               // e.g. set by hand later
  menu::step(s, menu::Capacity, +1);
  TEST_ASSERT_EQUAL_UINT32(3000, s.capacityMah);
}

static void test_start_pct_5_percent_steps() {
  Settings s = defaultSettings();
  menu::step(s, menu::StartPct, +1);
  TEST_ASSERT_EQUAL_UINT8(100, s.startPct);
  for (int i = 0; i < 3; i++) menu::step(s, menu::StartPct, -1);
  TEST_ASSERT_EQUAL_UINT8(85, s.startPct);
  for (int i = 0; i < 40; i++) menu::step(s, menu::StartPct, -1);
  TEST_ASSERT_EQUAL_UINT8(5, s.startPct);
}

static void test_calibration_steps() {
  Settings s = defaultSettings();
  menu::step(s, menu::Shunt, +1);
  TEST_ASSERT_FLOAT_WITHIN(1e-8f, 0.00501f, s.shuntOhm);
  menu::step(s, menu::Gain, -1);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.999f, s.currentGain);
  char b[16];
  menu::format(s, menu::Shunt, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("5.01 mOhm", b);
  menu::format(s, menu::Gain, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("0.999", b);
}

static void test_cycling_items_wrap() {
  Settings s = defaultSettings();
  menu::step(s, menu::Backlight, +1);
  menu::step(s, menu::Backlight, +1);
  TEST_ASSERT_EQUAL_UINT8(0, s.backlightIndex);   // 50 -> 100 -> 25
  menu::step(s, menu::GraphWin, -1);
  TEST_ASSERT_EQUAL_UINT8(2, s.graphWindow);      // 2 -> 30 min
  menu::step(s, menu::AutoDim, +1);
  TEST_ASSERT_TRUE(s.autoDim);
}

static void test_validate_repairs_corrupt_record() {
  Settings s = defaultSettings();
  s.capacityMah = 0;
  s.startPct = 250;
  s.chemistry = (Chemistry)9;
  s.warnV = NAN;
  s.shuntOhm = -1.0f;
  s.currentGain = 50.0f;
  s.backlightIndex = 7;
  s.graphWindow = 9;
  TEST_ASSERT_FALSE(validate(s));
  TEST_ASSERT_EQUAL_UINT32(2500, s.capacityMah);
  TEST_ASSERT_EQUAL_UINT8(100, s.startPct);
  TEST_ASSERT_EQUAL(Chemistry::LiFePO4_4S, s.chemistry);
  TEST_ASSERT_EQUAL_FLOAT(12.4f, s.warnV);
  TEST_ASSERT_EQUAL_FLOAT(0.005f, s.shuntOhm);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, s.currentGain);
  TEST_ASSERT_TRUE(validate(s));   // now clean
}

static void test_validate_fixes_inverted_thresholds() {
  Settings s = defaultSettings();
  s.warnV = 11.5f;
  s.critV = 12.0f;
  TEST_ASSERT_FALSE(validate(s));
  TEST_ASSERT_TRUE(s.critV < s.warnV);
}

static void test_every_item_has_label_and_value() {
  Settings s = defaultSettings();
  char b[24];
  for (int i = 0; i < menu::COUNT; i++) {
    TEST_ASSERT_TRUE(strlen(menu::label(i)) > 0);
    menu::format(s, i, b, sizeof b);
    TEST_ASSERT_TRUE(strlen(b) > 0);
  }
  TEST_ASSERT_TRUE(menu::isAction(menu::Zero));
  TEST_ASSERT_FALSE(menu::isAction(menu::Capacity));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_defaults_match_brief);
  RUN_TEST(test_chemistry_step_applies_preset);
  RUN_TEST(test_warning_stays_above_critical);
  RUN_TEST(test_voltage_steps_do_not_drift);
  RUN_TEST(test_capacity_steps_through_list);
  RUN_TEST(test_start_pct_5_percent_steps);
  RUN_TEST(test_calibration_steps);
  RUN_TEST(test_cycling_items_wrap);
  RUN_TEST(test_validate_repairs_corrupt_record);
  RUN_TEST(test_validate_fixes_inverted_thresholds);
  RUN_TEST(test_every_item_has_label_and_value);
  return UNITY_END();
}
