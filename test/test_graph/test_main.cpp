// Host tests for graph history: pio test -e native
#include <unity.h>
#include "graph_data.h"

void setUp() {}
void tearDown() {}

static void test_point_summarises_interval() {
  Trace t(1000);
  t.add(13.2f, 0.4f, 0);
  t.add(12.7f, 7.8f, 300);   // TX peak
  t.add(13.1f, 0.5f, 600);
  t.add(13.3f, 0.3f, 1000);  // starts the next interval
  TEST_ASSERT_EQUAL_INT(1, t.count());
  const TracePoint& p = t.at(0);
  TEST_ASSERT_EQUAL_UINT16(3, p.n);
  TEST_ASSERT_EQUAL_FLOAT(12.7f, p.vMin);
  TEST_ASSERT_EQUAL_FLOAT(13.2f, p.vMax);
  TEST_ASSERT_EQUAL_FLOAT(0.4f, p.aMin);
  TEST_ASSERT_EQUAL_FLOAT(7.8f, p.aMax);
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 2.9f, p.aMean);
  TEST_ASSERT_EQUAL_UINT16(1, t.partial().n);
}

static void test_short_burst_survives_long_interval() {
  // 30 min window: 15 s points. A 2 s burst at 6 A among 0.4 A.
  Trace t(15000);
  for (uint32_t ms = 0; ms < 15000; ms += 35)
    t.add(13.0f, (ms >= 5000 && ms < 7000) ? 6.0f : 0.4f, ms);
  t.tick(15000);
  TEST_ASSERT_EQUAL_INT(1, t.count());
  TEST_ASSERT_EQUAL_FLOAT(6.0f, t.at(0).aMax);           // peak kept
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 1.15f, t.at(0).aMean);  // mean diluted
}

static void test_gaps_recorded() {
  Trace t(1000);
  t.add(13.0f, 1.0f, 0);
  t.tick(3500);   // no readings for 3 intervals
  TEST_ASSERT_EQUAL_INT(3, t.count());
  TEST_ASSERT_EQUAL_UINT16(1, t.at(0).n);
  TEST_ASSERT_EQUAL_UINT16(0, t.at(1).n);
  TEST_ASSERT_EQUAL_UINT16(0, t.at(2).n);
}

static void test_ring_keeps_newest() {
  Trace t(1000);
  for (int s = 0; s < 200; s++) t.add(12.0f + s * 0.01f, (float)s, s * 1000u);
  TEST_ASSERT_EQUAL_INT(Trace::CAPACITY, t.count());
  TEST_ASSERT_EQUAL_FLOAT(79.0f, t.at(0).aMean);    // 200 - 1 partial - 120
  TEST_ASSERT_EQUAL_FLOAT(198.0f, t.at(Trace::CAPACITY - 1).aMean);
  TEST_ASSERT_EQUAL_FLOAT(199.0f, t.partial().aMean);
}

static void test_very_long_gap_clears_window() {
  Trace t(1000);
  for (int s = 0; s < 50; s++) t.add(13.0f, 1.0f, s * 1000u);
  t.add(13.0f, 2.0f, 3600000u);   // an hour later
  TEST_ASSERT_EQUAL_INT(Trace::CAPACITY, t.count());
  for (int i = 0; i < Trace::CAPACITY; i++) TEST_ASSERT_EQUAL_UINT16(0, t.at(i).n);
  TEST_ASSERT_EQUAL_FLOAT(2.0f, t.partial().aMean);
}

static void test_millis_wrap() {
  Trace t(1000);
  uint32_t ms = 0xFFFFFFFFu - 2500;
  for (int i = 0; i < 6; i++, ms += 1000) t.add(13.0f, 1.0f, ms);
  TEST_ASSERT_EQUAL_INT(5, t.count());
  for (int i = 0; i < 5; i++) TEST_ASSERT_EQUAL_UINT16(1, t.at(i).n);
}

static void test_windows_have_brief_intervals() {
  GraphHistory g;
  TEST_ASSERT_EQUAL_UINT32(1000, g.trace(0).intervalMs());    // 2 min
  TEST_ASSERT_EQUAL_UINT32(5000, g.trace(1).intervalMs());    // 10 min
  TEST_ASSERT_EQUAL_UINT32(15000, g.trace(2).intervalMs());   // 30 min
  for (uint32_t ms = 0; ms <= 30030; ms += 35) g.add(13.0f, 1.0f, ms);   // just past 30 s
  TEST_ASSERT_EQUAL_INT(30, g.trace(0).count());
  TEST_ASSERT_EQUAL_INT(6, g.trace(1).count());
  TEST_ASSERT_EQUAL_INT(2, g.trace(2).count());
}

static void test_volt_range() {
  Trace t(1000);
  TEST_ASSERT_FALSE(voltRange(t).valid);
  t.add(13.30f, 0.4f, 0);
  t.add(13.32f, 0.4f, 500);
  AxisRange r = voltRange(t, 0.2f);
  TEST_ASSERT_TRUE(r.valid);
  TEST_ASSERT_EQUAL_FLOAT(13.30f, r.dataMin);
  TEST_ASSERT_EQUAL_FLOAT(13.32f, r.dataMax);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.22f, r.hi - r.lo);    // min span + padding
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 13.31f, 0.5f * (r.lo + r.hi));
  t.add(12.50f, 7.0f, 700);
  r = voltRange(t, 0.2f);
  TEST_ASSERT_TRUE(r.lo < 12.50f && r.hi > 13.32f);
}

static void test_amp_range_includes_zero() {
  Trace t(1000);
  t.add(13.0f, 0.40f, 0);
  t.add(13.0f, 0.42f, 100);
  AxisRange r = ampRange(t, 0.5f);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, r.lo);
  TEST_ASSERT_TRUE(r.hi >= 0.5f);
  t.add(12.6f, 7.8f, 200);
  r = ampRange(t, 0.5f);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, r.lo);
  TEST_ASSERT_TRUE(r.hi > 7.8f && r.hi < 8.3f);
  t.add(13.6f, -1.0f, 300);   // charging
  r = ampRange(t, 0.5f);
  TEST_ASSERT_TRUE(r.lo < -1.0f);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_point_summarises_interval);
  RUN_TEST(test_short_burst_survives_long_interval);
  RUN_TEST(test_gaps_recorded);
  RUN_TEST(test_ring_keeps_newest);
  RUN_TEST(test_very_long_gap_clears_window);
  RUN_TEST(test_millis_wrap);
  RUN_TEST(test_windows_have_brief_intervals);
  RUN_TEST(test_volt_range);
  RUN_TEST(test_amp_range_includes_zero);
  return UNITY_END();
}
