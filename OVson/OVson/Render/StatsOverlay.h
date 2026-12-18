#pragma once
#include <cstdint>
#include <string>
#include <vector>

typedef unsigned int GLuint;

class StatsOverlay {
public:
  static void init();
  static void render(void *hdc);
  static void shutdown();
  static void setEnabled(bool enabled);
  static bool isEnabled();

private:
  static bool s_initialized;
  static bool s_enabled;
  static bool s_lastInsertState;

  static GLuint s_displayList;
  static bool s_dirty;
  static int s_lastStatsCount;
};
