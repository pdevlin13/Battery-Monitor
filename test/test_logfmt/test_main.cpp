// Host tests for the session log format: pio test -e native
#include <unity.h>
#include <string.h>
#include "logfmt.h"

void setUp() {}
void tearDown() {}

static void test_row_format() {
  char b[80];
  size_t n = formatLogRow(b, sizeof b, 3610, true, 13.2834f, 0.4213f, 5.5961f, 312.44, 0);
  TEST_ASSERT_EQUAL_STRING("3610,13.283,0.421,5.60,312.4,0\n", b);
  TEST_ASSERT_EQUAL(strlen(b), n);
}

static void test_row_without_readings_has_empty_fields() {
  char b[80];
  formatLogRow(b, sizeof b, 20, false, 0, 0, 0, 1.24, 2);
  TEST_ASSERT_EQUAL_STRING("20,,,,1.2,2\n", b);   // %.1f rounds half to even
}

static void test_row_no_negative_zero() {
  char b[80];
  formatLogRow(b, sizeof b, 10, true, 13.0f, -0.0002f, -0.002f, 0, 0);
  TEST_ASSERT_EQUAL_STRING("10,13.000,0.000,0.00,0.0,0\n", b);
}

static void test_row_too_long_for_buffer() {
  char b[10];
  TEST_ASSERT_EQUAL(0, formatLogRow(b, sizeof b, 3610, true, 13.2f, 0.42f, 5.6f, 312.4, 0));
}

static void test_averager_power_is_mean_of_products() {
  LogAverager avg;
  avg.add(12.0f, 0.5f);    // receive
  avg.add(11.0f, 8.0f);    // TX peak, voltage sags
  float v, a, w;
  TEST_ASSERT_TRUE(avg.take(&v, &a, &w));
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 11.5f, v);
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 4.25f, a);
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, (6.0f + 88.0f) / 2, w);   // not 11.5 x 4.25
  TEST_ASSERT_FALSE(avg.take(&v, &a, &w));                  // emptied by take
  TEST_ASSERT_EQUAL_FLOAT(0.0f, v);
}

static void test_file_names() {
  char b[16];
  logFileName(1, b, sizeof b);     TEST_ASSERT_EQUAL_STRING("s0001.csv", b);
  logFileName(12345, b, sizeof b); TEST_ASSERT_EQUAL_STRING("s12345.csv", b);

  uint32_t id = 0;
  TEST_ASSERT_TRUE(parseLogFileName("s0042.csv", &id));    TEST_ASSERT_EQUAL_UINT32(42, id);
  TEST_ASSERT_TRUE(parseLogFileName("/s12345.csv", &id));  TEST_ASSERT_EQUAL_UINT32(12345, id);
  TEST_ASSERT_FALSE(parseLogFileName("s.csv", &id));
  TEST_ASSERT_FALSE(parseLogFileName("s0001.txt", &id));
  TEST_ASSERT_FALSE(parseLogFileName("s0001.csv.bak", &id));
  TEST_ASSERT_FALSE(parseLogFileName("x0001.csv", &id));
  TEST_ASSERT_FALSE(parseLogFileName("s99999999999.csv", &id));   // overflow
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_row_format);
  RUN_TEST(test_row_without_readings_has_empty_fields);
  RUN_TEST(test_row_no_negative_zero);
  RUN_TEST(test_row_too_long_for_buffer);
  RUN_TEST(test_averager_power_is_mean_of_products);
  RUN_TEST(test_file_names);
  return UNITY_END();
}
