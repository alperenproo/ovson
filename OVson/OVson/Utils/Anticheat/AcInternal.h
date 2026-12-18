#pragma once
#include <Windows.h>
#include <cstdint>
#include <jni.h>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Anticheat {

struct PlayerData {
  std::string name;
  int entityId = 0;
  bool isLocalPlayer = false;
  bool isFlagged = false;
  long currentTick = 0;

  double posX = 0, posY = 0, posZ = 0;
  double lastPosX = 0, lastPosY = 0, lastPosZ = 0;
  bool havePos = false;
  float rotYaw = 0, rotPitch = 0;
  bool onGround = false;
  bool isBlocking = false;
  bool isUsingItem = false;
  bool isSwingInProgress = false;
  bool isSneaking = false;
  bool isSprinting = false;
  bool isRiding = false;
  int heldItemId = 0;
  int hurtTime = 0;

  bool wasBlocking = false;
  bool wasUsingItem = false;
  bool wasSwingInProgress = false;
  bool wasSneaking = false;

  long lastBlockStartMs = 0;
  long lastSwingMs = 0;

  long lastProcessedTick = -1;
  ULONGLONG lastProcessedMs = 0;

  struct TickSample {
    long tick = 0;
    ULONGLONG ms = 0;
    double x = 0, y = 0, z = 0;
    float yaw = 0, pitch = 0;
    bool onGround = false;
    bool usingItem = false;
    int heldItemId = 0;
  };
  std::vector<TickSample> history;
  static constexpr size_t kHistory = 40;
  void pushSample(const TickSample &s) {
    history.push_back(s);
    if (history.size() > kHistory)
      history.erase(history.begin());
  }
  const TickSample *sampleAgo(size_t back) const {
    return back < history.size() ? &history[history.size() - 1 - back] : nullptr;
  }

  int potionColor = 0;
  bool potionSpeed = false, potionJump = false, potionUnknown = false;
  long lastHurtTick = -100000;
  long lastTeleportTick = -100000;
  int useItemStreak = 0;

  bool airBelowValid = false;
  int airBelowX = 0, airBelowY = 0, airBelowZ = 0;
  long airBelowTick = 0;
  long lastPlaceTick = -100000;

  int lastSwingInt = -1;
  bool lastSwingAny = false;

  struct EaglePending {
    bool active = false;
    long start = 0, end = 0;
    int dur = 0;
    bool backwards = false, lookingDown = false, holdingBlock = false, consistent = false;
    int fastSamples = 0;
    double moved = 0.0, angle = 0.0;
    std::string hist;
  };
  EaglePending eaglePending;

  struct PendingHit {
    ULONGLONG atMs;
    double distance;
  };
  std::vector<PendingHit> pendingBlockHits;

  struct Swing {
    long ms;
    bool wasBlockingBefore;
    int afterTrack;
  };
  std::vector<Swing> swings;
  long lastSwingDetectedMs = 0;

  long lastCrouchStartTick = 0;
  long lastCrouchEndTick = 0;
  long lastSwingTick = 0;
  long lastEaglePatternTick = 0;
  long lastOnGroundTick = 0;
  std::vector<int> crouchDurations;

  int useItemTime = 0;
  double autoBlockVL = 0;
  int autoBlockConsecutive = 0;
  std::vector<std::uint64_t> confirmedAutoBlockHits;

  int scaffoldConsecutive = 0;
  std::string lastScaffoldType;
  long lastScaffoldTime = 0;

  struct CheckState {
    double vl = 0;
    ULONGLONG lastAlertMs = 0;
    ULONGLONG lastFlagMs = 0;
  };
  std::unordered_map<std::string, CheckState> checks;
};

class Check {
public:
  Check(const char *name, const char *desc) : m_name(name), m_desc(desc) {}
  virtual ~Check() = default;
  virtual void onPlayerTick(PlayerData &p, JNIEnv *env, jobject entity) = 0;
  struct ConfirmedAttack {
    std::uint64_t atMs = 0;
    double distance = 0.0;
    bool blockingKnown = false;
    bool blocking = false;
    bool holdingSword = false;
    bool healthConfirmed = false;
    bool velocityConfirmed = false;
  };
  virtual void onConfirmedAttack(PlayerData &, const ConfirmedAttack &) {}
  const char *name() const { return m_name; }
  const char *desc() const { return m_desc; }

private:
  const char *m_name;
  const char *m_desc;
};

namespace Checks {
Check *makeNoSlow();
Check *makeAutoBlock();
Check *makeEagle();
Check *makeScaffold();
} // namespace Checks

void flag(PlayerData &p, Check *check, const std::string &info, double vl);

struct PotionGuess {
  bool speed = false, jump = false, unknown = false;
  const char *what = "none";
};
PotionGuess classifyPotionColor(int color);
void tickFromRenderThread();
void debugLog(const char *fmt, ...);
void abLog(const char *fmt, ...);
void mapLog(const char *fmt, ...);

} // namespace Anticheat
