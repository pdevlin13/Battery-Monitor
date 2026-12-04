#pragma once
// Internal to ui/: one function per screen, each drawing the whole frame.

#include <TFT_eSPI.h>

#include "ui.h"

namespace screens {
void drawMain(TFT_eSprite& s, const UiModel& m);
void drawGraph(TFT_eSprite& s, const UiModel& m);
void drawStats(TFT_eSprite& s, const UiModel& m);
void drawDiag(TFT_eSprite& s, const UiModel& m);
// live: settings in use; draft: the value being edited (shown when editing).
void drawMenu(TFT_eSprite& s, const Settings& live, const Settings& draft, int item,
              bool editing);
void drawTestPattern(TFT_eSPI& tft);
}  // namespace screens
