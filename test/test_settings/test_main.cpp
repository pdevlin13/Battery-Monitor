// Host tests for settings, presets and menu editing: pio test -e native
#include <unity.h>
#include <math.h>
#include <string.h>
#include "settings.h"

void setUp() {}
void tearDown() {}

static void test_defaults_match_brief() {
  Settings s = defaultSettings();
  TEST_ASSERT_EQUAL_UINT32(2500, s.bat[0].capacityMah);
  TEST_ASSERT_EQUAL_UINT8(100, s.startPct);
  TEST_ASSERT_EQUAL(Chemistry::LiFePO4_4S, s.bat[0].chemistry);
  TEST_ASSERT_EQUAL_FLOAT(12.4f, s.bat[0].warnV);
  TEST_ASSERT_EQUAL_FLOAT(12.0f, s.bat[0].critV);
  TEST_ASSERT_EQUAL_FLOAT(0.005f, s.shuntOhm);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, s.currentGain);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, s.cellGain);
  TEST_ASSERT_TRUE(validate(s));
}

static void test_chemistry_step_applies_preset_and_wraps() {
  Settings s = defaultSettings();
  menu::step(s, menu::Chem);
  TEST_ASSERT_EQUAL(Chemistry::LiIon_3S, s.bat[0].chemistry);
  TEST_ASSERT_EQUAL_FLOAT(10.8f, s.bat[0].warnV);
  TEST_ASSERT_EQUAL_FLOAT(10.2f, s.bat[0].critV);
  menu::step(s, menu::Chem);
  TEST_ASSERT_EQUAL(Chemistry::SLA_12V, s.bat[0].chemistry);
  menu::step(s, menu::Chem);
  TEST_ASSERT_EQUAL(Chemistry::LiPo_3S, s.bat[0].chemistry);
  TEST_ASSERT_EQUAL_FLOAT(10.8f, s.bat[0].warnV);
  TEST_ASSERT_EQUAL_FLOAT(10.5f, s.bat[0].critV);
  menu::step(s, menu::Chem);   // wraps
  TEST_ASSERT_EQUAL(Chemistry::LiFePO4_4S, s.bat[0].chemistry);
  TEST_ASSERT_EQUAL_FLOAT(12.4f, s.bat[0].warnV);
}

static void test_warning_wraps_within_range_above_critical() {
  Settings s = defaultSettings();   // 12.4 / 12.0, preset span +/-1 V
  char b[16];
  float lo = 99, hi = 0;
  for (int i = 0; i < 40; i++) {
    menu::step(s, menu::WarnV);
    if (s.bat[0].warnV < lo) lo = s.bat[0].warnV;
    if (s.bat[0].warnV > hi) hi = s.bat[0].warnV;
    TEST_ASSERT_TRUE(s.bat[0].warnV > s.bat[0].critV);
  }
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 12.1f, lo);   // critical + 0.1
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 13.4f, hi);   // preset + 1.0
  // A whole cycle (12.1-13.4 V, 14 values) comes back to the start without drift.
  s = defaultSettings();
  for (int i = 0; i < 14; i++) menu::step(s, menu::WarnV);
  menu::format(s, menu::WarnV, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("12.4 V", b);
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 12.4f, s.bat[0].warnV);
}

static void test_critical_wraps_within_range_below_warning() {
  Settings s = defaultSettings();
  float lo = 99, hi = 0;
  for (int i = 0; i < 40; i++) {
    menu::step(s, menu::CritV);
    if (s.bat[0].critV < lo) lo = s.bat[0].critV;
    if (s.bat[0].critV > hi) hi = s.bat[0].critV;
    TEST_ASSERT_TRUE(s.bat[0].critV < s.bat[0].warnV);
  }
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 11.0f, lo);   // preset - 1.0
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 12.3f, hi);   // warning - 0.1
}

static void test_capacity_steps_through_list_and_wraps() {
  Settings s = defaultSettings();
  menu::step(s, menu::Capacity);
  TEST_ASSERT_EQUAL_UINT32(3000, s.bat[0].capacityMah);
  menu::step(s, menu::Capacity);
  TEST_ASSERT_EQUAL_UINT32(4000, s.bat[0].capacityMah);
  s.bat[0].capacityMah = 10000;
  menu::step(s, menu::Capacity);
  TEST_ASSERT_EQUAL_UINT32(1000, s.bat[0].capacityMah);   // wraps
  s.bat[0].capacityMah = 2600;                              // set over serial
  menu::step(s, menu::Capacity);
  TEST_ASSERT_EQUAL_UINT32(3000, s.bat[0].capacityMah);
  s.bat[0].capacityMah = 12000;                             // above the list
  menu::step(s, menu::Capacity);
  TEST_ASSERT_EQUAL_UINT32(1000, s.bat[0].capacityMah);
}

static void test_start_pct_10_percent_steps_wrap() {
  Settings s = defaultSettings();   // 100
  menu::step(s, menu::StartPct);
  TEST_ASSERT_EQUAL_UINT8(10, s.startPct);
  menu::step(s, menu::StartPct);
  TEST_ASSERT_EQUAL_UINT8(20, s.startPct);
  s.startPct = 85;                  // set over serial
  menu::step(s, menu::StartPct);
  TEST_ASSERT_EQUAL_UINT8(90, s.startPct);
}

static void test_cycling_items_wrap() {
  Settings s = defaultSettings();
  menu::step(s, menu::Backlight);
  menu::step(s, menu::Backlight);
  TEST_ASSERT_EQUAL_UINT8(0, s.backlightIndex);   // 50 -> 100 -> 25
  menu::step(s, menu::GraphWin);
  menu::step(s, menu::GraphWin);
  menu::step(s, menu::GraphWin);
  TEST_ASSERT_EQUAL_UINT8(0, s.graphWindow);      // 2 -> 10 -> 30 -> 2
  menu::step(s, menu::AutoDim);
  TEST_ASSERT_TRUE(s.autoDim);
}

static void test_power_save_on_by_default_and_toggles() {
  Settings s = defaultSettings();
  TEST_ASSERT_TRUE(s.powerSave);
  char b[24];
  menu::format(s, menu::PowerSave, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("On", b);
  TEST_ASSERT_EQUAL_STRING("Power save", menu::label(menu::PowerSave));
  menu::step(s, menu::PowerSave);
  TEST_ASSERT_FALSE(s.powerSave);
  menu::format(s, menu::PowerSave, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("Off", b);
  menu::step(s, menu::PowerSave);
  TEST_ASSERT_TRUE(s.powerSave);
  TEST_ASSERT_FALSE(menu::isAction(menu::PowerSave));
}

static void test_battery_profiles() {
  Settings s = defaultSettings();
  TEST_ASSERT_EQUAL_STRING("Bat 1", s.bat[0].name);
  TEST_ASSERT_EQUAL_STRING("Bat 4", s.bat[3].name);
  char b[24];
  menu::format(s, menu::BatteryItem, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("1: Bat 1", b);
  menu::step(s, menu::BatteryItem);
  TEST_ASSERT_EQUAL_UINT8(1, s.active);
  // Capacity, chemistry and thresholds now edit Bat 2 only.
  menu::step(s, menu::Capacity);
  menu::step(s, menu::Chem);
  TEST_ASSERT_EQUAL_UINT32(3000, s.bat[1].capacityMah);
  TEST_ASSERT_EQUAL(Chemistry::LiIon_3S, s.bat[1].chemistry);
  TEST_ASSERT_EQUAL_UINT32(2500, s.bat[0].capacityMah);
  TEST_ASSERT_EQUAL(Chemistry::LiFePO4_4S, s.bat[0].chemistry);
  menu::format(s, menu::Capacity, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("3000 mAh", b);
  for (int i = 0; i < 3; i++) menu::step(s, menu::BatteryItem);
  TEST_ASSERT_EQUAL_UINT8(0, s.active);   // wraps after Bat 4
}

static void test_validate_repairs_battery_names() {
  Settings s = defaultSettings();
  s.bat[2].name[0] = 0;                          // empty
  memset(s.bat[3].name, 'x', sizeof s.bat[3].name);   // no terminator
  s.active = 9;
  TEST_ASSERT_FALSE(validate(s));
  TEST_ASSERT_EQUAL_STRING("Bat 3", s.bat[2].name);
  TEST_ASSERT_EQUAL_STRING("xxxxxxxxxx", s.bat[3].name);  // cut to 10
  TEST_ASSERT_EQUAL_UINT8(0, s.active);
  TEST_ASSERT_TRUE(validName("Bioenno 3A"));
  TEST_ASSERT_FALSE(validName("Eleven chrs"));
  TEST_ASSERT_FALSE(validName("tab	here"));
}

static void test_actions_change_nothing() {
  Settings s = defaultSettings(), before = s;
  menu::step(s, menu::Reset);
  menu::step(s, menu::Exit);
  TEST_ASSERT_EQUAL_MEMORY(&before, &s, sizeof s);
}

static void test_validate_repairs_corrupt_record() {
  Settings s = defaultSettings();
  s.bat[0].capacityMah = 0;
  s.startPct = 250;
  s.bat[0].chemistry = (Chemistry)9;
  s.bat[0].warnV = NAN;
  s.shuntOhm = -1.0f;
  s.currentGain = 50.0f;
  s.backlightIndex = 7;
  s.graphWindow = 9;
  TEST_ASSERT_FALSE(validate(s));
  TEST_ASSERT_EQUAL_UINT32(2500, s.bat[0].capacityMah);
  TEST_ASSERT_EQUAL_UINT8(100, s.startPct);
  TEST_ASSERT_EQUAL(Chemistry::LiFePO4_4S, s.bat[0].chemistry);
  TEST_ASSERT_EQUAL_FLOAT(12.4f, s.bat[0].warnV);
  TEST_ASSERT_EQUAL_FLOAT(0.005f, s.shuntOhm);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, s.currentGain);
  TEST_ASSERT_TRUE(validate(s));   // now clean
}

static void test_validate_fixes_inverted_thresholds() {
  Settings s = defaultSettings();
  s.bat[0].warnV = 11.5f;
  s.bat[0].critV = 12.0f;
  TEST_ASSERT_FALSE(validate(s));
  TEST_ASSERT_TRUE(s.bat[0].critV < s.bat[0].warnV);
}

static void test_gain_range_matches_validate() {
  TEST_ASSERT_TRUE(gainInRange(0.8f));
  TEST_ASSERT_TRUE(gainInRange(1.0f));
  TEST_ASSERT_TRUE(gainInRange(1.2f));
  TEST_ASSERT_FALSE(gainInRange(0.79f));
  TEST_ASSERT_FALSE(gainInRange(1.21f));
  TEST_ASSERT_FALSE(gainInRange(0.0f));
  TEST_ASSERT_FALSE(gainInRange(-1.0f));
  TEST_ASSERT_FALSE(gainInRange(NAN));
  // Anything gainInRange accepts survives validate() unchanged, and the rest is repaired.
  const float gains[] = {0.8f, 1.2f, 0.79f, 1.21f};
  for (float g : gains) {
    Settings s = defaultSettings();
    s.currentGain = g;
    TEST_ASSERT_EQUAL(gainInRange(g), validate(s));
  }
}

static void test_every_item_has_label_and_value() {
  Settings s = defaultSettings();
  char b[24];
  for (int i = 0; i < menu::COUNT; i++) {
    TEST_ASSERT_TRUE(strlen(menu::label(i)) > 0);
    menu::format(s, i, b, sizeof b);
    TEST_ASSERT_TRUE(menu::isAction(i) ? strlen(b) == 0 : strlen(b) > 0);
  }
  TEST_ASSERT_TRUE(menu::isAction(menu::Reset));
  TEST_ASSERT_TRUE(menu::isAction(menu::Exit));
  TEST_ASSERT_FALSE(menu::isAction(menu::Capacity));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_defaults_match_brief);
  RUN_TEST(test_chemistry_step_applies_preset_and_wraps);
  RUN_TEST(test_warning_wraps_within_range_above_critical);
  RUN_TEST(test_critical_wraps_within_range_below_warning);
  RUN_TEST(test_capacity_steps_through_list_and_wraps);
  RUN_TEST(test_start_pct_10_percent_steps_wrap);
  RUN_TEST(test_cycling_items_wrap);
  RUN_TEST(test_power_save_on_by_default_and_toggles);
  RUN_TEST(test_battery_profiles);
  RUN_TEST(test_validate_repairs_battery_names);
  RUN_TEST(test_actions_change_nothing);
  RUN_TEST(test_validate_repairs_corrupt_record);
  RUN_TEST(test_validate_fixes_inverted_thresholds);
  RUN_TEST(test_gain_range_matches_validate);
  RUN_TEST(test_every_item_has_label_and_value);
  return UNITY_END();
}
