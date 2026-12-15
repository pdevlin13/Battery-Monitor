// Host tests for the key=value settings protocol: pio test -e native
#include <unity.h>
#include <string.h>
#include <string>
#include <vector>
#include "config_kv.h"

void setUp() {}
void tearDown() {}

static void collect(const char* line, void* ctx) {
  static_cast<std::vector<std::string>*>(ctx)->push_back(line);
}

static std::vector<std::string> lines(const Settings& s) {
  std::vector<std::string> v;
  configLines(s, collect, &v);
  return v;
}

static bool set(Settings& s, const char* kv, char* err = nullptr) {
  char buf[96], e[64];
  snprintf(buf, sizeof buf, "%s", kv);
  char *k, *v;
  if (!splitKeyValue(buf, &k, &v)) return false;
  return configSet(s, k, v, err ? err : e, 64);
}

static void test_defaults_listed() {
  auto v = lines(defaultSettings());
  TEST_ASSERT_EQUAL_STRING("version=1", v[0].c_str());
  TEST_ASSERT_EQUAL_STRING("active=1", v[1].c_str());
  TEST_ASSERT_EQUAL_STRING("bat1.name=Bat 1", v[2].c_str());
  TEST_ASSERT_EQUAL_STRING("bat1.capacity=2500", v[3].c_str());
  TEST_ASSERT_EQUAL_STRING("bat1.chem=lifepo4", v[4].c_str());
  TEST_ASSERT_EQUAL_STRING("bat1.alarm=12.40,12.00", v[5].c_str());
  TEST_ASSERT_EQUAL_STRING("bat4.name=Bat 4", v[14].c_str());
  TEST_ASSERT_EQUAL_STRING("start=100", v[18].c_str());
  TEST_ASSERT_EQUAL_STRING("backlight=50", v[19].c_str());
  TEST_ASSERT_EQUAL_STRING("cellgain=1.0000", v.back().c_str());
  TEST_ASSERT_EQUAL_STRING("powersave=1", v[21].c_str());
  TEST_ASSERT_EQUAL(28, (int)v.size());
}

// Everything the monitor prints can be sent back and gives the same settings.
static void test_round_trip() {
  Settings a = defaultSettings();
  TEST_ASSERT_TRUE(set(a, "bat2.name=Bioenno 3A"));
  TEST_ASSERT_TRUE(set(a, "bat2.capacity=3000"));
  TEST_ASSERT_TRUE(set(a, "bat3.chem=sla"));
  TEST_ASSERT_TRUE(set(a, "bat3.alarm=11.9,11.5"));
  TEST_ASSERT_TRUE(set(a, "active=2"));
  TEST_ASSERT_TRUE(set(a, "backlight=100"));
  TEST_ASSERT_TRUE(set(a, "graph=30"));
  TEST_ASSERT_TRUE(set(a, "gain=1.004"));
  TEST_ASSERT_TRUE(set(a, "zero_ma=-1.5"));

  Settings b = defaultSettings();
  for (const std::string& l : lines(a)) {
    if (l.rfind("version=", 0) == 0) continue;
    TEST_ASSERT_TRUE_MESSAGE(set(b, l.c_str()), l.c_str());
  }
  auto la = lines(a), lb = lines(b);
  for (size_t i = 0; i < la.size(); i++) TEST_ASSERT_EQUAL_STRING(la[i].c_str(), lb[i].c_str());
  TEST_ASSERT_EQUAL_UINT8(1, b.active);
  TEST_ASSERT_EQUAL_STRING("Bioenno 3A", b.bat[1].name);
}

static void test_chem_loads_preset_thresholds() {
  Settings s = defaultSettings();
  TEST_ASSERT_TRUE(set(s, "bat2.chem=lipo3s"));
  TEST_ASSERT_EQUAL(Chemistry::LiPo_3S, s.bat[1].chemistry);
  TEST_ASSERT_EQUAL_FLOAT(10.5f, s.bat[1].critV);
  TEST_ASSERT_TRUE(set(s, "bat1.chem=liion3s"));
  TEST_ASSERT_EQUAL_FLOAT(10.8f, s.bat[0].warnV);
  TEST_ASSERT_EQUAL_FLOAT(10.2f, s.bat[0].critV);
}

static void test_rejects_bad_values_unchanged() {
  Settings s = defaultSettings(), before = s;
  char err[64];
  const char* bad[] = {
    "bat1.alarm=12.0,12.4",     // warning below critical
    "bat1.alarm=12.4",          // one value
    "bat1.alarm=20,19",         // above 15 V
    "bat1.capacity=50",
    "bat1.capacity=2500mAh",
    "bat1.chem=nicd",
    "bat1.name=",
    "bat1.name=Far too long a name",
    "bat5.name=x",
    "active=0", "active=5",
    "start=0", "backlight=75", "autodim=2", "powersave=2", "powersave=on", "graph=5",
    "gain=1.5", "shunt=0.5", "shunt=abc",
    "version=2", "colour=red",
  };
  for (const char* kv : bad) {
    TEST_ASSERT_FALSE_MESSAGE(set(s, kv, err), kv);
    TEST_ASSERT_TRUE(strlen(err) > 0);
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&before, &s, sizeof s, kv);
  }
  set(s, "bat1.alarm=12.0,12.4", err);
  TEST_ASSERT_EQUAL_STRING("alarm: 8-15 V, warning above critical", err);
}

static void test_powersave_key() {
  Settings s = defaultSettings();
  auto l = lines(s);
  bool found = false;
  for (auto& x : l) found |= x == "powersave=1";
  TEST_ASSERT_TRUE(found);
  TEST_ASSERT_TRUE(set(s, "powersave=0"));
  TEST_ASSERT_FALSE(s.powerSave);
  TEST_ASSERT_TRUE(set(s, "powersave=1"));
  TEST_ASSERT_TRUE(s.powerSave);
}

static void test_names_may_contain_spaces_and_equals() {
  Settings s = defaultSettings();
  TEST_ASSERT_TRUE(set(s, "bat1.name=A=B 2"));   // split at the first '=' only
  TEST_ASSERT_EQUAL_STRING("A=B 2", s.bat[0].name);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_defaults_listed);
  RUN_TEST(test_round_trip);
  RUN_TEST(test_chem_loads_preset_thresholds);
  RUN_TEST(test_rejects_bad_values_unchanged);
  RUN_TEST(test_names_may_contain_spaces_and_equals);
  RUN_TEST(test_powersave_key);
  return UNITY_END();
}
