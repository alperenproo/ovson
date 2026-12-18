#pragma once
#include "Logger.h"
#include <Windows.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace Perf {

constexpr ULONGLONG kReportMs = 30000;
constexpr int kMaxSites = 96;
constexpr double kSpikeUs = 30000.0;

struct Site {
  const char *name = nullptr;
  double totalUs = 0.0;
  double maxUs = 0.0;
  unsigned calls = 0;
};

struct State {
  Site sites[kMaxSites];
  int count = 0;
  double freqPerUs = 0.0;
  ULONGLONG windowStart = 0;
  unsigned frames = 0;
  double ovsonUs = 0.0;
  double ovsonMaxUs = 0.0;
  std::vector<std::string> summary;
};

inline State &state() {
  static State s;
  if (s.freqPerUs == 0.0) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    s.freqPerUs = (double)f.QuadPart / 1e6;
  }
  return s;
}

inline long long now() {
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return c.QuadPart;
}

inline double toUs(long long ticks) { return (double)ticks / state().freqPerUs; }

inline void record(const char *name, double us) {
  State &s = state();
  if (us >= kSpikeUs) {
    static ULONGLONG s_lastSpikeLog = 0;
    const ULONGLONG t = GetTickCount64();
    if (t - s_lastSpikeLog >= 250) {
      s_lastSpikeLog = t;
      Logger::info("[Perf] spike: %s took %.1f ms", name, us / 1000.0);
    }
  }
  for (int i = 0; i < s.count; ++i) {
    if (s.sites[i].name == name) {
      Site &site = s.sites[i];
      site.totalUs += us;
      if (us > site.maxUs) site.maxUs = us;
      site.calls++;
      return;
    }
  }
  if (s.count < kMaxSites) {
    Site &site = s.sites[s.count++];
    site.name = name;
    site.totalUs = us;
    site.maxUs = us;
    site.calls = 1;
  }
}

/** Measures the enclosing block. `name` must be a string literal. */
class Scope {
public:
  explicit Scope(const char *name) : m_name(name), m_start(now()) {}
  ~Scope() { record(m_name, toUs(now() - m_start)); }
  Scope(const Scope &) = delete;
  Scope &operator=(const Scope &) = delete;

private:
  const char *m_name;
  long long m_start;
};

/** Drops the current window and starts a new one (e.g. a setting changed,
 *  so the next report measures only the new state). */
inline void restartWindow(const char *reason) {
  State &s = state();
  for (int i = 0; i < s.count; ++i) {
    s.sites[i].totalUs = 0.0;
    s.sites[i].maxUs = 0.0;
    s.sites[i].calls = 0;
  }
  s.frames = 0;
  s.ovsonUs = 0.0;
  s.ovsonMaxUs = 0.0;
  s.windowStart = GetTickCount64();
  Logger::info("[Perf] new window: %s", reason);
}

/** Short summary lines (TechOverlay). Empty until the first report. */
inline const std::vector<std::string> &summary() { return state().summary; }

/** Call once per frame with the total time OVson spent in that frame. */
inline void endFrame(double ovsonFrameUs) {
  State &s = state();
  const ULONGLONG t = GetTickCount64();
  if (s.windowStart == 0) s.windowStart = t;
  s.frames++;
  s.ovsonUs += ovsonFrameUs;
  if (ovsonFrameUs > s.ovsonMaxUs) s.ovsonMaxUs = ovsonFrameUs;

  const ULONGLONG elapsed = t - s.windowStart;
  if (elapsed < kReportMs || s.frames == 0) return;

  const double seconds = elapsed / 1000.0;
  const double fps = s.frames / seconds;
  const double avgMs = s.ovsonUs / s.frames / 1000.0;
  const double frameMs = 1000.0 / (fps > 0.0 ? fps : 1.0);

  std::vector<Site *> order;
  for (int i = 0; i < s.count; ++i) order.push_back(&s.sites[i]);
  std::sort(order.begin(), order.end(),
            [](const Site *a, const Site *b) { return a->totalUs > b->totalUs; });

  char line[256];
  Logger::info("[Perf] %.0fs window: %.0f FPS (%.2f ms/frame); OVson %.3f ms/frame avg "
               "(%.1f%% of frame), worst frame %.2f ms",
               seconds, fps, frameMs, avgMs, frameMs > 0 ? avgMs / frameMs * 100.0 : 0.0,
               s.ovsonMaxUs / 1000.0);
  s.summary.clear();
  snprintf(line, sizeof(line), "\xC2\xA7" "7OVson: \xC2\xA7" "f%.2f ms/frame \xC2\xA7" "7(%.0f%%) worst %.1f ms",
           avgMs, frameMs > 0 ? avgMs / frameMs * 100.0 : 0.0, s.ovsonMaxUs / 1000.0);
  s.summary.push_back(line);

  const int shown = (std::min)((int)order.size(), 12);
  for (int i = 0; i < shown; ++i) {
    const Site &site = *order[i];
    const double perFrameMs = site.totalUs / s.frames / 1000.0;
    const double perCallUs = site.calls ? site.totalUs / site.calls : 0.0;
    Logger::info("[Perf]   %-40s %7.3f ms/frame  %8.1f us/call  max %7.2f ms  calls %u",
                 site.name, perFrameMs, perCallUs, site.maxUs / 1000.0, site.calls);
    if (i < 6) {
      snprintf(line, sizeof(line), "\xC2\xA7" "7%.28s \xC2\xA7" "f%.2f ms \xC2\xA7" "8max %.1f",
               site.name, perFrameMs, site.maxUs / 1000.0);
      s.summary.push_back(line);
    }
  }

  // next window
  for (int i = 0; i < s.count; ++i) {
    s.sites[i].totalUs = 0.0;
    s.sites[i].maxUs = 0.0;
    s.sites[i].calls = 0;
  }
  s.frames = 0;
  s.ovsonUs = 0.0;
  s.ovsonMaxUs = 0.0;
  s.windowStart = t;
}

}  // namespace Perf
