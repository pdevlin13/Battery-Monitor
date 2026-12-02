#pragma once
// Session logs in LittleFS: one CSV file per session (format in logfmt.h),
// a row every 10 s, written out with the 60 s session save so the flash
// isn't touched every 10 s. When the file system passes 80 % full the
// oldest sessions are deleted.
//
// Serial export: list, dump <n>, clear. A dump is sent a line at a time from
// the main loop, so measuring and counting carry on while it runs. Between
// "# begin" and "# end" every CSV line is whole; other messages may appear
// between lines and tools/download.py skips them.

#include <Arduino.h>

namespace logger {

bool begin();                  // mount (formats on first use); false = no logging
bool ok();

// Highest session number found in the files, or 0.
uint32_t lastFileId();

// Start writing rows to session `id`. baseS: seconds already in the session
// (Resume), startMs: millis() the session clock counts from.
void startSession(uint32_t id, uint32_t baseS, uint32_t startMs);
uint32_t sessionId();          // 0 = none started yet
uint32_t sessionSeconds(uint32_t now);

void add(float v, float a);    // every reading, for the 10 s averages
// Makes a row every 10 s and sends the next lines of a dump in progress.
void tick(uint32_t now, double mAh, int alarm);
void flush();                  // write buffered rows to flash

// Serial commands
void list(Print& out);
void dump(uint32_t id, Print& out);
void clearOld(Print& out);     // delete every session but the current one
bool dumping();

}  // namespace logger
