#pragma once
#include <string>

namespace Logic {
class SessionTracker {
public:
  static void handleChat(const std::string &chat);
  static void tick();
};
} // namespace Logic
