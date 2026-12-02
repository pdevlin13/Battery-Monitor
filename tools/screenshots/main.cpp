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
  m.socPct = socPct(2500, 100, m.totals.mAh);
  m.hoursLeft = hoursRemaining(2500, 100, m.totals.mAh, 0.66f);
  m.uptimeS = 47 * 60 + 12;
  m.cellV = 3.92f;
  return m;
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
    screens::drawMain(frame, m);
  });

  shot("main_no_sensor", [] {
    UiModel m = baseModel();
    m.sensorOk = false;
    m.cellV = 0.0f;   // on USB, no cell
    m.totals = {};
    m.socPct = 100;
    m.hoursLeft = -1;
    m.uptimeS = 14;
    screens::drawMain(frame, m);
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

  return 0;
}
