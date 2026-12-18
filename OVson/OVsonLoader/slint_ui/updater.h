#pragma once
#include <string>

namespace Updater {
extern const char *kBuildVersion;

extern const char *kRepoOwner;
extern const char *kRepoName;
extern const char *kAssetName;

enum class State {
  Idle,
  Checking,
  UpToDate,
  UpdateAvailable,
  Downloading,
  Ready,
  Failed
};

struct Info {
  std::string remoteVersion;
  std::string downloadUrl;
  std::string sha256Url;
  std::string releaseNotes;
  long long sizeBytes = 0;
};

void startCheck();
State currentState();
Info info();
int downloadPct();
std::string lastError();
void startDownload();

bool installAndRelaunch(bool relaunch = true);

void onStartup(bool postUpdate);
void markStartedOk();
bool lastUpdateRolledBack();
std::string rolledBackVersion();

void shutdown();

} // namespace Updater
