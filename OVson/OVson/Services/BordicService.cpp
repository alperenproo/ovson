#include "BordicService.h"

#include "../Net/Http.h"
#include "HypixelPlayerJson.h"

#include <Windows.h>
#include <atomic>

namespace BordicService {

namespace {

constexpr ULONGLONG kRateLimitPauseMs = 15000;

thread_local LastError t_lastError = LastError::None;
std::atomic<ULONGLONG> s_pausedUntil{0};

bool isMojangUuid(const std::string &uuid) {
  if (uuid.size() == 36) return uuid[14] == '4';
  return uuid.size() == 32 && uuid[12] == '4';
}

std::nullopt_t fail(LastError e) {
  t_lastError = e;
  return std::nullopt;
}

}  // namespace

LastError lastError() { return t_lastError; }

std::optional<Hypixel::PlayerStats> getPlayerStats(const std::string &uuid) {
  t_lastError = LastError::None;
  if (!isMojangUuid(uuid)) return fail(LastError::NoPlayerData);
  const ULONGLONG start = GetTickCount64();
  if (start < s_pausedUntil.load()) return fail(LastError::RateLimited);

  std::string body;
  DWORD status = 0;
  const std::string url = "https://api.bordic.xyz/v3/cache/hypixel?uuid=" + uuid;
  const bool ok = Http::get(url, body, "", "", "", &status);
  if (!ok) {
    if (status == 429) {
      s_pausedUntil.store(GetTickCount64() + kRateLimitPauseMs);
      return fail(LastError::RateLimited);
    }
    return fail(status == 404 ? LastError::NoPlayerData : LastError::HttpFailure);
  }

  const auto doc = Json::parse(body);
  const Json::Value *root = Json::root(doc);
  const Json::Value *player = HypixelJson::playerObject(root);
  Hypixel::PlayerStats ps;
  ps.uuid = uuid;
  if (!player || !HypixelJson::readIdentity(player, ps)) return fail(LastError::NoPlayerData);
  ps.isFetched = true;

  HypixelJson::readNetwork(player, root, ps);
  Json::getInt(Json::member(player, "achievements"), "bedwars_level", ps.bedwarsStar);
  HypixelJson::readBedwars(HypixelJson::bedwarsObject(player, root), root, ps);
  return ps;
}

}  // namespace BordicService
