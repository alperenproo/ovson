#include "Hypixel.h"
#include "../Config/Config.h"
#include "../Net/Http.h"
#include "../Utils/Logger.h"
#include "HypixelPlayerJson.h"
#include <string>

std::optional<std::string> Hypixel::getUuidByName(const std::string &name) {
  return getUuidByName(name, nullptr);
}

std::optional<std::string> Hypixel::getUuidByName(const std::string &name, std::string *outExactName) {
  std::string body;
  std::string url = "https://api.mojang.com/users/profiles/minecraft/" + name;

  if (!Http::get(url, body))
    return std::nullopt;

  const auto doc = Json::parse(body);
  std::string id;
  if (!Json::getString(Json::root(doc), "id", id))
    return std::nullopt;

  if (outExactName) {
    Json::getString(Json::root(doc), "name", *outExactName);
  }

  return id;
}

std::optional<Hypixel::PlayerStats>
Hypixel::getPlayerStats(const std::string &apiKey, const std::string &uuid) {
  std::string body;
  std::string url = "https://api.hypixel.net/player?uuid=" + uuid;

  if (!Http::get(url, body, "API-Key", apiKey))
    return std::nullopt;

  const auto doc = Json::parse(body);
  const Json::Value *root = Json::root(doc);
  bool success = false;
  if (!Json::getBool(root, "success", success) || !success)
    return std::nullopt;

  const Json::Value *player = HypixelJson::playerObject(root);
  if (!player)
    return std::nullopt;

  PlayerStats ps;
  ps.uuid = uuid;
  if (!HypixelJson::readIdentity(player, ps))
    return std::nullopt;
  ps.isFetched = true;

  HypixelJson::readNetwork(player, root, ps);

  int bwStar = 0;
  if (Json::getInt(Json::member(player, "achievements"), "bedwars_level", bwStar))
    ps.bedwarsStar = bwStar;

  HypixelJson::readBedwars(HypixelJson::bedwarsObject(player, root), root, ps);
  return ps;
}
