#define NOMINMAX
#define WIN32_LEAN_AND_MEAN

#include "../../Config/Config.h"
#include "../../Java.h"
#include "AcInternal.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <iomanip>
#include <numeric>
#include <sstream>


namespace Anticheat {

PotionGuess classifyPotionColor(int color) {
  PotionGuess g;
  if (color == 0) return g;
  struct Effect { int color; int amplifier; bool speed, jump; const char *name; };
  static const Effect kEffects[] = {
      {0x7CAFC6, 1, true, false, "speed"},
      {0x22FF4C, 4, false, true, "jump"},
      {0x7F8392, 0, false, false, "invis"},
      {0xCD5CAB, 1, false, false, "regen"},
      {0x2552A5, 0, false, false, "absorb"},
  };
  constexpr int n = (int)(sizeof(kEffects) / sizeof(kEffects[0]));
  int best = -1, bestDist = 1 << 30;
  for (int mask = 1; mask < (1 << n); ++mask) {
    float r = 0, gr = 0, b = 0, count = 0;
    for (int i = 0; i < n; ++i) {
      if (!(mask & (1 << i))) continue;
      const int c = kEffects[i].color;
      for (int k = 0; k <= kEffects[i].amplifier; ++k) {
        r += ((c >> 16) & 255) / 255.0f;
        gr += ((c >> 8) & 255) / 255.0f;
        b += (c & 255) / 255.0f;
        count += 1;
      }
    }
    const int cr = (int)(r / count * 255.0f), cg = (int)(gr / count * 255.0f), cb = (int)(b / count * 255.0f);
    const int dist = std::abs(cr - ((color >> 16) & 255)) + std::abs(cg - ((color >> 8) & 255)) +
                     std::abs(cb - (color & 255));
    if (dist < bestDist) {
      bestDist = dist;
      best = mask;
    }
  }
  if (best < 0 || bestDist > 6) {
    g.speed = g.jump = g.unknown = true;
    g.what = "unknown";
    return g;
  }
  static thread_local std::string names;
  names.clear();
  for (int i = 0; i < n; ++i) {
    if (!(best & (1 << i))) continue;
    g.speed = g.speed || kEffects[i].speed;
    g.jump = g.jump || kEffects[i].jump;
    names += std::string(names.empty() ? "" : "+") + kEffects[i].name;
  }
  g.what = names.c_str();
  return g;
}

namespace Checks {

static bool isSwordId(int id) {
  return id == 267 || id == 268 || id == 272 || id == 276 || id == 283;
}
static bool isPlaceableBlockId(int id) { return id > 0 && id < 256; }

static double wrapAngle180(double a) {
  while (a >= 180.0)
    a -= 360.0;
  while (a < -180.0)
    a += 360.0;
  return a;
}

static double relativeMoveYaw(double dx, double dz, float yaw) {
  double moveAngle = std::atan2(-dx, dz) * 180.0 / 3.14159265358979323846;
  return wrapAngle180(moveAngle - yaw);
}

static double stepSpeed(const PlayerData &p, size_t back) {
  const auto *a = p.sampleAgo(back);
  const auto *b = p.sampleAgo(back + 1);
  if (!a || !b) return 0.0;
  const double dx = a->x - b->x, dz = a->z - b->z;
  return std::sqrt(dx * dx + dz * dz);
}

static bool recentlyMovedByServer(const PlayerData &p, long ticks) {
  const long t = p.currentTick;
  return p.isRiding || t - p.lastHurtTick < ticks || t - p.lastTeleportTick < ticks;
}

static double speedFactor(const PlayerData &p) {
  return (p.potionSpeed || p.potionUnknown) ? 1.45 : 1.0;
}
static double jumpFactor(const PlayerData &p) {
  return (p.potionJump || p.potionUnknown) ? 1.5 : 1.0;
}

static bool skipSelf(const PlayerData &p) {
  return p.isLocalPlayer && !Config::isAnticheatCheckSelfEnabled();
}

class NoSlowCheck : public Check {
public:
  NoSlowCheck() : Check("NoSlow", "Full speed while using an item.") {}
  void onPlayerTick(PlayerData &p, JNIEnv *, jobject) override {
    if (!Config::isAnticheatNoSlowEnabled() || skipSelf(p))
      return;
    if (p.useItemStreak < 4 || recentlyMovedByServer(p, 20))
      return;
    double sum = 0.0;
    for (size_t b = 0; b < 3; ++b) {
      const auto *s = p.sampleAgo(b);
      if (!s || !p.sampleAgo(b + 1) || !s->onGround || !s->usingItem)
        return;
      sum += stepSpeed(p, b);
    }
    const double speed = sum / 3.0;
    const double limit = 0.19 * speedFactor(p);
    if (speed <= limit)
      return;
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(3) << "speed " << speed << " b/t (limit "
       << limit << ") using item " << p.useItemStreak << "t";
b    flag(p, this, ss.str(), 1.0);
  }
};

class AutoBlockCheck : public Check {
public:
  AutoBlockCheck()
      : Check("AutoBlock", "Confirmed hits while sword stays blocked") {}

  void onPlayerTick(PlayerData &p, JNIEnv *, jobject) override {
    if (p.pendingBlockHits.empty())
      return;
    const auto *newest = p.sampleAgo(0);
    if (!newest)
      return;
    auto pending = std::move(p.pendingBlockHits);
    p.pendingBlockHits.clear();
    for (const auto &hit : pending) {
      if (newest->ms < hit.atMs + kAfterMs) {
        if (newest->ms < hit.atMs + 1500)
          p.pendingBlockHits.push_back(hit);
        continue;
      }
      int before = 0, after = 0;
      bool held = true;
      for (const auto &s : p.history) {
        if (s.ms + kBeforeMs < hit.atMs || s.ms > hit.atMs + kAfterMs)
          continue;
        if (!s.usingItem || !isSwordId(s.heldItemId)) {
          held = false;
          break;
        }
        if (s.ms <= hit.atMs + kSlackMs) ++before;
        else ++after;
      }
      if (!held || before < 3 || after < 2) {
        abLog("confirmed hit rejected: name='%s' eid=%d reason=block-not-held "
              "held=%d before=%d after=%d",
              p.name.c_str(), p.entityId, (int)held, before, after);
        continue;
      }
      accept(p, hit);
    }
  }

  void onConfirmedAttack(PlayerData &p,
                         const ConfirmedAttack &attack) override {
    if (!Config::isAnticheatAutoBlockEnabled() || skipSelf(p))
      return;

    if (!attack.blockingKnown || !attack.blocking ||
        !attack.holdingSword ||
        (!attack.healthConfirmed && !attack.velocityConfirmed)) {
      abLog("confirmed hit rejected: name='%s' eid=%d known=%d blocking=%d "
            "sword=%d health=%d velocity=%d distance=%.2f",
            p.name.c_str(), p.entityId, (int)attack.blockingKnown,
            (int)attack.blocking, (int)attack.holdingSword,
            (int)attack.healthConfirmed, (int)attack.velocityConfirmed,
            attack.distance);
      return;
    }
    if (p.pendingBlockHits.size() < 16)
      p.pendingBlockHits.push_back({attack.atMs, attack.distance});
  }

private:
  static constexpr ULONGLONG kSlackMs = 30;
  static constexpr ULONGLONG kBeforeMs = 200;
  static constexpr ULONGLONG kAfterMs = 180;

  void accept(PlayerData &p, const PlayerData::PendingHit &hit) {
    constexpr std::uint64_t kEvidenceWindowMs = 1250;
    auto &hits = p.confirmedAutoBlockHits;
    hits.erase(std::remove_if(hits.begin(), hits.end(), [&](std::uint64_t h) {
                 return hit.atMs < h || hit.atMs - h > kEvidenceWindowMs;
               }),
               hits.end());
    hits.push_back(hit.atMs);

    abLog("confirmed hit accepted: name='%s' eid=%d count=%d distance=%.2f",
          p.name.c_str(), p.entityId, (int)hits.size(), hit.distance);

    if (hits.size() >= 2) {
      std::ostringstream ss;
      ss << "confirmed-hits:" << hits.size() << " distance:" << std::fixed
         << std::setprecision(2) << hit.distance;
      abLog("FLAG: name='%s' eid=%d confirmedHits=%d", p.name.c_str(),
            p.entityId, (int)hits.size());
      flag(p, this, ss.str(), 5.0);
      hits.clear();
    }
  }
};

class EagleCheck : public Check {
public:
  EagleCheck() : Check("Eagle", "LegitScaffold (mechanical sneak-bridge)") {}
  void onPlayerTick(PlayerData &p, JNIEnv *, jobject) override {
    if (!Config::isAnticheatEagleEnabled() || skipSelf(p))
      return;

    long tick = p.currentTick;
    bool released = p.wasSneaking && !p.isSneaking;
    bool started = !p.wasSneaking && p.isSneaking;

    if (!p.isLocalPlayer && (tick % 40) == 0) {
      mapLog("EagleState [%s]: tick=%ld isSneaking=%d wasSneaking=%d "
             "released=%d pitch=%.1f onGround=%d heldItem=%d "
             "isSwingInProgress=%d crouchHist=%d",
             p.name.c_str(), tick, (int)p.isSneaking, (int)p.wasSneaking,
             (int)released, p.rotPitch, (int)p.onGround, p.heldItemId,
             (int)p.isSwingInProgress, (int)p.crouchDurations.size());
    }
    if (!p.isLocalPlayer && started) {
      mapLog("EagleEdge [%s]: sneak STARTED tick=%ld", p.name.c_str(), tick);
    }

    auto &pending = p.eaglePending;
    if (pending.active && (released || tick >= pending.end + kAfter)) {
      judge(p, pending);
      pending.active = false;
    }
    if (!released)
      return;

    const long end = p.lastCrouchEndTick;
    const long start = p.lastCrouchStartTick;
    const int crouchDur = (int)(end - start);
    if (crouchDur < 1 || crouchDur > 2)
      return;  // only quick crouches are judged

    PlayerData::EaglePending e;
    e.active = true;
    e.start = start;
    e.end = end;
    e.dur = crouchDur;
    for (size_t i = 0; i < p.crouchDurations.size() && i < 5; i++) {
      int d = p.crouchDurations[i];
      if (d >= 1 && d <= 2) e.fastSamples++;
      e.hist += std::to_string(d) + (i == p.crouchDurations.size() - 1 || i == 4 ? "" : ",");
    }
    e.consistent = e.fastSamples >= 4;
    e.holdingBlock = isPlaceableBlockId(p.heldItemId);
    e.lookingDown = p.rotPitch >= 60.0f;
    // walking backwards over the last 5 ticks
    if (const auto *now = p.sampleAgo(0)) {
      if (const auto *then = p.sampleAgo(5)) {
        const double dx = now->x - then->x, dz = now->z - then->z;
        e.moved = std::sqrt(dx * dx + dz * dz);
        e.angle = relativeMoveYaw(dx, dz, now->yaw);
        e.backwards = e.moved > 0.15 && std::fabs(e.angle) > 120.0;
      }
    }
    pending = e;
  }

private:
  static constexpr long kBefore = 5, kAfter = 3;

  void judge(PlayerData &p, const PlayerData::EaglePending &e) {
    const long tick = p.currentTick;
    const bool swingTiming = p.lastSwingTick >= e.end - kBefore && p.lastSwingTick <= e.end + kAfter;
    const bool placed = p.lastPlaceTick >= e.start - kBefore && p.lastPlaceTick <= e.end + kAfter;
    const bool exempt = recentlyMovedByServer(p, 20);

    mapLog("EagleRelease [%s%s]: end=%ld dur=%d lookDown=%d block=%d "
           "swing=%d(lastSwing=%ld) consistent=%d(%d/5 hist=%s) "
           "backwards=%d(moved=%.2f angle=%.0f) placed=%d(lastPlace=%ld start=%ld) "
           "exempt=%d(hurt=%ld tp=%ld)",
           p.name.c_str(), p.isLocalPlayer ? " local" : "", e.end, e.dur, (int)e.lookingDown,
           (int)e.holdingBlock, (int)swingTiming, p.lastSwingTick, (int)e.consistent,
           e.fastSamples, e.hist.c_str(), (int)e.backwards, e.moved, e.angle, (int)placed,
           p.lastPlaceTick, e.start, (int)exempt, tick - p.lastHurtTick,
           tick - p.lastTeleportTick);

    auto &state = p.checks[name()];
    if (state.vl > 0) state.vl -= 0.01;

    if (!e.lookingDown || !e.holdingBlock || !e.backwards || !placed || exempt)
      return;
    if (!swingTiming || !e.consistent)
      return;

    state.vl += 1.0;
    if (state.vl >= 5.0) {
      long sinceLast = tick - p.lastEaglePatternTick;
      if (sinceLast >= 10) {
        std::ostringstream ss;
        ss << "Eagle Bridge (VL: " << (int)state.vl << ") | " << e.dur
           << "t crouch | Samples: " << e.fastSamples << "/5";
        mapLog("[Eagle FLAG] %s | %s", p.name.c_str(), ss.str().c_str());
        flag(p, this, ss.str(), 5.0);
        p.lastEaglePatternTick = tick;
        state.vl = 0; // reset local counter after firing
      }
    }
  }
};

class ScaffoldCheck : public Check {
public:
  ScaffoldCheck() : Check("Scaffold", "Illegal bridging speed/angle.") {}
  void onPlayerTick(PlayerData &p, JNIEnv *, jobject) override {
    if (!Config::isAnticheatScaffoldEnabled() || skipSelf(p))
      return;
    if (recentlyMovedByServer(p, 20) || p.history.size() < 21)
      return;
    if (!p.isSwingInProgress || !isPlaceableBlockId(p.heldItemId) ||
        p.rotPitch <= 50.0f)
      return;

    const long tick = p.currentTick;
    const auto *now = p.sampleAgo(0);
    const auto *four = p.sampleAgo(4);
    const auto *twenty = p.sampleAgo(20);
    const double speedF = speedFactor(p), jumpF = jumpFactor(p);
    const double pitchF = std::clamp((p.rotPitch - 50.0) / 40.0, 0.0, 1.0);

    const char *type = "";
    double base = 0.0;
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);

    // horizontal: average speed over 4 ticks, moving backwards
    {
      const double dx = now->x - four->x, dz = now->z - four->z;
      const double speed = std::sqrt(dx * dx + dz * dz) / 4.0;  // blocks per tick
      const double angle = relativeMoveYaw(dx, dz, now->yaw);
      const double limit = 0.25 * speedF;  // 5 blocks a second
      if (std::fabs(angle) > 165.0 && speed > limit && speed < 0.6 * speedF) {
        type = "horizontal";
        const double angF = std::clamp((std::fabs(angle) - 165.0) / 15.0, 0.0, 1.0);
        const double hF = std::clamp((speed - limit) / limit, 0.0, 1.0);
        base = 3.0 + (pitchF * 0.3 + angF * 0.3 + hF * 0.4) * 3.0;
        ss << "type:horizontal speed:" << speed * 20.0 << "b/s limit:" << limit * 20.0
           << " angle:" << angle;
      }
    }
    if (!*type && p.rotPitch > 70.0f) {
      const double climb = now->y - twenty->y;  // blocks in one second
      const double dx = now->x - twenty->x, dz = now->z - twenty->z;
      const double limit = 3.0 * jumpF;
      bool steady = true;
      int still = 0;  // ticks with no movement at all (a missing packet)
      for (size_t b = 0; b < 20 && steady; ++b) {
        const double dy = p.sampleAgo(b)->y - p.sampleAgo(b + 1)->y;
        if (dy < -0.001) steady = false;
        else if (dy < 0.001 && ++still > 3) steady = false;
      }
      if (climb > limit && steady && dx * dx + dz * dz < 1.0) {
        type = "tower";
        const double yF = std::clamp((climb - limit) / limit, 0.0, 1.0);
        base = 3.0 + (pitchF * 0.4 + yF * 0.6) * 3.0;
        ss << "type:tower climb:" << climb << "b/s limit:" << limit;
      }
    }

    if (!*type) {
      if (tick - p.lastScaffoldTime > 60)
        p.scaffoldConsecutive = 0;
      return;
    }
    int consec = 0;
    if (p.lastScaffoldType == type && (tick - p.lastScaffoldTime) < 40)
      consec = p.scaffoldConsecutive + 1;
    p.scaffoldConsecutive = consec;
    p.lastScaffoldType = type;
    p.lastScaffoldTime = tick;

    const double consecM = 1.0 + std::min(consec, 5) * 0.2;
    const double finalVL = std::min(2.0, base * consecM * 0.25);
    if (speedF > 1.0 || jumpF > 1.0) ss << " potion:" << (p.potionUnknown ? "unknown" : p.potionSpeed && p.potionJump ? "speed+jump" : p.potionSpeed ? "speed" : "jump");
    flag(p, this, ss.str(), finalVL);
  }
};

Check *makeNoSlow() { return new NoSlowCheck(); }
Check *makeAutoBlock() { return new AutoBlockCheck(); }
Check *makeEagle() { return new EagleCheck(); }
Check *makeScaffold() { return new ScaffoldCheck(); }

} // namespace Checks
} // namespace Anticheat
