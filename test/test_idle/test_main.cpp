// Host tests for the no-battery power save: pio test -e native
#include <unity.h>
#include "idle.h"

void setUp() {}
void tearDown() {}

static const uint32_t MIN = 60000;

static void test_sleeps_after_limit_with_no_battery() {
  IdleTimer t(5.0f, 30 * MIN);
  for (uint32_t ms = 0; ms < 30 * MIN; ms += 35) t.reading(0.0f, ms);   // INA226 reads 0 V
  TEST_ASSERT_FALSE(t.expired(30 * MIN - 1));
  TEST_ASSERT_TRUE(t.expired(30 * MIN));
}

static void test_no_readings_at_all_also_sleeps() {
  IdleTimer t(5.0f, 30 * MIN);   // INA226 missing: nothing arrives
  TEST_ASSERT_TRUE(t.expired(30 * MIN));
}

static void test_battery_reading_keeps_it_awake() {
  IdleTimer t(5.0f, 30 * MIN);
  t.reading(12.0f, 29 * MIN);
  TEST_ASSERT_FALSE(t.expired(58 * MIN));
  TEST_ASSERT_TRUE(t.expired(59 * MIN));
}

static void test_low_noise_reading_is_not_a_battery() {
  IdleTimer t(5.0f, 30 * MIN);
  t.reading(0.19f, 20 * MIN);    // stray reading with nothing connected
  t.reading(4.99f, 25 * MIN);
  TEST_ASSERT_TRUE(t.expired(30 * MIN));
}

static void test_press_or_serial_restarts_the_time() {
  IdleTimer t(5.0f, 30 * MIN);
  t.activity(20 * MIN);
  TEST_ASSERT_FALSE(t.expired(49 * MIN));
  TEST_ASSERT_TRUE(t.expired(50 * MIN));
}

static void test_activity_after_now_is_not_idle() {
  IdleTimer t(5.0f, 30 * MIN);
  t.activity(1000);
  TEST_ASSERT_EQUAL_UINT32(0, t.idleMs(999));   // not ~49 days
  TEST_ASSERT_FALSE(t.expired(999));
}

static void test_millis_wrap() {
  IdleTimer t(5.0f, 30 * MIN);
  t.activity(0xFFFFFFFFu - 1000);
  TEST_ASSERT_FALSE(t.expired(10 * MIN));
  TEST_ASSERT_TRUE(t.expired(31 * MIN));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_sleeps_after_limit_with_no_battery);
  RUN_TEST(test_no_readings_at_all_also_sleeps);
  RUN_TEST(test_battery_reading_keeps_it_awake);
  RUN_TEST(test_low_noise_reading_is_not_a_battery);
  RUN_TEST(test_press_or_serial_restarts_the_time);
  RUN_TEST(test_activity_after_now_is_not_idle);
  RUN_TEST(test_millis_wrap);
  return UNITY_END();
}
