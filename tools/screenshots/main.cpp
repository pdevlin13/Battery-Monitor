// Renders the firmware's real screen code to PNG files on the PC.
//
//   pio run -e esp32dev        (once, to download TFT_eSPI's fonts)
//   pio run -e screens
//   .pio\build\screens\program.exe [output-dir]
//
// Each scenario fills a UiModel with sample data and calls the same
// screens::draw* functions the firmware uses.

#include <string>

#include "stats.h"
#include "ui/backlight.h"
#include "ui/screens.h"
#include "ui/widgets.h"

// ---- Stubs for the few things the Diagnostics screen asks about ----
namespace backlight {
uint8_t levelPct() { return 50; }
bool activeLow() { return false; }
bool autoDim() { return false; }
}  // namespace backlight
namespace ui {
uint8_t rotation() { return 1; }
bool inverted() { return true; }
}  // namespace ui

static TFT_eSPI tft;
static TFT_eSprite frame(&tft);
static std::string outDir = ".";

// A session 47 minutes in on a 2500 mAh LiFePO4, monitor on its cell.
static UiModel baseModel() {
  UiModel m = {};
  m.reading = {13.28f, 0.42f, 13.28f * 0.42f, 0};
  m.sensorOk = true;
  m.readingsPerS = 28;
  m.sensorStats = {79310, 3, 0, 0, 0};
  m.totals.mAh = 312.4;
  m.totals.Wh = 4.12;
  m.totals.elapsedS = 47 * 60 + 5;
  m.totals.peakA = 7.84f;
  m.totals.minV = 12.58f;
  m.totals.maxV = 13.41f;
  m.totals.readings = 79310;
  m.avgA = 0.66f;
  m.capacityMah = 2500;
  m.batteryName = "Bat 1";
  m.socPct = socPct(2500, 100, m.totals.mAh);
  m.hoursLeft = hoursRemaining(2500, 100, m.totals.mAh, 0.66f);
  m.uptimeS = 47 * 60 + 12;
  m.cellV = 3.92f;
  m.cellPct = liionPercent(3.92f);
  m.cellState = CellState::Ok;
  return m;
}

static void save(const char* name);

// ---- Simulated activations for the Graph screen ----
// LiFePO4 sagging slowly from 13.35 V, 60 mOhm internal resistance.
// Readings every 35 ms, as from the INA226.
static uint32_t rng = 12345;
static float rnd() {   // 0..1
  rng = rng * 1664525u + 1013904223u;
  return (rng >> 8) / 16777216.0f;
}

enum class Op { Ssb, Cw };

static void simulate(GraphHistory& g, Op mode, uint32_t minutes, uint32_t gapAtS = 0,
                     float voc0 = 13.35f) {
  rng = 12345;
  bool tx = false;
  uint32_t phaseEnd = 30000, element = 0;
  float amps = 0.42f;
  for (uint32_t ms = 0; ms < minutes * 60000u; ms += 35) {
    if (ms >= phaseEnd) {   // swap between listening and an over
      tx = !tx;
      phaseEnd = ms + (uint32_t)(tx ? 20000 + rnd() * 40000 : 40000 + rnd() * 80000);
    }
    if (ms >= element) {    // new syllable / CW element
      if (!tx) {
        amps = 0.42f + (rnd() - 0.5f) * 0.04f;
        element = ms + 500;
      } else if (mode == Op::Ssb) {
        float r = rnd();
        amps = r < 0.3f ? 1.2f : 1.2f + 6.6f * r * r;   // pauses and speech peaks
        element = ms + 120;
      } else {
        bool down = rnd() < 0.55f;
        amps = down ? 7.5f : 0.9f;
        element = ms + (rnd() < 0.3f ? 180 : 60);   // dah or dit at 20 wpm
      }
    }
    if (gapAtS && ms >= gapAtS * 1000 && ms < gapAtS * 1000 + 12000) continue;  // sensor dropout
    float voc = voc0 - 0.15f * ms / (minutes * 60000.0f);
    g.add(voc - 0.06f * amps, amps, ms);
  }
}

static void graphShot(const char* name, const GraphHistory& g, int window) {
  UiModel m = baseModel();
  const Trace& t = g.trace(window);
  const TracePoint& p = t.partial().n ? t.partial() : t.at(t.count() - 1);
  m.reading = {p.vMean, p.aMean, p.vMean * p.aMean, 0};
  m.graph = &t;
  m.graphMinutes = GraphHistory::WINDOW_MIN[window];
  m.warnV = 12.4f;
  m.critV = 12.0f;
  frame.fillSprite(col::BG);
  screens::drawGraph(frame, m);
  save(name);
}

static void save(const char* name) {
  std::string path = outDir + "/" + name + ".png";
  if (frame.savePng(path.c_str(), 3)) printf("wrote %s\n", path.c_str());
  else printf("FAILED %s\n", path.c_str());
}

template <typename F>
static void shot(const char* name, F draw) {
  frame.fillSprite(col::BG);
  draw();
  save(name);
}

int main(int argc, char** argv) {
  if (argc > 1) outDir = argv[1];
  frame.setColorDepth(8);   // as on the board

  shot("main_receive", [] { screens::drawMain(frame, baseModel()); });

  shot("main_transmit", [] {
    UiModel m = baseModel();
    m.reading = {12.71f, 7.84f, 12.71f * 7.84f, 0};
    screens::drawMain(frame, m);
  });

  shot("main_low", [] {
    UiModel m = baseModel();
    m.reading = {12.21f, 0.48f, 12.21f * 0.48f, 0};
    m.totals.mAh = 2290;
    m.totals.Wh = 29.6;
    m.socPct = socPct(2500, 100, m.totals.mAh);
    m.hoursLeft = hoursRemaining(2500, 100, m.totals.mAh, 0.61f);
    m.uptimeS = 3 * 3600 + 41 * 60 + 9;
    m.cellV = 3.48f;
    m.cellPct = liionPercent(3.48f);
    m.cellState = CellState::Low;
    screens::drawMain(frame, m);
  });

  shot("main_no_sensor", [] {
    UiModel m = baseModel();
    m.sensorOk = false;
    m.cellV = 0.0f;   // on USB, no cell
    m.cellState = CellState::Usb;
    m.totals = {};
    m.socPct = 100;
    m.hoursLeft = -1;
    m.uptimeS = 14;
    screens::drawMain(frame, m);
  });

  shot("main_no_battery", [] {
    UiModel m = baseModel();
    m.noBattery = true;
    m.sleepInS = 27 * 60 + 40;
    m.reading = {0.0f, 0.0f, 0.0f, 0};
    m.totals = {};
    m.socPct = 100;
    m.hoursLeft = -1;
    m.uptimeS = 2 * 60 + 20;
    screens::drawMain(frame, m);
    widgets::noBatteryBanner(frame, m.sleepInS, widgets::MAIN_BANNER_W);
  });

  shot("stats", [] { screens::drawStats(frame, baseModel()); });

  shot("stats_reset_confirm", [] {
    screens::drawStats(frame, baseModel());
    widgets::confirmReset(frame);
  });

  shot("main_toast", [] {
    screens::drawMain(frame, baseModel());
    widgets::toast(frame, "Backlight 100%");
  });

  shot("diagnostics", [] { screens::drawDiag(frame, baseModel()); });

  // Monitor cell: flat, about to sleep (as ui::draw shows the message).
  shot("cell_flat_sleeping", [] {
    UiModel m = baseModel();
    m.cellV = 3.29f;
    m.cellPct = 0;
    m.cellState = CellState::Flat;
    screens::drawMain(frame, m);
    widgets::messageBox(frame, 40, 80, col::BAD, "Monitor cell flat", "Saved. Charge, then switch off/on");
  });

  // Power-up: offer the saved session (drawn over Main, as ui::draw does).
  shot("resume_prompt", [] {
    UiModel m = baseModel();
    m.totals = {};
    m.uptimeS = 2;
    m.socPct = 100;
    m.hoursLeft = -1;
    screens::drawMain(frame, m);
    SessionTotals saved = baseModel().totals;
    widgets::resumePrompt(frame, saved.mAh, saved.elapsedS, 4, false);
  });
  shot("resume_prompt_after_flat_cell", [] {
    UiModel m = baseModel();
    m.totals = {};
    m.uptimeS = 1;
    screens::drawMain(frame, m);
    SessionTotals saved = baseModel().totals;
    widgets::resumePrompt(frame, saved.mAh, saved.elapsedS, 5, true);
  });

  // Menu: browsing, editing (draft differs from live) and the reset confirm.
  shot("menu_backlight", [] {
    Settings s = defaultSettings();
    screens::drawMenu(frame, s, s, menu::Backlight, false);
  });
  shot("menu_choosing_battery", [] {
    Settings live = defaultSettings();
    const char* names[] = {"LiFePO4 6A", "Bioenno 3A", "LiPo 2200", "Yuasa 7Ah"};
    const uint32_t caps[] = {6000, 3000, 2200, 7000};
    for (int i = 0; i < NUM_BATTERIES; i++) {
      snprintf(live.bat[i].name, BATTERY_NAME_LEN, "%s", names[i]);
      live.bat[i].capacityMah = caps[i];
    }
    Settings draft = live;
    menu::step(draft, menu::BatteryItem);
    screens::drawMenu(frame, live, draft, menu::BatteryItem, true);
  });
  shot("menu_editing_capacity", [] {
    Settings live = defaultSettings(), draft = live;
    menu::step(draft, menu::Capacity);
    screens::drawMenu(frame, live, draft, menu::Capacity, true);
  });
  shot("menu_reset_confirm", [] {
    Settings s = defaultSettings();
    screens::drawMenu(frame, s, s, menu::Reset, false);
    widgets::confirmReset(frame);
  });
  shot("menu_exit", [] {
    Settings s = defaultSettings();
    screens::drawMenu(frame, s, s, menu::Exit, false);
  });

  // Alarm overlays, drawn exactly as ui::draw does.
  auto alarmed = [](AlarmLevel lvl, float v, bool flash) {
    UiModel m = baseModel();
    m.reading = {v, 0.45f, v * 0.45f, 0};
    m.alarm = lvl;
    m.filteredV = v + 0.02f;
    m.flashOn = flash;
    m.socPct = lvl == AlarmLevel::Crit ? 3 : 9;
    m.hoursLeft = lvl == AlarmLevel::Crit ? 0.1f : 0.4f;
    return m;
  };
  shot("alarm_warning_main", [&] {
    UiModel m = alarmed(AlarmLevel::Warn, 12.35f, false);
    screens::drawMain(frame, m);
    widgets::alarmOverlay(frame, false, m.filteredV, m.flashOn, 0, 0, widgets::MAIN_BANNER_W);
  });
  shot("alarm_critical_main_flash_on", [&] {
    UiModel m = alarmed(AlarmLevel::Crit, 11.92f, true);
    screens::drawMain(frame, m);
    widgets::alarmOverlay(frame, true, m.filteredV, m.flashOn, 0, 0, widgets::MAIN_BANNER_W);
  });
  shot("alarm_critical_main_flash_off", [&] {
    UiModel m = alarmed(AlarmLevel::Crit, 11.92f, false);
    screens::drawMain(frame, m);
    widgets::alarmOverlay(frame, true, m.filteredV, m.flashOn, 0, 0, widgets::MAIN_BANNER_W);
  });
  shot("high_current_main", [&] {
    UiModel m = baseModel();
    m.reading = {12.71f, 10.62f, 12.71f * 10.62f, 0};
    m.highCurrent = HighCurrent::Peak;
    m.highCurrentA = 10.8f;
    screens::drawMain(frame, m);
    widgets::highCurrentBanner(frame, false, m.highCurrentA, widgets::MAIN_BANNER_W);
  });
  shot("high_current_continuous_stats", [&] {
    UiModel m = baseModel();
    m.reading = {12.78f, 8.31f, 12.78f * 8.31f, 0};
    m.highCurrent = HighCurrent::Continuous;
    m.highCurrentA = 8.4f;
    m.totals.peakA = 8.62f;
    screens::drawStats(frame, m);
    widgets::highCurrentBanner(frame, true, m.highCurrentA);
  });
  shot("alarm_warning_stats", [&] {
    UiModel m = alarmed(AlarmLevel::Warn, 12.35f, false);
    screens::drawStats(frame, m);
    widgets::alarmOverlay(frame, false, m.filteredV, m.flashOn);
  });

  static GraphHistory ssb, cw, low, empty;
  simulate(ssb, Op::Ssb, 31, 27 * 60);   // 12 s sensor dropout at 27 min
  simulate(cw, Op::Cw, 31);
  graphShot("graph_ssb_2min", ssb, 0);
  graphShot("graph_ssb_10min", ssb, 1);
  graphShot("graph_ssb_30min", ssb, 2);
  graphShot("graph_cw_2min", cw, 0);
  graphShot("graph_cw_30min", cw, 2);
  simulate(low, Op::Ssb, 31, 0, 12.55f);   // nearly flat: thresholds in range
  graphShot("graph_low_10min", low, 1);
  shot("graph_empty", [] {
    UiModel m = baseModel();
    m.graph = &empty.trace(0);
    m.graphMinutes = 2;
    m.sensorOk = false;
    screens::drawGraph(frame, m);
  });

  return 0;
}
