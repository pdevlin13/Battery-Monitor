#include "logger.h"

#include <LittleFS.h>
#include <esp_task_wdt.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "config.h"
#include "logfmt.h"

namespace {
constexpr float  FULL_FRACTION = 0.80f;   // delete oldest sessions above this
constexpr size_t LINES_PER_TICK = 8;      // dump: most lines sent per loop

bool     ok_ = false;
uint32_t id_ = 0;              // current session; 0 = none yet
uint32_t baseS_ = 0, startMs_ = 0, lastRowMs_ = 0;
LogAverager avg_;

char     buf_[2048];           // rows waiting to be written (~45 rows)
size_t   used_ = 0;
uint32_t dropped_ = 0;         // rows lost because the buffer filled during a dump

// Dump in progress
File     dumpFile_;
Print*   dumpOut_ = nullptr;
char     dumpName_[16];
char     line_[96];
size_t   lineLen_ = 0;
uint32_t sentBytes_ = 0, sentLines_ = 0;

void pathFor(uint32_t id, char* b, size_t n) {
  char name[16];
  logFileName(id, name, sizeof name);
  snprintf(b, n, "/%s", name);
}

// Calls f(id, size) for every session file. Opening each file is slow
// (about 35 ms), so feed the watchdog: with many sessions a scan takes seconds.
template <typename F>
void forEachLog(F f) {
  File root = LittleFS.open("/");
  if (!root) return;
  for (File e = root.openNextFile(); e; e = root.openNextFile()) {
    esp_task_wdt_reset();
    uint32_t id;
    if (!e.isDirectory() && parseLogFileName(e.name(), &id)) f(id, (size_t)e.size());
  }
}

// Delete the oldest sessions (never the current one) until under 80 % full.
void makeRoom() {
  while (LittleFS.usedBytes() > FULL_FRACTION * LittleFS.totalBytes()) {
    uint32_t oldest = 0;
    forEachLog([&](uint32_t id, size_t) {
      if (id != id_ && (!oldest || id < oldest)) oldest = id;
    });
    if (!oldest) return;   // only the current session left: keep writing
    char p[20];
    pathFor(oldest, p, sizeof p);
    LittleFS.remove(p);
    Serial.printf("log: flash 80%% full, deleted %s\n", p + 1);
  }
}

void appendRow(const char* row, size_t n) {
  if (used_ + n > sizeof buf_) {
    if (dumpFile_) { dropped_++; return; }   // can't write while dumping
    logger::flush();
  }
  memcpy(buf_ + used_, row, n);
  used_ += n;
}

void finishDump() {
  dumpFile_.close();
  dumpOut_->printf("# end %s %lu bytes %lu lines\n", dumpName_, (unsigned long)sentBytes_,
                   (unsigned long)sentLines_);
  dumpOut_ = nullptr;
}

// Whole lines only, and only as many as the serial buffer takes now.
void dumpTick() {
  for (size_t i = 0; i < LINES_PER_TICK; i++) {
    if (!lineLen_) {
      if (!dumpFile_.available()) { finishDump(); return; }
      lineLen_ = dumpFile_.readBytesUntil('\n', line_, sizeof line_ - 1);
      line_[lineLen_++] = '\n';
    }
    if (dumpOut_->availableForWrite() < (int)lineLen_) return;
    dumpOut_->write((const uint8_t*)line_, lineLen_);
    sentBytes_ += lineLen_;
    sentLines_++;
    lineLen_ = 0;
  }
}
}  // namespace

namespace logger {

bool begin() {
  ok_ = LittleFS.begin(true);   // formats the partition on first boot
  if (!ok_) Serial.println("log: LittleFS mount failed, logging off");
  return ok_;
}

bool ok() { return ok_; }

uint32_t lastFileId() {
  uint32_t last = 0;
  if (ok_) forEachLog([&](uint32_t id, size_t) { if (id > last) last = id; });
  return last;
}

void startSession(uint32_t id, uint32_t baseS, uint32_t startMs) {
  flush();   // rows of the session being left
  id_ = id;
  baseS_ = baseS;
  startMs_ = lastRowMs_ = startMs;
  float v, a, w;
  avg_.take(&v, &a, &w);
}

uint32_t sessionId() { return id_; }

uint32_t sessionSeconds(uint32_t now) { return baseS_ + (now - startMs_) / 1000; }

void add(float v, float a) { avg_.add(v, a); }

void tick(uint32_t now, double mAh, int alarm) {
  if (dumpFile_) dumpTick();
  if (!id_ || now - lastRowMs_ < LOG_INTERVAL_MS) return;
  if (now - lastRowMs_ > 10 * LOG_INTERVAL_MS) lastRowMs_ = now - LOG_INTERVAL_MS;  // after a stall
  lastRowMs_ += LOG_INTERVAL_MS;

  float v, a, w;
  bool have = avg_.take(&v, &a, &w);
  char row[80];
  size_t n = formatLogRow(row, sizeof row, sessionSeconds(lastRowMs_), have, v, a, w, mAh, alarm);
  if (n) appendRow(row, n);
}

void flush() {
  if (!ok_ || !id_ || !used_ || dumpFile_) return;
  makeRoom();
  char p[20];
  pathFor(id_, p, sizeof p);
  // Not LittleFS.exists(): in this core it opens the file to check and
  // logs an error when it isn't there yet.
  File f = LittleFS.open(p, FILE_APPEND);
  if (!f) {
    Serial.printf("log: can't open %s\n", p);
    return;
  }
  if (f.size() == 0) f.printf("%s\n", LOG_HEADER);
  size_t n = f.write((const uint8_t*)buf_, used_);
  f.close();
  if (n != used_) Serial.printf("log: write failed (%u of %u bytes): flash full?\n", n, used_);
  if (dropped_) {
    Serial.printf("log: %lu rows lost during a long dump\n", (unsigned long)dropped_);
    dropped_ = 0;
  }
  used_ = 0;
}

void list(Print& out) {
  if (!ok_) { out.println("# no log file system"); return; }
  flush();
  size_t total = LittleFS.totalBytes(), usedB = LittleFS.usedBytes();
  // One scan, then sort: directory order isn't session order, and a scan per
  // line took long enough with 24 sessions to trip the watchdog.
  std::vector<std::pair<uint32_t, size_t>> logs;
  forEachLog([&](uint32_t id, size_t size) { logs.emplace_back(id, size); });
  std::sort(logs.begin(), logs.end());
  out.printf("# logs: %u sessions, %u of %u bytes used (%u%%)\n", (unsigned)logs.size(), usedB,
             total, total ? (unsigned)(usedB * 100 / total) : 0);
  for (const auto& l : logs) {
    char name[16];
    logFileName(l.first, name, sizeof name);
    out.printf("%6lu  %-12s %8u%s\n", (unsigned long)l.first, name, l.second,
               l.first == id_ ? "  current" : "");
  }
  out.println("# end list");
}

void dump(uint32_t id, Print& out) {
  if (!ok_) { out.println("# no log file system"); return; }
  if (dumpFile_) { out.println("# busy: a dump is already running"); return; }
  flush();
  char p[20];
  pathFor(id, p, sizeof p);
  dumpFile_ = LittleFS.open(p, FILE_READ);
  if (!dumpFile_) { out.printf("# no session %lu\n", (unsigned long)id); return; }
  dumpFile_.setTimeout(0);   // never wait at the end of a partial last line
  logFileName(id, dumpName_, sizeof dumpName_);
  dumpOut_ = &out;
  lineLen_ = 0;
  sentBytes_ = sentLines_ = 0;
  out.printf("# begin %s %u bytes\n", dumpName_, (unsigned)dumpFile_.size());
}

void clearOld(Print& out) {
  if (!ok_) { out.println("# no log file system"); return; }
  if (dumpFile_) { out.println("# busy: a dump is running"); return; }
  flush();
  uint32_t ids[64];
  int n = 0, deleted = 0;
  do {   // collect, then delete: don't change the directory while walking it
    n = 0;
    forEachLog([&](uint32_t id, size_t) { if (id != id_ && n < 64) ids[n++] = id; });
    for (int i = 0; i < n; i++) {
      char p[20];
      pathFor(ids[i], p, sizeof p);
      if (LittleFS.remove(p)) deleted++;
      else { n = 0; break; }
    }
  } while (n == 64);
  out.printf("# cleared %d sessions; kept the current one\n", deleted);
}

bool dumping() { return (bool)dumpFile_; }

}  // namespace logger
