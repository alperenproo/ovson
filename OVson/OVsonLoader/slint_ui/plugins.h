#pragma once
#include <string>
#include <vector>

namespace Plugins {

struct Plugin {
  std::wstring file;      // file name in the plugins folder
  std::string name;       // plugin name ("" until it was loaded once)
  std::string version;
  std::string author;
  bool enabled = true;
  bool loaded = false;    // the last load found it
  std::string problem;    // first error of the last load, if any
};

std::wstring folder();
std::vector<Plugin> scan();
bool setEnabled(const std::string &name, bool enabled);
bool addJar(const std::wstring &path, std::wstring *error);

} // namespace Plugins
