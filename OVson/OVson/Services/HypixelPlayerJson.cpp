#include "HypixelPlayerJson.h"

#include <cmath>

namespace HypixelJson {

const Json::Value *playerObject(const Json::Value *root) {
  if (const Json::Value *p = Json::object(Json::member(root, "player"))) return p;
  return Json::object(Json::find(root, "player"));
}

bool readIdentity(const Json::Value *player, Hypixel::PlayerStats &ps) {
  if (!Json::getString(player, "displayname", ps.displayName) || ps.displayName.empty())
    return false;
  Json::getString(player, "prefix", ps.prefix);
  Json::getString(player, "rank", ps.rank);
  Json::getString(player, "monthlyPackageRank", ps.monthlyPackageRank);
  Json::getString(player, "newPackageRank", ps.newPackageRank);
  Json::getString(player, "packageRank", ps.packageRank);
  Json::getString(player, "rankPlusColor", ps.rankPlusColor);
  return true;
}

void readNetwork(const Json::Value *player, const Json::Value *root, Hypixel::PlayerStats &ps) {
  double exp = 0.0, level = 0.0;
  const bool hasExp = Json::getDouble(player, "networkExp", exp) ||
                      Json::getDouble(player, "network_exp", exp);
  const bool hasLevel = Json::getDouble(player, "networkLevel", level) ||
                        Json::getDouble(player, "network_level", level);

  int achievementPoints = 0;
  if (Json::getInt(player, "achievementPoints", achievementPoints) ||
      Json::getInt(player, "achievement_points", achievementPoints))
    ps.achievementPoints = achievementPoints;
  long long karma = 0;
  if (Json::getInt64(player, "karma", karma)) ps.karma = karma;

  if (hasExp) {
    ps.networkLevelExact = Hypixel::calculateExactNetworkLevel(exp);
    ps.networkLevel = Hypixel::calculateNetworkLevel(exp);
  } else if (hasLevel && level > 0.0) {
    ps.networkLevelExact = level;
    ps.networkLevel = (int)std::floor(level);
  } else if (Json::findDouble(root, "networkExp", exp) || Json::findDouble(root, "network_exp", exp)) {
    ps.networkLevelExact = Hypixel::calculateExactNetworkLevel(exp);
    ps.networkLevel = Hypixel::calculateNetworkLevel(exp);
  } else if (Json::findDouble(root, "networkLevel", level) && level > 0.0) {
    ps.networkLevelExact = level;
    ps.networkLevel = (int)std::floor(level);
  } else {
    ps.networkLevelExact = 1.0;
    ps.networkLevel = 1;
  }
}

const Json::Value *bedwarsObject(const Json::Value *player, const Json::Value *root) {
  const Json::Value *stats = Json::object(Json::member(player, "stats"));
  if (!stats) stats = Json::object(Json::find(root, "stats"));
  if (!stats) return nullptr;
  if (const Json::Value *bw = Json::object(Json::member(stats, "Bedwars"))) return bw;
  return Json::object(Json::find(stats, "Bedwars"));
}

static void cosmetic(const Json::Value *bw, const char *primary, const char *fallback, std::string &out) {
  if (!Json::getString(bw, primary, out)) Json::getString(bw, fallback, out);
}

void readBedwars(const Json::Value *bw, const Json::Value *root, Hypixel::PlayerStats &ps) {
  if (!bw) return;
  Json::getInt(bw, "final_kills_bedwars", ps.bedwarsFinalKills);
  Json::getInt(bw, "final_deaths_bedwars", ps.bedwarsFinalDeaths);
  Json::getInt(bw, "kills_bedwars", ps.bedwarsKills);
  Json::getInt(bw, "deaths_bedwars", ps.bedwarsDeaths);
  Json::getInt(bw, "beds_broken_bedwars", ps.bedwarsBedsBroken);
  Json::getInt(bw, "beds_lost_bedwars", ps.bedwarsBedsLost);
  Json::getInt(bw, "wins_bedwars", ps.bedwarsWins);
  Json::getInt(bw, "losses_bedwars", ps.bedwarsLosses);

  static const char *const kModeKeys[Hypixel::kBedwarsModes] = {
      "eight_one_", "eight_two_", "four_three_", "four_four_", "two_four_"};
  for (int i = 0; i < Hypixel::kBedwarsModes; ++i) {
    const std::string mode = kModeKeys[i];
    Hypixel::BedwarsModeStats &m = ps.bedwarsModes[i];
    const bool fk = Json::getInt(bw, (mode + "final_kills_bedwars").c_str(), m.finalKills);
    const bool fd = Json::getInt(bw, (mode + "final_deaths_bedwars").c_str(), m.finalDeaths);
    const bool w = Json::getInt(bw, (mode + "wins_bedwars").c_str(), m.wins);
    const bool l = Json::getInt(bw, (mode + "losses_bedwars").c_str(), m.losses);
    if (fk || fd || w || l) ps.hasBedwarsModes = true;
  }

  Json::getInt(bw, "winstreak", ps.winstreak);  // absent when the player hides it

  Json::getString(bw, "active_prestige_scheme", ps.activePrestigeScheme);
  Json::getString(bw, "active_prestige_bracket", ps.activePrestigeBracket);
  cosmetic(bw, "active_star", "activeStar", ps.activeStar);

  Json::getInt(bw, "iron_resources_collected_bedwars", ps.ironCollected);
  Json::getInt(bw, "gold_resources_collected_bedwars", ps.goldCollected);
  Json::getInt(bw, "diamond_resources_collected_bedwars", ps.diamondCollected);
  Json::getInt(bw, "emerald_resources_collected_bedwars", ps.emeraldCollected);
  Json::getInt(bw, "resources_collected_bedwars", ps.resourcesCollected);
  if (ps.resourcesCollected == 0)
    ps.resourcesCollected = ps.ironCollected + ps.goldCollected + ps.diamondCollected + ps.emeraldCollected;

  if (const Json::Value *slumber = Json::object(Json::member(bw, "slumber"))) {
    if (!Json::findInt(slumber, "tickets", ps.slumberTickets))
      Json::findInt(slumber, "total_tickets_earned", ps.slumberTickets);
  }
  if (ps.slumberTickets == 0) Json::getInt(bw, "slumber_tickets", ps.slumberTickets);
  if (ps.slumberTickets == 0) Json::findInt(root, "bedwars_slumber_ticket_master", ps.slumberTickets);

  cosmetic(bw, "activeKillEffect", "active_kill_effect", ps.activeKillEffect);
  cosmetic(bw, "activeDeathCry", "active_death_cry", ps.activeDeathCry);
  cosmetic(bw, "activeVictoryDance", "active_victory_dance", ps.activeVictoryDance);
  cosmetic(bw, "activeProjectileTrail", "active_projectile_trail", ps.activeProjectileTrail);
  cosmetic(bw, "activeIslandTopper", "active_island_topper", ps.activeIslandTopper);
  cosmetic(bw, "activeGlyph", "active_glyph", ps.activeGlyph);
  cosmetic(bw, "activeBedDestroy", "active_bed_destroy", ps.activeBedDestroy);

  Json::getString(bw, "favourites_2", ps.quickBuy);
  Json::getString(bw, "favorite_slots", ps.favoriteSlots);
}

}  // namespace HypixelJson
