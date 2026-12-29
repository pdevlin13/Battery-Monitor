// Host tests for the monitor cell logic: pio test -e native
#include <unity.h>
#include "cell.h"

void setUp() {}
void tearDown() {}

static const CellConfig kCfg = {2.5f, 4.4f, 3.5f, 3.6f, 3.3f, 10000, 10.0f};

// One reading per second, as the firmware takes them.
template <typename F>
static uint32_t feed(CellMonitor& c, uint32_t from, uint32_t to, F v) {
  for (uint32_t ms = from; ms < to; ms += 1000) c.add(v(ms), ms);
  return to;
}

static void test_percent_curve() {
  TEST_ASSERT_EQUAL_FLOAT(0.0f, liionPercent(3.2f));
  TEST_ASSERT_EQUAL_FLOAT(0.0f, liionPercent(3.3f));
  TEST_ASSERT_EQUAL_FLOAT(50.0f, liionPercent(3.82f));
  TEST_ASSERT_EQUAL_FLOAT(100.0f, liionPercent(4.25f));
  float last = -1;
  for (float v = 3.2f; v < 4.3f; v += 0.01f) {   // never goes backwards
    float p = liionPercent(v);
    TEST_ASSERT_TRUE(p >= last);
    last = p;
  }
}

static void test_usb_when_no_cell() {
  CellMonitor c(kCfg);
  feed(c, 0, 60000, [](uint32_t) { return 0.08f; });   // divider reads ~0
  TEST_ASSERT_EQUAL(CellState::Usb, c.state());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, c.percent());
}

// T-Display-S3: USB lifts the reading to ~4.6 V with the cell plugged in.
// That's USB, not a full cell; unplugged, the cell's own voltage is used at once.
static void test_usb_when_reading_too_high() {
  CellMonitor c(kCfg);
  feed(c, 0, 60000, [](uint32_t) { return 4.62f; });
  TEST_ASSERT_EQUAL(CellState::Usb, c.state());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, c.percent());
  feed(c, 60000, 61000, [](uint32_t) { return 3.94f; });   // USB unplugged
  TEST_ASSERT_EQUAL(CellState::Ok, c.state());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 3.94f, c.volts());
  c.add(4.20f, 62000);                                    // a full cell is still a cell
  TEST_ASSERT_EQUAL(CellState::Ok, c.state());
}

static void test_first_reading_seeds_filter() {
  CellMonitor c(kCfg);
  c.add(3.95f, 0);
  TEST_ASSERT_EQUAL(CellState::Ok, c.state());
  TEST_ASSERT_EQUAL_FLOAT(3.95f, c.volts());
}

static void test_low_warning_with_hysteresis() {
  CellMonitor c(kCfg);
  uint32_t t = feed(c, 0, 10000, [](uint32_t) { return 3.7f; });
  TEST_ASSERT_EQUAL(CellState::Ok, c.state());
  t = feed(c, t, t + 60000, [](uint32_t) { return 3.48f; });
  TEST_ASSERT_EQUAL(CellState::Low, c.state());
  t = feed(c, t, t + 60000, [](uint32_t) { return 3.56f; });   // above 3.5, below 3.6
  TEST_ASSERT_EQUAL(CellState::Low, c.state());
  feed(c, t, t + 60000, [](uint32_t) { return 3.65f; });       // e.g. load removed
  TEST_ASSERT_EQUAL(CellState::Ok, c.state());
}

static void test_flat_after_hold() {
  CellMonitor c(kCfg);
  c.add(3.29f, 0);   // e.g. woken by button A with a flat cell
  TEST_ASSERT_EQUAL(CellState::Low, c.state());
  feed(c, 1000, 10000, [](uint32_t) { return 3.29f; });
  TEST_ASSERT_EQUAL(CellState::Low, c.state());   // 9 s: not yet
  c.add(3.29f, 10000);
  TEST_ASSERT_EQUAL(CellState::Flat, c.state());
}

static void test_short_dip_does_not_sleep() {
  // Cell at 3.36 V; a 3 s dip to 3.1 V (e.g. backlight forced to full).
  CellMonitor c(kCfg);
  uint32_t t = feed(c, 0, 60000, [](uint32_t) { return 3.36f; });
  t = feed(c, t, t + 3000, [](uint32_t) { return 3.10f; });
  t = feed(c, t, t + 60000, [](uint32_t) { return 3.36f; });
  TEST_ASSERT_EQUAL(CellState::Low, c.state());
}

static void test_slow_discharge_reaches_flat() {
  // 3.6 V falling 1 mV every 10 s: Low first, then Flat.
  CellMonitor c(kCfg);
  bool sawLow = false;
  uint32_t ms = 0;
  for (; ms < 8000000 && c.state() != CellState::Flat; ms += 1000) {
    c.add(3.6f - ms * 1e-7f, ms);
    if (c.state() == CellState::Low) sawLow = true;
  }
  TEST_ASSERT_TRUE(sawLow);
  TEST_ASSERT_EQUAL(CellState::Flat, c.state());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 3.3f, c.volts());
}

static void test_flat_is_latched() {
  CellMonitor c(kCfg);
  feed(c, 0, 20000, [](uint32_t) { return 3.2f; });
  TEST_ASSERT_EQUAL(CellState::Flat, c.state());
  feed(c, 20000, 40000, [](uint32_t) { return 3.4f; });   // recovers with load off
  TEST_ASSERT_EQUAL(CellState::Flat, c.state());          // still sleeps
}

static void test_usb_never_flat() {
  CellMonitor u(kCfg);
  feed(u, 0, 600000, [](uint32_t) { return 0.5f; });
  TEST_ASSERT_EQUAL(CellState::Usb, u.state());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_percent_curve);
  RUN_TEST(test_usb_when_no_cell);
  RUN_TEST(test_usb_when_reading_too_high);
  RUN_TEST(test_first_reading_seeds_filter);
  RUN_TEST(test_low_warning_with_hysteresis);
  RUN_TEST(test_flat_after_hold);
  RUN_TEST(test_short_dip_does_not_sleep);
  RUN_TEST(test_slow_discharge_reaches_flat);
  RUN_TEST(test_flat_is_latched);
  RUN_TEST(test_usb_never_flat);
  return UNITY_END();
}
