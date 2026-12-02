// Host tests for INA226 register maths: pio test -e native
#include <unity.h>
#include "ina226_math.h"

using namespace ina226;

void setUp() {}
void tearDown() {}

static void test_cal_for_5mohm_is_2048() {
  TEST_ASSERT_EQUAL_UINT16(2048, calValue(0.005f, 0.0005f));
}

static void test_cal_tracks_measured_shunt() {
  // 4.97 mOhm: 0.00512 / (0.0005 * 0.00497) = 2060.36
  TEST_ASSERT_EQUAL_UINT16(2060, calValue(0.00497f, 0.0005f));
  // Rounded CAL gives an LSB within 0.02 % of 0.5 mA.
  TEST_ASSERT_FLOAT_WITHIN(0.0000001f, 0.0005f, actualCurrentLsb(2060, 0.00497f));
}

static void test_cal_clamps() {
  TEST_ASSERT_EQUAL_UINT16(32767, calValue(0.00001f, 0.0005f));
  TEST_ASSERT_EQUAL_UINT16(1, calValue(1000.0f, 0.0005f));
}

static void test_config_word() {
  TEST_ASSERT_EQUAL_HEX16(0x4527, configWord(AVG_16, CT_1100US, CT_1100US));
  TEST_ASSERT_EQUAL_HEX16(0x4127, configWord(AVG_1, CT_1100US, CT_1100US));  // chip reset value
}

static void test_conversion_period_about_35ms() {
  TEST_ASSERT_EQUAL_UINT32(35200, conversionPeriodUs(AVG_16, CT_1100US, CT_1100US));
}

static void test_bus_volts() {
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 13.8f, busVolts(11040));        // 11040 * 1.25 mV
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 13.8138f, busVolts(11040, 1.001f));
}

static void test_current_signed_and_scaled() {
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 6.0f, currentAmps(12000, 0.0005f));
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.0015f, currentAmps(0xFFFD, 0.0005f));  // -3 counts
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 16.3835f, currentAmps(0x7FFF, 0.0005f));  // full scale
}

static void test_zero_removed_before_gain() {
  // 2 mA offset, gain 1.01: (6.002 - 0.002) * 1.01 = 6.06
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 6.06f, currentAmps(12004, 0.0005f, 1.01f, 0.002f));
  // No-load reading is zero whatever the gain.
  TEST_ASSERT_FLOAT_WITHIN(1e-7f, 0.0f, currentAmps(4, 0.0005f, 1.05f, 0.002f));
}

static void test_gain_to_match_meter() {
  // Shows 4.95 A at gain 1.0, meter says 5.00 A.
  float g = gainToMatch(1.0f, 4.95f, 5.0f);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.010101f, g);
  // Re-calibrating an already-calibrated unit compounds correctly.
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, g * 1.002f, gainToMatch(g, 5.0f, 5.01f));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_cal_for_5mohm_is_2048);
  RUN_TEST(test_cal_tracks_measured_shunt);
  RUN_TEST(test_cal_clamps);
  RUN_TEST(test_config_word);
  RUN_TEST(test_conversion_period_about_35ms);
  RUN_TEST(test_bus_volts);
  RUN_TEST(test_current_signed_and_scaled);
  RUN_TEST(test_zero_removed_before_gain);
  RUN_TEST(test_gain_to_match_meter);
  return UNITY_END();
}
