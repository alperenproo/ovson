#include "Commands.h"
#include "../Utils/ThreadTracker.h"
#include "../Utils/Json.h"
#include "../Config/Config.h"
#include "../Config/StatColors.h"
#include "../Java.h"
#include "../Logic/StatsTracker.h"
#include "../Logic/StatsTracker.internal.h"
#include "../ClickGUI/ClickGUI.h"
#include "../Services/KeylessStats.h"
#include "../Services/AuroraService.h"
#include "../Services/Hypixel.h"
#include "../Services/SeraphService.h"
#include "../Services/KhadowService.h"
#include "../Services/UrchinService.h"
#include "../Utils/BedwarsPrestiges.h"
#include "../Utils/LobbyDebug.h"
#include "../Utils/Logger.h"
#include "../Utils/ReplaySpammer.h"
#include "../Utils/SafeGuard.h"
#include "ChatSDK.h"
#include "ChatAPI_Bridge.h"
#include "../Render/RenderHook.h"
#include "../Services/IrcService.h"
#include <algorithm>
#include <iomanip>
#include <jni.h>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>
#include "../Net/Http.h"

static std::string escapeJson(const std::string &str) {
  return Json::escape(str);
}

CommandRegistry &CommandRegistry::instance() {
  static CommandRegistry inst;
  return inst;
}

void CommandRegistry::registerCommand(const std::string &name,
                                      CommandHandler handler) {
  nameToHandler[name] = std::move(handler);
}

bool CommandRegistry::tryDispatch(const std::string &message) {
  const std::string &prefix = Config::getCommandPrefix();
  if (message.empty() || message.substr(0, prefix.length()) != prefix)
    return false;
  if (message.length() >= prefix.length() * 2 &&
      message.substr(prefix.length(), prefix.length()) == prefix)
    return false;
  std::string rest = message.substr(prefix.length());
  std::istringstream iss(rest);
  std::string cmd;
  iss >> cmd;
  std::string args;
  std::getline(iss, args);
  if (!args.empty() && args[0] == ' ')
    args.erase(0, 1);

  auto it = nameToHandler.find(cmd);
  if (it == nameToHandler.end()) {
    return false;
  }
  try {
    it->second(args);
  } catch (...) {
    Logger::error("Command threw: %s", cmd.c_str());
  }
  return true;
}

static std::string lowerCase(std::string s) {
  for (char &c : s)
    c = (char)tolower((unsigned char)c);
  return s;
}

static const std::vector<std::string> kModeNames = {"1s", "2s", "3s", "4s", "4v4"};

static std::vector<std::string> argumentOptions(const std::string &cmd, std::vector<std::string> before,
                                                const std::vector<std::string> &players) {
  static const std::unordered_map<std::string, std::vector<std::string>> kFirst = {
      {"api", {"new"}},
      {"mode", {"bedwars", "skywars", "duels"}},
      {"lobbydebug", {"open"}},
      {"ovmode", {"gui", "chat", "invisible"}},
      {"tab", {"on", "off", "display", "sort", "order"}},
      {"debugging", {"on", "off"}},
      {"clickgui", {"on", "off"}},
      {"tech", {"on", "off"}},
      {"commands", {"on", "off"}},
      {"teamreport", {"pc", "ac", "shout"}},
      {"numdenicker", {"fk"}},
      {"ac", {"on", "off", "toggle", "noslow", "autoblock", "eagle", "scaffold", "vl", "cooldown", "status"}},
      {"irc", {"help", "list", "status", "refresh", "reconnect", "toggle", "sync", "ranks", "server"}},
  };
  static const std::vector<std::string> kPlayerCommands = {
      "stats", "general", "urchin", "seraph", "dfkdr", "wfkdr", "mfkdr", "monthlyfkdr", "msg", "w", "tell"};

  if (!before.empty() && before[0] == "-s" && (cmd == "stats" || cmd == "general"))
    before.erase(before.begin());
  if (before.empty()) {
    if (std::find(kPlayerCommands.begin(), kPlayerCommands.end(), cmd) != kPlayerCommands.end())
      return players;
    auto it = kFirst.find(cmd);
    return it != kFirst.end() ? it->second : std::vector<std::string>{};
  }
  if (before.size() != 1)
    return {};
  const std::string &first = before[0];
  if (cmd == "stats")
    return kModeNames;
  if (cmd == "tab") {
    if (first == "display") return {"star", "lvl", "fk", "fkdr", "wins", "wlr", "ws"};
    if (first == "sort") return {"star", "fk", "fkdr", "wins", "wlr", "ws", "team"};
    if (first == "order") return {"asc", "desc"};
  }
  if (cmd == "ac" && (first == "noslow" || first == "autoblock" || first == "eagle" || first == "scaffold"))
    return {"on", "off"};
  if (cmd == "irc" && first == "status")
    return {"online", "offline"};
  return {};
}

std::vector<std::string> CommandRegistry::complete(const std::string &text,
                                                   const std::vector<std::string> &pluginCommands,
                                                   const std::vector<std::string> &players) const {
  const std::string &prefix = Config::getCommandPrefix();
  if (text.compare(0, prefix.size(), prefix) != 0)
    return {};

  const size_t space = text.rfind(' ');
  const bool isName = space == std::string::npos;
  const size_t wordStart = isName ? prefix.size() : space + 1;
  const std::string typed = lowerCase(text.substr(wordStart));

  std::vector<std::string> options;
  if (isName) {
    for (const auto &entry : nameToHandler)
      if (entry.first != "curentstate")
        options.push_back(entry.first);
    options.insert(options.end(), pluginCommands.begin(), pluginCommands.end());
  } else {
    std::istringstream words(text.substr(prefix.size(), space - prefix.size()));
    std::string cmd, word;
    words >> cmd;
    std::vector<std::string> before;
    while (words >> word)
      before.push_back(lowerCase(word));
    const std::string lowerCmd = lowerCase(cmd);
    if (!has(cmd) && std::find(pluginCommands.begin(), pluginCommands.end(), lowerCmd) != pluginCommands.end())
      options = players;
    else
      options = argumentOptions(cmd, before, players);
  }

  std::vector<std::string> result;
  for (const std::string &option : options)
    if (lowerCase(option).compare(0, typed.size(), typed) == 0)
      result.push_back(text.substr(0, wordStart) + option);
  std::sort(result.begin(), result.end(),
            [](const std::string &a, const std::string &b) { return lowerCase(a) < lowerCase(b); });
  result.erase(std::unique(result.begin(), result.end()), result.end());
  return result;
}

void CommandRegistry::forEachCommand(
    const std::function<void(const std::string &)> &visitor) {
  for (std::unordered_map<std::string, CommandHandler>::const_iterator it =
           nameToHandler.begin();
       it != nameToHandler.end(); ++it) {
    visitor(it->first);
  }
}

namespace {
void cmd_echo(const std::string &args) { ChatSDK::showPrefixed(args); }

void cmd_help(const std::string &args) {
  (void)args;
  std::string list;
  CommandRegistry::instance().forEachCommand([&](const std::string &name) {
    if (!list.empty())
      list += ", ";
    list += Config::getCommandPrefix() + name;
  });
  if (list.empty())
    list = "(no commands)";
  ChatSDK::showPrefixed(std::string("§7Commands: §f") + list);
  ChatAPIBridge::printPluginCommands();
}

void cmd_api(const std::string &args) {
  std::string trimmed = args;
  while (!trimmed.empty() && trimmed.front() == ' ')
    trimmed.erase(trimmed.begin());
  while (!trimmed.empty() && trimmed.back() == ' ')
    trimmed.pop_back();
  if (trimmed.rfind("new ", 0) == 0) {
    std::string key = trimmed.substr(4);
    Config::setApiKey(key);
    ChatSDK::showPrefixed("API key updated.");
    return;
  }
  const std::string &key = Config::getApiKey();
  if (key.empty())
    ChatSDK::showPrefixed("No API key set. Use " + Config::getCommandPrefix() +
                          "api new <key>");
  else
    ChatSDK::showPrefixed(std::string("API KEY: §f") + key);
}

void cmd_mode(const std::string &args) {
  std::string a = args;
  while (!a.empty() && a.front() == ' ')
    a.erase(a.begin());
  if (a == "bedwars") {
    OVson::setMode(0);
    ChatSDK::showPrefixed("mode: bedwars");
    return;
  }
  if (a == "skywars") {
    OVson::setMode(1);
    ChatSDK::showPrefixed("mode: skywars");
    return;
  }
  if (a == "duels") {
    OVson::setMode(2);
    ChatSDK::showPrefixed("mode: duels");
    return;
  }
  ChatSDK::showPrefixed("usage: " + Config::getCommandPrefix() +
                        "mode bedwars|skywars|duels");
}

void cmd_currentstate(const std::string &args) {
  (void)args;
  std::string state = "lobby";
  if (OVson::isInReplay()) {
    state = "replay";
  } else if (OVson::isInHypixelGame()) {
    state = "game";
  } else if (OVson::isInPreGameLobby()) {
    state = "pre game lobby";
  } else {
    state = "lobby";
  }

  bool tabStats = Config::isTabEnabled();
  bool betterTab = Config::isBetterTabModeEnabled();

  OVson::LobbyDebug::dumpManualSnapshot(
      "cmd_currentstate", OVson::g_inHypixelGame, OVson::g_inPreGameLobby,
      OVson::g_inReplay, OVson::g_lobbyGraceTicks,
      OVson::g_explicitLobbySignal, OVson::g_initialized, OVson::g_localName,
      OVson::g_realUsername, OVson::g_localTeam);

  ChatSDK::showPrefixed("State: §e" + state +
                        " §f| Tab Stats: " + (tabStats ? "§aON" : "§cOFF") +
                        " §f| BetterTab: " + (betterTab ? "§aON" : "§cOFF"));
}

void cmd_lobbydebug(const std::string &args) {
  std::string a = args;
  while (!a.empty() && a.front() == ' ')
    a.erase(a.begin());
  while (!a.empty() && a.back() == ' ')
    a.pop_back();
  for (auto &c : a)
    c = (char)tolower((unsigned char)c);

  OVson::LobbyDebug::dumpManualSnapshot(
      "cmd_lobbydebug", OVson::g_inHypixelGame, OVson::g_inPreGameLobby,
      OVson::g_inReplay, OVson::g_lobbyGraceTicks,
      OVson::g_explicitLobbySignal, OVson::g_initialized, OVson::g_localName,
      OVson::g_realUsername, OVson::g_localTeam);

  std::string logPath = OVson::LobbyDebug::getLogPath();
  ChatSDK::showPrefixed("§aLobby detection debug snapshot dumped!");
  ChatSDK::showPrefixed("§7Log file: §f" + logPath);

  if (a == "open" || a == "folder" || a == "ac") {
    bool ok = OVson::LobbyDebug::openLogInExplorer();
    if (ok) {
      ChatSDK::showPrefixed("§aOpened log location in Windows Explorer.");
    } else {
      ChatSDK::showPrefixed("§cCould not open Explorer automatically.");
    }
  } else {
    ChatSDK::showPrefixed(
        "§7Tip: Type §e" + Config::getCommandPrefix() +
        "lobbydebug open §7to open the file in Explorer.");
  }
}


void cmd_ovmode(const std::string &args) {
  std::string a = args;
  while (!a.empty() && a.front() == ' ')
    a.erase(a.begin());
  while (!a.empty() && a.back() == ' ')
    a.pop_back();
  if (a == "gui") {
    Config::setOverlayMode("gui");
    ChatSDK::showPrefixed("§aOverlay mode: §fGUI");
    return;
  }
  if (a == "chat") {
    Config::setOverlayMode("chat");
    ChatSDK::showPrefixed("§aOverlay mode: §fChat");
    return;
  }
  if (a == "invisible") {
    Config::setOverlayMode("invisible");
    ChatSDK::showPrefixed("§aOverlay mode: §fInvisible");
    return;
  }
  ChatSDK::showPrefixed("§cusage: §f" + Config::getCommandPrefix() +
                        "ovmode gui|chat|invisible");
}

void cmd_noapikey(const std::string &args) {
  (void)args;
  bool current = Config::isKeylessModeEnabled();
  Config::setKeylessModeEnabled(!current);
  if (Config::isKeylessModeEnabled()) {
    ChatSDK::showPrefixed("§aKeyless Mode ENABLED.");
  } else {
    ChatSDK::showPrefixed("§cKeyless Mode DISABLED. Using API Key.");
  }
}

void cmd_tab(const std::string &args) {
  std::istringstream iss(args);
  std::string sub;
  iss >> sub;
  std::transform(sub.begin(), sub.end(), sub.begin(), ::tolower);

  if (sub == "on") {
    Config::setTabEnabled(true);
    ChatSDK::showPrefixed("§aTab Stats: §fEnabled");
    return;
  }
  if (sub == "off") {
    Config::setTabEnabled(false);
    ChatSDK::showPrefixed("§cTab Stats: §fDisabled");
    return;
  }

  std::string val;
  iss >> val;
  std::transform(val.begin(), val.end(), val.begin(), ::tolower);

  if (sub == "display") {
    if (val == "star" || val == "fk" || val == "fkdr" || val == "wins" ||
        val == "wlr" || val == "ws" || val == "lvl") {
      Config::setTabDisplayMode(val);
      ChatSDK::showPrefixed("§aTab Display set to: §f" + val);
    } else {
      ChatSDK::showPrefixed(
          "§cValid display metrics: §fstar, lvl, fk, fkdr, wins, wlr, ws");
    }
    return;
  }
  if (sub == "sort") {
    if (val == "star" || val == "fk" || val == "fkdr" || val == "wins" ||
        val == "wlr" || val == "ws" || val == "team") {
      Config::setSortMode(val);
      ChatSDK::showPrefixed("§aTab Sort set to: §f" + val);
    } else {
      ChatSDK::showPrefixed(
          "§cValid sort metrics: §fstar, fk, fkdr, wins, wlr, ws, team");
    }
    return;
  }
  if (sub == "order") {
    if (val == "asc" || val == "ascending") {
      Config::setTabSortDescending(false);
      ChatSDK::showPrefixed("§aSort Order: §fAscending");
    } else if (val == "desc" || val == "descending") {
      Config::setTabSortDescending(true);
      ChatSDK::showPrefixed("§aSort Order: §fDescending");
    } else {
      ChatSDK::showPrefixed("§cusage: §f" + Config::getCommandPrefix() +
                            "tab order asc|desc");
    }
    return;
  }

  ChatSDK::showPrefixed("§7Usage: §f" + Config::getCommandPrefix() +
                        "tab on|off§7, §f" + Config::getCommandPrefix() +
                        "tab display <metric>§7, "
                        "§f" +
                        Config::getCommandPrefix() + "tab sort <metric>§7, §f" +
                        Config::getCommandPrefix() + "tab order asc|desc");
}

void cmd_debugging(const std::string &args) {
  std::string a = args;
  while (!a.empty() && a.front() == ' ')
    a.erase(a.begin());
  while (!a.empty() && a.back() == ' ')
    a.pop_back();

  if (a == "on") {
    Config::setGlobalDebugEnabled(true);
    ChatSDK::showPrefixed("§aDebugging: §fEnabled");
    return;
  }
  if (a == "off") {
    Config::setGlobalDebugEnabled(false);
    ChatSDK::showPrefixed("§cDebugging: §fDisabled");
    return;
  }
  ChatSDK::showPrefixed("§cusage: §f" + Config::getCommandPrefix() +
                        "debugging on|off");
}

void cmd_localname(const std::string &args) {
    if (OVson::g_localName.empty()) {
        ChatSDK::showPrefixed("§cLocal name is currently EMPTY.");
    } else {
        ChatSDK::showPrefixed("§aLocal name is: §f" + OVson::g_localName);
    }
}

void cmd_nickcheck(const std::string &args) {
    (void)args;
    std::string realName = OVson::getRealLocalUsername();
    if (OVson::g_isNicked) {
        std::string nick = OVson::g_activeNick.empty() ? OVson::g_localName : OVson::g_activeNick;
        ChatSDK::showPrefixed("§a[NickCheck] §eNicked: §aYES §7| §eNick: §b" + nick + " §7| §eRealName: §f" + (realName.empty() ? OVson::g_localName : realName));
    } else {
        ChatSDK::showPrefixed("§a[NickCheck] §eNicked: §cNO §7| §eUsername: §f" + (realName.empty() ? OVson::g_localName : realName));
    }
}

void cmd_stats(const std::string &args) {
  std::string playerName = args;
  while (!playerName.empty() && playerName.front() == ' ')
    playerName.erase(playerName.begin());
  while (!playerName.empty() && playerName.back() == ' ')
    playerName.pop_back();

  bool silent = false;
  if (playerName.find("-s ") == 0) {
      silent = true;
      playerName = playerName.substr(3);
      while (!playerName.empty() && playerName.front() == ' ')
          playerName.erase(playerName.begin());
  }

  int mode = -1;
  bool badMode = false;
  const size_t space = playerName.find(' ');
  if (space != std::string::npos) {
    std::string modeName = lowerCase(playerName.substr(playerName.find_first_not_of(' ', space)));
    playerName.erase(space);
    auto it = std::find(kModeNames.begin(), kModeNames.end(), modeName);
    badMode = it == kModeNames.end();
    if (!badMode)
      mode = (int)(it - kModeNames.begin());
  }

  if (playerName.empty() || badMode) {
    ChatSDK::showPrefixed("§cusage: §f" + Config::getCommandPrefix() +
                          "stats [-s] <player> [1s|2s|3s|4s|4v4]");
    return;
  }

  std::string apiKey = Config::getApiKey();
  bool keyless = Config::isKeylessModeEnabled();
  if (apiKey.empty() && !keyless) {
    ChatSDK::showPrefixed("§cNo API key set and Keyless mode disabled. Use §f" +
                          Config::getCommandPrefix() + "api new <key>");
    return;
  }

  if (!silent) {
    ChatSDK::showPrefixed("§7Fetching stats for §f" + playerName + "§7...");
  }

  ThreadTracker::spawn("Commands.cpp:379", [playerName, apiKey, keyless, mode]() {
    SafeGuard::installSehTranslator();
    SafeGuard::run("Commands::statsLookup", [&]() {
      auto uuidOpt = Hypixel::getUuidByName(playerName);
      if (!uuidOpt.has_value()) {
        RenderHook::enqueueTask([playerName]() {
          ChatSDK::showPrefixed("§cPlayer not found: §f" + playerName);
        });
        return;
      }

      std::optional<Hypixel::PlayerStats> statsOpt;
      bool hasValidKey = (!apiKey.empty() && apiKey != "None");

      if (!keyless && hasValidKey) {
        statsOpt = Hypixel::getPlayerStats(apiKey, uuidOpt.value());
        if (!statsOpt) {
          statsOpt = KeylessStats::get(uuidOpt.value());
        }
      } else {
        statsOpt = KeylessStats::get(uuidOpt.value());
        if (!statsOpt && hasValidKey) {
          statsOpt = Hypixel::getPlayerStats(apiKey, uuidOpt.value());
        }
      }

      if (!statsOpt.has_value()) {
        RenderHook::enqueueTask([playerName]() {
          ChatSDK::showPrefixed("§cFailed to fetch stats for §f" + playerName);
        });
        return;
      }

      Hypixel::PlayerStats stats = statsOpt.value();
      std::string realName =
          stats.displayName.empty() ? playerName : stats.displayName;

      if (mode >= 0) {
        if (!stats.hasBedwarsModes && stats.bedwarsWins + stats.bedwarsLosses > 0) {
          RenderHook::enqueueTask([realName]() {
            ChatSDK::showPrefixed("§cNo stats per mode available for §f" + realName);
          });
          return;
        }
        const Hypixel::BedwarsModeStats &m = stats.bedwarsModes[mode];
        stats.bedwarsFinalKills = m.finalKills;
        stats.bedwarsFinalDeaths = m.finalDeaths;
        stats.bedwarsWins = m.wins;
        stats.bedwarsLosses = m.losses;
      }

      double fkdr =
          (stats.bedwarsFinalDeaths == 0)
              ? (double)stats.bedwarsFinalKills
              : (double)stats.bedwarsFinalKills / stats.bedwarsFinalDeaths;
      double wlr = (stats.bedwarsLosses == 0)
                       ? (double)stats.bedwarsWins
                       : (double)stats.bedwarsWins / stats.bedwarsLosses;

      auto colorFkdr = [](double val) -> std::string {
        if (val < 1.0)
          return "§7";
        if (val < 2.0)
          return "§f";
        if (val < 4.0)
          return "§6";
        if (val < 5.0)
          return "§b";
        if (val < 10.0)
          return "§d";
        return "§c";
      };

      auto colorWlr = [](double val) -> std::string {
        if (val < 1.0)
          return "§7";
        if (val < 2.0)
          return "§f";
        if (val < 4.0)
          return "§6";
        if (val < 5.0)
          return "§b";
        if (val < 10.0)
          return "§d";
        return "§c";
      };

      auto colorKills = [](int fk) -> std::string {
        if (fk < 1000)
          return "§7";
        if (fk < 2000)
          return "§f";
        if (fk < 4000)
          return "§6";
        if (fk < 5000)
          return "§b";
        if (fk < 10000)
          return "§d";
        return "§c";
      };

      auto colorWins = [](int w) -> std::string {
        if (w < 500)
          return "§7";
        if (w < 1000)
          return "§f";
        if (w < 2000)
          return "§6";
        if (w < 4000)
          return "§b";
        if (w < 5000)
          return "§d";
        return "§c";
      };

      std::ostringstream fkdrSs, wlrSs;
      fkdrSs << std::fixed << std::setprecision(2) << fkdr;
      wlrSs << std::fixed << std::setprecision(2) << wlr;

      std::string msg = ChatSDK::formatPrefix();
      msg += BedwarsStars::GetFormattedLevel(stats) + " ";

      auto getRankColor = [](const std::string &col) -> std::string {
        if (col == "RED")
          return "§c";
        if (col == "GOLD")
          return "§6";
        if (col == "GREEN")
          return "§a";
        if (col == "YELLOW")
          return "§e";
        if (col == "LIGHT_PURPLE")
          return "§d";
        if (col == "WHITE")
          return "§f";
        if (col == "BLUE")
          return "§9";
        if (col == "DARK_GREEN")
          return "§2";
        if (col == "DARK_RED")
          return "§4";
        if (col == "DARK_AQUA")
          return "§3";
        if (col == "DARK_PURPLE")
          return "§5";
        if (col == "DARK_GRAY")
          return "§8";
        if (col == "BLACK")
          return "§0";
        if (col == "DARK_BLUE")
          return "§1";
        return "§c"; // default plus color
      };

      std::string activeRank = stats.newPackageRank;
      if (activeRank.empty()) {
        activeRank = stats.packageRank;
      }

      std::string rankDisplay = "§7"; // default gray name
      if (!stats.prefix.empty()) {
        rankDisplay = stats.prefix + " ";
      } else if (!stats.rank.empty() && stats.rank != "NORMAL") {
        if (stats.rank == "ADMIN")
          rankDisplay = "§c[ADMIN] ";
        else if (stats.rank == "YOUTUBER")
          rankDisplay = "§c[§fYOUTUBE§c] ";
        else if (stats.rank == "MOD")
          rankDisplay = "§2[MOD] ";
        else if (stats.rank == "HELPER")
          rankDisplay = "§9[HELPER] ";
        else
          rankDisplay = "§7[" + stats.rank + "] ";
      } else if (stats.monthlyPackageRank == "SUPERSTAR") {
        std::string pc = getRankColor(stats.rankPlusColor);
        rankDisplay = "§6[MVP" + pc + "++§6] ";
      } else if (activeRank == "MVP_PLUS") {
        std::string pc = getRankColor(stats.rankPlusColor);
        rankDisplay = "§b[MVP" + pc + "+§b] ";
      } else if (activeRank == "MVP") {
        rankDisplay = "§b[MVP] ";
      } else if (activeRank == "VIP_PLUS") {
        rankDisplay = "§a[VIP§6+§a] ";
      } else if (activeRank == "VIP") {
        rankDisplay = "§a[VIP] ";
      }

      msg += rankDisplay + realName + " ";
      if (mode >= 0)
        msg += "§e" + kModeNames[mode] + " ";

      msg += "§7[§fFKDR§7] " + colorFkdr(fkdr) + fkdrSs.str() + " ";
      msg += "§7[§fFK§7] " + colorKills(stats.bedwarsFinalKills) +
             std::to_string(stats.bedwarsFinalKills) + " ";
      msg += "§7[§fWins§7] " + colorWins(stats.bedwarsWins) +
             std::to_string(stats.bedwarsWins) + " ";
      msg += "§7[§fWLR§7] " + colorWlr(wlr) + wlrSs.str();

      struct TagInfo {
        std::string text;
        std::string reason;
      };
      std::vector<TagInfo> tags;

      auto getAbbr = [](const std::string &raw) -> std::string {
        std::string t = raw;
        for (auto &c : t)
          c = toupper(c);
        if (t.find("REPLAY") != std::string::npos || t.find("REPLAYS_NEEDED") != std::string::npos)
          return "§6[RN]";
        if (t.find("BLATANT") != std::string::npos)
          return "§4[BC]";
        if (t.find("CLOSET") != std::string::npos)
          return "§4[CC]";
        if (t.find("CONFIRMED") != std::string::npos)
          return "§5[C]";
        if (t.find("CHEATER") != std::string::npos)
          return "§5[C]";
        if (t.find("CAUTION") != std::string::npos)
          return "§e[!]";
        if (t.find("SUSPICIOUS") != std::string::npos)
          return "§6[?]";
        if (t.find("SNIPER") != std::string::npos)
          return "§6[S]";
        if (t.find("INFO") != std::string::npos)
          return "§a[I]";
        return "";
      };

      std::string tagsStr = "";
      {
        std::lock_guard<std::recursive_mutex> lock(OVson::g_statsMutex);
        auto it = OVson::g_playerStatsMap.find(realName);
        if (it == OVson::g_playerStatsMap.end()) {
          it = OVson::g_playerStatsMap.find(playerName);
        }

        if (it != OVson::g_playerStatsMap.end()) {
          if (!it->second.tagsDisplay.empty()) {
            tagsStr = it->second.tagsDisplay;
          }
          for (const auto &raw : it->second.rawTags) {
            Logger::info("statsLookup: rawTag = %s", raw.c_str());
            size_t sep = raw.find('\x1F');
            if (sep != std::string::npos) {
              std::string service_type = raw.substr(0, sep);
              std::string reason = raw.substr(sep + 1);

              std::string service = "";
              std::string type = "";
              size_t colon = service_type.find(':');
              if (colon != std::string::npos) {
                service = service_type.substr(0, colon);
                type = service_type.substr(colon + 1);
              } else {
                type = service_type;
              }

              std::string abbr = getAbbr(type);
              if (abbr.empty()) {
                if (service == "URCHIN") abbr = "§4[U]";
                else if (service == "SERAPH") abbr = "§4[S]";
                else abbr = "§4[U]";
              }
              tags.push_back({abbr, reason});
            }
          }
        }
      }

      if (tags.empty()) {
        std::string activeS = Config::getActiveTagService();
        if (activeS == "Khadow") {
          auto kh = Khadow::getPlayerAnticheat(realName, true);
          Logger::info("statsLookup: Khadow search done. Found = %s", kh.has_value() ? "yes" : "no");
          if (kh) {
            if (kh->urchinBlacklisted) {
              Logger::info("statsLookup: Khadow Urchin blacklisted type = %s, reason = %s", kh->urchinType.c_str(), kh->urchinReason.c_str());
              std::string abbr = getAbbr(kh->urchinType);
              if (abbr.empty()) abbr = "§4[U]";
              tags.push_back({abbr, kh->urchinReason});
              tagsStr += " " + abbr;
            }
            if (kh->seraphBlacklisted) {
              Logger::info("statsLookup: Khadow Seraph blacklisted type = %s, reason = %s", kh->seraphType.c_str(), kh->seraphReason.c_str());
              std::string abbr = getAbbr(kh->seraphType);
              if (abbr.empty()) abbr = "§4[S]";
              tags.push_back({abbr, kh->seraphReason});
              tagsStr += " " + abbr;
            }
          }
        }
        if (activeS == "Urchin" || activeS == "Both") {
          auto uT = Urchin::getPlayerTags(realName, true);
          Logger::info("statsLookup: Urchin search done. Found = %s", uT.has_value() ? "yes" : "no");
          if (uT && !uT->tags.empty()) {
            Logger::info("statsLookup: Urchin tags size = %zu", uT->tags.size());
            std::string abbr = getAbbr(uT->tags[0].type);
            if (abbr.empty()) abbr = "§4[U]";
            tagsStr += " " + abbr;
            for (const auto &t : uT->tags) {
              Logger::info("statsLookup: Urchin tag type = %s, reason = %s", t.type.c_str(), t.reason.c_str());
              std::string a = getAbbr(t.type);
              if (a.empty()) a = "§4[U]";
              tags.push_back({a, t.reason});
            }
          }
        }
        if (activeS == "Seraph" || activeS == "Both") {
          std::string uuid = stats.uuid;
          if (uuid.empty()) {
            auto uOpt = Hypixel::getUuidByName(realName);
            if (uOpt)
              uuid = *uOpt;
          }
          if (!uuid.empty()) {
            auto sT = Seraph::getPlayerTags(realName, uuid, true);
            Logger::info("statsLookup: Seraph search done. Found = %s", sT.has_value() ? "yes" : "no");
            if (sT && !sT->tags.empty()) {
              Logger::info("statsLookup: Seraph tags size = %zu", sT->tags.size());
              std::string abbr = getAbbr(sT->tags[0].type);
              if (abbr.empty()) abbr = "§4[S]";
              tagsStr += " " + abbr;
              for (const auto &t : sT->tags) {
                Logger::info("statsLookup: Seraph tag type = %s, reason = %s", t.type.c_str(), t.reason.c_str());
                std::string a = getAbbr(t.type);
                if (a.empty()) a = "§4[S]";
                tags.push_back({a, t.reason});
              }
            }
          }
        }
      }

      if (!tags.empty()) {
        Logger::hoverDebug("[StatsCmd] .stats generating JSON message with %zu tags", tags.size());
        std::string json = "{\"text\":\"\",\"extra\":[";
        json += "{\"text\":\"" + escapeJson(msg + " §7[§fTags§7]") + "\"}";
        for (const auto &tag : tags) {
          Logger::hoverDebug("  -> JSON tag: text='%s', reason='%s'", tag.text.c_str(), tag.reason.c_str());
          json += ",{\"text\":\" " + escapeJson(tag.text) + "\",\"hoverEvent\":{\"action\":\"show_text\",\"value\":\"" + escapeJson(tag.reason) + "\"}}";
        }
        json += "]}";

        std::string fallbackMsg = msg;
        if (!tagsStr.empty()) {
          while (!tagsStr.empty() && tagsStr[0] == ' ')
            tagsStr.erase(0, 1);
          fallbackMsg += " §7[§fTags§7] §f" + tagsStr;
        }
        RenderHook::enqueueTask([json, fallbackMsg]() {
          ChatSDK::showJsonMessage(json, fallbackMsg);
        });
      } else {
        if (!tagsStr.empty()) {
          while (!tagsStr.empty() && tagsStr[0] == ' ')
            tagsStr.erase(0, 1);
          msg += " §7[§fTags§7] §f" + tagsStr;
        }
        RenderHook::enqueueTask([msg]() {
          ChatSDK::showClientMessage(msg);
        });
      }
    }); // SafeGuard::run
  });
}

void cmd_general(const std::string &args) {
  std::string playerName = args;
  while (!playerName.empty() && playerName.front() == ' ')
    playerName.erase(playerName.begin());
  while (!playerName.empty() && playerName.back() == ' ')
    playerName.pop_back();

  bool silent = false;
  if (playerName.find("-s ") == 0) {
    silent = true;
    playerName = playerName.substr(3);
    while (!playerName.empty() && playerName.front() == ' ')
      playerName.erase(playerName.begin());
  }

  if (playerName.empty()) {
    ChatSDK::showPrefixed("§cusage: §f" + Config::getCommandPrefix() +
                          "general <player>");
    return;
  }

  std::string apiKey = Config::getApiKey();
  bool keyless = Config::isKeylessModeEnabled();
  bool hasValidKey = (!apiKey.empty() && apiKey != "None");
  if (!hasValidKey && !keyless) {
    ChatSDK::showPrefixed("§cNo API key set and Keyless mode disabled. Use §f" +
                          Config::getCommandPrefix() + "api new <key> §cor §f" +
                          Config::getCommandPrefix() + "noapikey");
    return;
  }

  if (!silent) {
    ChatSDK::showPrefixed("§7Fetching general stats for §f" + playerName +
                          "§7...");
  }

  ThreadTracker::spawn("Commands.cpp:772", [playerName, apiKey, keyless, hasValidKey]() {
    SafeGuard::installSehTranslator();
    SafeGuard::run("Commands::generalLookup", [&]() {
      auto uuidOpt = Hypixel::getUuidByName(playerName);
      if (!uuidOpt.has_value()) {
        RenderHook::enqueueTask([playerName]() {
          ChatSDK::showPrefixed("§cPlayer not found: §f" + playerName);
        });
        return;
      }

      std::optional<Hypixel::PlayerStats> statsOpt;
      if (!keyless && hasValidKey) {
        statsOpt = Hypixel::getPlayerStats(apiKey, uuidOpt.value());
        if (!statsOpt) {
          statsOpt = AbyssService::getPlayerStats(uuidOpt.value());
        }
      } else {
        statsOpt = AbyssService::getPlayerStats(uuidOpt.value());
        if (!statsOpt && hasValidKey) {
          statsOpt = Hypixel::getPlayerStats(apiKey, uuidOpt.value());
        }
      }

      if (!statsOpt.has_value()) {
        RenderHook::enqueueTask([playerName]() {
          ChatSDK::showPrefixed("§cFailed to fetch general stats for §f" +
                                playerName);
        });
        return;
      }

      const Hypixel::PlayerStats &stats = statsOpt.value();
      std::string realName =
          stats.displayName.empty() ? playerName : stats.displayName;

      auto fmtCommas64 = [](long long n) -> std::string {
        bool neg = (n < 0);
        std::string s = std::to_string(neg ? -n : n);
        int pos = (int)s.length() - 3;
        while (pos > 0) {
          s.insert((size_t)pos, ",");
          pos -= 3;
        }
        return neg ? ("-" + s) : s;
      };

      auto getRankColor = [](const std::string &col) -> std::string {
        if (col == "RED")
          return "§c";
        if (col == "GOLD")
          return "§6";
        if (col == "GREEN")
          return "§a";
        if (col == "YELLOW")
          return "§e";
        if (col == "LIGHT_PURPLE")
          return "§d";
        if (col == "WHITE")
          return "§f";
        if (col == "BLUE")
          return "§9";
        if (col == "DARK_GREEN")
          return "§2";
        if (col == "DARK_RED")
          return "§4";
        if (col == "DARK_AQUA")
          return "§3";
        if (col == "DARK_PURPLE")
          return "§5";
        if (col == "DARK_GRAY")
          return "§8";
        if (col == "BLACK")
          return "§0";
        if (col == "DARK_BLUE")
          return "§1";
        return "§c";
      };

      std::string activeRank = stats.newPackageRank;
      if (activeRank.empty()) {
        activeRank = stats.packageRank;
      }

      std::string rankDisplay = "§7";
      if (!stats.prefix.empty()) {
        rankDisplay = stats.prefix + " ";
      } else if (!stats.rank.empty() && stats.rank != "NORMAL") {
        if (stats.rank == "ADMIN")
          rankDisplay = "§c[ADMIN] ";
        else if (stats.rank == "YOUTUBER")
          rankDisplay = "§c[§fYOUTUBE§c] ";
        else if (stats.rank == "MOD")
          rankDisplay = "§2[MOD] ";
        else if (stats.rank == "HELPER")
          rankDisplay = "§9[HELPER] ";
        else
          rankDisplay = "§7[" + stats.rank + "] ";
      } else if (stats.monthlyPackageRank == "SUPERSTAR") {
        std::string pc = getRankColor(stats.rankPlusColor);
        rankDisplay = "§6[MVP" + pc + "++§6] ";
      } else if (activeRank == "MVP_PLUS") {
        std::string pc = getRankColor(stats.rankPlusColor);
        rankDisplay = "§b[MVP" + pc + "+§b] ";
      } else if (activeRank == "MVP") {
        rankDisplay = "§b[MVP] ";
      } else if (activeRank == "VIP_PLUS") {
        rankDisplay = "§a[VIP§6+§a] ";
      } else if (activeRank == "VIP") {
        rankDisplay = "§a[VIP] ";
      }

      double exactLvl = (stats.networkLevelExact > 0.0)
                            ? stats.networkLevelExact
                            : (double)(stats.networkLevel > 0 ? stats.networkLevel : 1);
      auto colorLevel = [](double lvl) -> std::string {
        if (lvl < 25.0)
          return "§7";
        if (lvl < 50.0)
          return "§f";
        if (lvl < 100.0)
          return "§a";
        if (lvl < 150.0)
          return "§b";
        if (lvl < 200.0)
          return "§e";
        if (lvl < 250.0)
          return "§6";
        if (lvl < 300.0)
          return "§c";
        return "§d";
      };

      std::ostringstream lvlSs;
      lvlSs << std::fixed << std::setprecision(2) << exactLvl;

      std::string msg = ChatSDK::formatPrefix();
      msg += rankDisplay + realName + " ";
      msg += "§7[§fNetwork Level§7] " + colorLevel(exactLvl) + lvlSs.str() + " ";
      msg += "§7[§fAchievement Points§7] §e" +
             fmtCommas64(stats.achievementPoints) + " ";
      msg += "§7[§fKarma§7] §d" + fmtCommas64(stats.karma);

      RenderHook::enqueueTask([msg]() {
        ChatSDK::showClientMessage(msg);
      });
    });
  });
}

void cmd_clickgui(const std::string &args) {
  std::string a = args;
  while (!a.empty() && a.front() == ' ')
    a.erase(a.begin());
  if (a == "on") {
    Config::setClickGuiOn(true);
    std::string key = Render::ClickGUI::getKeyName(Config::getClickGuiKey());
    ChatSDK::showPrefixed("§aClickGUI: §fEnabled (" + key + " will open menu)");
    return;
  }
  if (a == "off") {
    Config::setClickGuiOn(false);
    std::string key = Render::ClickGUI::getKeyName(Config::getClickGuiKey());
    ChatSDK::showPrefixed("§cClickGUI: §fDisabled (" + key +
                          " will open overlay)");
    return;
  }
  ChatSDK::showPrefixed("usage: " + Config::getCommandPrefix() +
                        "clickgui on|off");
}

void cmd_ac(const std::string &args) {
  std::string a = args;
  while (!a.empty() && a.front() == ' ')
    a.erase(a.begin());

  std::string sub, rest;
  size_t sp = a.find(' ');
  if (sp == std::string::npos) {
    sub = a;
  } else {
    sub = a.substr(0, sp);
    rest = a.substr(sp + 1);
  }
  while (!rest.empty() && rest.front() == ' ')
    rest.erase(rest.begin());

  auto parseOnOff = [](const std::string &s, bool current) -> bool {
    if (s == "on" || s == "true" || s == "1")
      return true;
    if (s == "off" || s == "false" || s == "0")
      return false;
    return !current;
  };
  auto onOffStr = [](bool b) { return b ? "§aON" : "§cOFF"; };

  if (sub.empty() || sub == "on" || sub == "off" || sub == "toggle") {
    bool cur = Config::isAnticheatEnabled();
    bool next = parseOnOff(sub, cur);
    Config::setAnticheatEnabled(next);
    ChatSDK::showPrefixed(std::string("§eAnticheat: ") + onOffStr(next));
    return;
  }
  if (sub == "noslow") {
    bool next = parseOnOff(rest, Config::isAnticheatNoSlowEnabled());
    Config::setAnticheatNoSlowEnabled(next);
    ChatSDK::showPrefixed(std::string("§eAC NoSlow: ") + onOffStr(next));
    return;
  }
  if (sub == "autoblock") {
    bool next = parseOnOff(rest, Config::isAnticheatAutoBlockEnabled());
    Config::setAnticheatAutoBlockEnabled(next);
    ChatSDK::showPrefixed(std::string("§eAC AutoBlock: ") + onOffStr(next));
    return;
  }
  if (sub == "eagle") {
    bool next = parseOnOff(rest, Config::isAnticheatEagleEnabled());
    Config::setAnticheatEagleEnabled(next);
    ChatSDK::showPrefixed(std::string("§eAC Eagle: ") + onOffStr(next));
    return;
  }
  if (sub == "scaffold") {
    bool next = parseOnOff(rest, Config::isAnticheatScaffoldEnabled());
    Config::setAnticheatScaffoldEnabled(next);
    ChatSDK::showPrefixed(std::string("§eAC Scaffold: ") + onOffStr(next));
    return;
  }
  if (sub == "vl") {
    if (rest.empty()) {
      ChatSDK::showPrefixed("§eAC VL threshold: §f" +
                            std::to_string(Config::getAnticheatVl()));
      return;
    }
    int v = std::atoi(rest.c_str());
    if (v < 1)
      v = 1;
    if (v > 100)
      v = 100;
    Config::setAnticheatVl(v);
    ChatSDK::showPrefixed("§eAC VL threshold set to §f" + std::to_string(v));
    return;
  }
  if (sub == "cooldown" || sub == "cd") {
    if (rest.empty()) {
      ChatSDK::showPrefixed("§eAC cooldown: §f" +
                            std::to_string(Config::getAnticheatCooldownSec()) +
                            "s");
      return;
    }
    int v = std::atoi(rest.c_str());
    if (v < 1)
      v = 1;
    if (v > 60)
      v = 60;
    Config::setAnticheatCooldownSec(v);
    ChatSDK::showPrefixed("§eAC cooldown set to §f" + std::to_string(v) + "s");
    return;
  }
  if (sub == "status") {
    char buf[256];
    sprintf_s(buf,
              "§eAC §7| master:%s §7noslow:%s §7autoblock:%s §7eagle:%s "
              "§7scaffold:%s §7vl:%d cd:%ds",
              onOffStr(Config::isAnticheatEnabled()),
              onOffStr(Config::isAnticheatNoSlowEnabled()),
              onOffStr(Config::isAnticheatAutoBlockEnabled()),
              onOffStr(Config::isAnticheatEagleEnabled()),
              onOffStr(Config::isAnticheatScaffoldEnabled()),
              Config::getAnticheatVl(), Config::getAnticheatCooldownSec());
    ChatSDK::showPrefixed(buf);
    return;
  }
  ChatSDK::showPrefixed("§cUsage: §f.ac [on|off] | "
                        "[noslow|autoblock|eagle|scaffold] [on|off] | "
                        "vl <n> | cooldown <s> | status");
}

void cmd_tech(const std::string &args) {
  std::string a = args;
  while (!a.empty() && a.front() == ' ')
    a.erase(a.begin());
  if (a == "on") {
    Config::setTechEnabled(true);
    ChatSDK::showPrefixed("§aTech Overlay: §fEnabled");
    return;
  }
  if (a == "off") {
    Config::setTechEnabled(false);
    ChatSDK::showPrefixed("§cTech Overlay: §fDisabled");
    return;
  }
  bool current = Config::isTechEnabled();
  Config::setTechEnabled(!current);
  ChatSDK::showPrefixed(std::string("§aTech Overlay: §f") +
                        (Config::isTechEnabled() ? "ON" : "OFF"));
}
void cmd_reportspam(const std::string &args) {
  std::string a = args;
  while (!a.empty() && a.front() == ' ')
    a.erase(a.begin());
  if (a == "on") {
    Utils::ReplaySpammer::getInstance().setEnabled(true);
    return;
  }
  if (a == "off") {
    Utils::ReplaySpammer::getInstance().setEnabled(false);
    return;
  }
  Utils::ReplaySpammer::getInstance().toggle();
}

void cmd_numdenicker(const std::string &args) {
  std::istringstream iss(args);
  std::string token;
  int fk = -1;
  int beds = -1;

  while (iss >> token) {
    if (token == "fk" || token == "finals") {
      if (iss >> token)
        try {
          fk = std::stoi(token);
        } catch (...) {
        }
    } else if (token == "beds" || token == "bed") {
      if (iss >> token)
        try {
          beds = std::stoi(token);
        } catch (...) {
        }
    }
  }

  if (fk < 0 && beds < 0) {
    ChatSDK::showPrefixed("§cUsage: .numdenicker fk [val] beds [val]");
    return;
  }

  std::string apiKey = Config::getAuroraApiKey();
  if (apiKey.empty()) {
    ChatSDK::showPrefixed("§cAurora API key missing. Set it in ClickGUI.");
    return;
  }

  ChatSDK::showPrefixed("§7Querying Aurora database...");

  ThreadTracker::spawn("Commands.cpp:1118", [fk, beds, apiKey]() {
    SafeGuard::installSehTranslator();
    SafeGuard::run("Commands::numdenicker", [&]() {
      std::vector<std::string> fkCandidates;
      std::vector<std::string> bedsCandidates;

      if (fk >= 0) {
        auto res =
            Aurora::queryStats("finals", std::to_string(fk), 200, 50, apiKey);
        if (res && res->success) {
          ChatSDK::showPrefixed("§8[Debug] Finals API returned " +
                                std::to_string(res->data.size()) + " entries.");
          for (const auto &e : res->data) {
            if (e.distance <= 0)
              fkCandidates.push_back(e.name);
            else if (res->data.size() < 5)
              ChatSDK::showPrefixed("§8[Debug] " + e.name +
                                    " distance: " + std::to_string(e.distance));
          }
        } else {
          ChatSDK::showPrefixed("§c[Debug] Finals API error or no success.");
        }
      }

      if (beds >= 0) {
        auto res =
            Aurora::queryStats("beds", std::to_string(beds), 200, 50, apiKey);
        if (res && res->success) {
          ChatSDK::showPrefixed("§8[Debug] Beds API returned " +
                                std::to_string(res->data.size()) + " entries.");
          for (const auto &e : res->data) {
            if (e.distance <= 0)
              bedsCandidates.push_back(e.name);
            else if (res->data.size() < 5)
              ChatSDK::showPrefixed("§8[Debug] " + e.name +
                                    " distance: " + std::to_string(e.distance));
          }
        } else {
          ChatSDK::showPrefixed("§c[Debug] Beds API error or no success.");
        }
      }

      std::vector<std::string> intersection;
      if (fk >= 0 && beds >= 0) {
        for (const auto &f : fkCandidates) {
          for (const auto &b : bedsCandidates) {
            if (f == b) {
              intersection.push_back(f);
              break;
            }
          }
        }
      } else if (fk >= 0) {
        intersection = fkCandidates;
      } else {
        intersection = bedsCandidates;
      }

      if (intersection.empty()) {
        ChatSDK::showPrefixed("§cNo players found with those exact stats.");
        if (fk >= 0)
          ChatSDK::showPrefixed("§8[Debug] FK Candidates found: " +
                                std::to_string(fkCandidates.size()));
        if (beds >= 0)
          ChatSDK::showPrefixed("§8[Debug] Beds Candidates found: " +
                                std::to_string(bedsCandidates.size()));
      } else {
        std::string list;
        for (const auto &name : intersection) {
          if (!list.empty())
            list += ", ";
          list += "§a" + name;
        }
        ChatSDK::showPrefixed("§6Results found: " + list);
      }
    });
  });
}

} // namespace

void cmd_lookat(const std::string &args) {
  (void)args;
  if (!lc)
    return;
  JNIEnv *env = lc->getEnv();
  if (!env)
    return;

  try {
    jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
    if (!mcCls)
      return;

    jfieldID theMc = lc->GetStaticFieldID(mcCls, "theMinecraft",
                                          "Lnet/minecraft/client/Minecraft;",
                                          "field_71432_P", "S", "Lave;");
    if (!theMc)
      return;

    jobject mcObj = env->GetStaticObjectField(mcCls, theMc);
    if (!mcObj)
      return;

    jfieldID f_mouse = lc->GetFieldID(
        mcCls, "objectMouseOver", "Lnet/minecraft/util/MovingObjectPosition;",
        "field_71476_x", "s", "Lauh;");
    if (!f_mouse) {
      env->DeleteLocalRef(mcObj);
      return;
    }

    jobject mop = env->GetObjectField(mcObj, f_mouse);
    if (!mop) {
      ChatSDK::showPrefixed("§7Not looking at anything.");
      env->DeleteLocalRef(mcObj);
      return;
    }

    jclass mopCls = lc->GetClass("net.minecraft.util.MovingObjectPosition");
    if (!mopCls) {
      env->DeleteLocalRef(mop);
      env->DeleteLocalRef(mcObj);
      return;
    }

    jfieldID f_type = lc->GetFieldID(
        mopCls, "typeOfHit",
        "Lnet/minecraft/util/MovingObjectPosition$MovingObjectType;",
        "field_72313_a", "a", "Lauh$a;");
    if (!f_type) {
      env->DeleteLocalRef(mop);
      env->DeleteLocalRef(mcObj);
      return;
    }

    jobject hitType = env->GetObjectField(mop, f_type);
    if (!hitType) {
      env->DeleteLocalRef(mop);
      env->DeleteLocalRef(mcObj);
      return;
    }

    jclass typeCls = lc->GetClass(
        "net.minecraft.util.MovingObjectPosition$MovingObjectType");
    if (!typeCls) {
      env->DeleteLocalRef(hitType);
      env->DeleteLocalRef(mop);
      env->DeleteLocalRef(mcObj);
      return;
    }

    jfieldID f_blockType = lc->GetStaticFieldID(
        typeCls, "BLOCK",
        "Lnet/minecraft/util/MovingObjectPosition$MovingObjectType;", "BLOCK",
        "a", "Lauh$a;");
    if (!f_blockType) {
      env->DeleteLocalRef(hitType);
      env->DeleteLocalRef(mop);
      env->DeleteLocalRef(mcObj);
      return;
    }

    jobject blockType = env->GetStaticObjectField(typeCls, f_blockType);
    if (env->IsSameObject(hitType, blockType)) {
      jfieldID f_bpos =
          lc->GetFieldID(mopCls, "blockPos", "Lnet/minecraft/util/BlockPos;",
                         "field_178783_e", "e", "Lcj;");
      if (!f_bpos) {
        env->DeleteLocalRef(blockType);
        env->DeleteLocalRef(hitType);
        env->DeleteLocalRef(mop);
        env->DeleteLocalRef(mcObj);
        return;
      }

      jobject bpos = env->GetObjectField(mop, f_bpos);
      if (bpos) {
        jclass bposCls = lc->GetClass("net.minecraft.util.BlockPos");
        if (!bposCls) {
          env->DeleteLocalRef(bpos);
          env->DeleteLocalRef(blockType);
          env->DeleteLocalRef(hitType);
          env->DeleteLocalRef(mop);
          env->DeleteLocalRef(mcObj);
          return;
        }

        jmethodID m_getX =
            lc->GetMethodID(bposCls, "getX", "()I", "func_177958_n", "n");
        jmethodID m_getY =
            lc->GetMethodID(bposCls, "getY", "()I", "func_177956_o", "o");
        jmethodID m_getZ =
            lc->GetMethodID(bposCls, "getZ", "()I", "func_177952_p", "p");

        if (m_getX && m_getY && m_getZ) {
          int bx = env->CallIntMethod(bpos, m_getX);
          int by = env->CallIntMethod(bpos, m_getY);
          int bz = env->CallIntMethod(bpos, m_getZ);

          std::string debugInfo = "§7ID: §f?";
          try {
            jclass worldCls = lc->GetClass("net.minecraft.world.World");
            jmethodID m_getState =
                lc->GetMethodID(worldCls, "getBlockState",
                                "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/"
                                "block/state/IBlockState;",
                                "func_180495_p", "p", "(Lcj;)Lalz;");

            jfieldID f_world =
                lc->GetFieldID(mcCls, "theWorld",
                               "Lnet/minecraft/client/multiplayer/WorldClient;",
                               "field_71441_e", "f", "Lbdb;");
            jobject world =
                f_world ? env->GetObjectField(mcObj, f_world) : nullptr;

            if (m_getState && world) {
              jobject state = env->CallObjectMethod(world, m_getState, bpos);
              if (state) {
                jclass stateCls =
                    lc->GetClass("net.minecraft.block.state.IBlockState");
                jmethodID m_getBlock = lc->GetMethodID(
                    stateCls, "getBlock", "()Lnet/minecraft/block/Block;",
                    "func_177230_c", "c", "()Lafh;");
                if (m_getBlock) {
                  jobject block = env->CallObjectMethod(state, m_getBlock);
                  if (block) {
                    jclass blockCls = lc->GetClass("net.minecraft.block.Block");
                    jmethodID m_getId =
                        lc->GetStaticMethodID(blockCls, "getIdFromBlock",
                                              "(Lnet/minecraft/block/Block;)I",
                                              "func_149682_b", "a", "(Lafh;)I");
                    int id = m_getId ? env->CallStaticIntMethod(blockCls,
                                                                m_getId, block)
                                     : -1;

                    jmethodID m_getUnloc = lc->GetMethodID(
                        blockCls, "getUnlocalizedName", "()Ljava/lang/String;",
                        "func_149739_a", "a");
                    std::string uName = "unknown";
                    if (m_getUnloc) {
                      jstring jUnloc =
                          (jstring)env->CallObjectMethod(block, m_getUnloc);
                      if (jUnloc) {
                        const char *unlocStr =
                            env->GetStringUTFChars(jUnloc, 0);
                        if (unlocStr)
                          uName = unlocStr;
                        env->ReleaseStringUTFChars(jUnloc, unlocStr);
                        env->DeleteLocalRef(jUnloc);
                      }
                    }

                    jclass objCls = env->GetObjectClass(block);
                    jmethodID m_getClass = lc->GetMethodID(
                        nullptr, "getClass", "()Ljava/lang/Class;");
                    jclass clsObj =
                        (jclass)env->CallObjectMethod(block, m_getClass);
                    jmethodID m_getName = lc->GetMethodID(
                        nullptr, "getName", "()Ljava/lang/String;");
                    jstring clsNameStr =
                        (jstring)env->CallObjectMethod(clsObj, m_getName);

                    const char *clsUtf = env->GetStringUTFChars(clsNameStr, 0);
                    std::string cName = clsUtf ? clsUtf : "unknown";
                    env->ReleaseStringUTFChars(clsNameStr, clsUtf);

                    int meta = -1;
                    {
                      Lunar::DiagnosticReporter savedReporter = Lunar::reporter;
                      Lunar::reporter = nullptr;
                      jmethodID m_getMeta = lc->GetMethodID(
                          blockCls, "getMetaFromState",
                          "(Lnet/minecraft/block/state/IBlockState;)I",
                          "func_176201_c", "c", "(Lalz;)I");
                      Lunar::reporter = savedReporter;
                      if (m_getMeta) {
                        meta = env->CallIntMethod(block, m_getMeta, state);
                        if (env->ExceptionCheck()) {
                          env->ExceptionClear();
                          meta = -1;
                        }
                      }
                    }

                    debugInfo = "§7ID: §f" + std::to_string(id) +
                                " §7Meta: §f" +
                                (meta >= 0 ? std::to_string(meta)
                                           : std::string("?")) +
                                " §7Name: §f" + uName + " §7Class: §f" + cName;

                    env->DeleteLocalRef(objCls);
                    env->DeleteLocalRef(clsObj);
                    env->DeleteLocalRef(clsNameStr);
                    env->DeleteLocalRef(block);
                  }
                }
                env->DeleteLocalRef(state);
              }
            }
            if (world)
              env->DeleteLocalRef(world);
          } catch (...) {
          }

          ChatSDK::showPrefixed(debugInfo + " §7at §f" + std::to_string(bx) +
                                "," + std::to_string(by) + "," +
                                std::to_string(bz));
        }
        env->DeleteLocalRef(bpos);
      }
    } else {
      ChatSDK::showPrefixed("§7Not looking at a block.");
    }
    env->DeleteLocalRef(blockType);
    env->DeleteLocalRef(hitType);
    env->DeleteLocalRef(mop);
    env->DeleteLocalRef(mcObj);
  } catch (...) {
    ChatSDK::showPrefixed("§cException in lookat command.");
  }
}

void cmd_urchin(const std::string &args) {
  std::string playerName = args;
  while (!playerName.empty() && playerName.front() == ' ') playerName.erase(playerName.begin());
  while (!playerName.empty() && playerName.back() == ' ') playerName.pop_back();

  if (playerName.empty()) {
    ChatSDK::showPrefixed("§cusage: §f" + Config::getCommandPrefix() + "urchin <player>");
    return;
  }

  ChatSDK::showPrefixed("§7Checking Urchin blacklist for §f" + playerName + "§7...");

  ThreadTracker::spawn("Commands.cpp:1500", [playerName]() {
    SafeGuard::installSehTranslator();
    SafeGuard::run("Commands::urchinLookup", [&]() {
      auto uT = Urchin::getPlayerTags(playerName, true);
      if (uT && !uT->tags.empty()) {
        std::string res = "§4[Urchin] §c" + playerName + " is blacklisted!";
        for (const auto& tag : uT->tags) {
            res += "\n§7- §f" + tag.type + "§7: " + tag.reason;
        }
        RenderHook::enqueueTask([res]() { ChatSDK::showPrefixed(res); });
      } else {
        RenderHook::enqueueTask([playerName]() { ChatSDK::showPrefixed("§a[Urchin] §f" + playerName + " is clean."); });
      }
    });
  });
}

void sessionStats(const std::string &args, Urchin::Period period) {
  const bool daily = period == Urchin::Period::Daily;
  const bool weekly = period == Urchin::Period::Weekly;
  const std::string command = daily ? "dfkdr" : weekly ? "wfkdr" : "mfkdr";
  const std::string name = daily ? "daily" : weekly ? "weekly" : "monthly";
  const std::string title = daily ? "Daily" : weekly ? "Weekly" : "Monthly";

  std::string urchinKey = Config::getUrchinApiKey();
  if (urchinKey.empty()) {
    ChatSDK::showPrefixed("§c[Urchin] Urchin API key bulunamadı! Lütfen ayarlardan Urchin API key koyun.");
    return;
  }

  std::string playerName = args;
  while (!playerName.empty() && playerName.front() == ' ') playerName.erase(playerName.begin());
  while (!playerName.empty() && playerName.back() == ' ') playerName.pop_back();

  if (playerName.empty()) {
    playerName = OVson::getRealLocalUsername(true);
    if (playerName.empty()) playerName = OVson::g_localName;
  }

  if (playerName.empty()) {
    ChatSDK::showPrefixed("§cusage: §f" + Config::getCommandPrefix() + command + " [player]");
    return;
  }

  ChatSDK::showPrefixed("§7[Urchin] Fetching " + name + " Bedwars FKDR for §f" + playerName + "§7...");

  ThreadTracker::spawn("Commands.cpp:1540", [playerName, period, name, title]() {
    SafeGuard::installSehTranslator();
    SafeGuard::run("Commands::sessionStats", [&]() {
      auto mOpt = Urchin::getSessionStats(period, playerName, true);
      if (!mOpt.has_value() || !mOpt->hasData) {
        RenderHook::enqueueTask([playerName, name]() {
          ChatSDK::showPrefixed("§c[Urchin] No " + name + " Bedwars stats found for §f" + playerName);
        });
        return;
      }

      const auto &m = *mOpt;
      std::string realName = m.displayName.empty() ? playerName : m.displayName;
      double fkdr = m.fkdr;
      int fk = m.finalKills;
      int fd = m.finalDeaths;
      int wins = m.wins;
      int losses = m.losses;

      char fkdrBuf[32];
      snprintf(fkdrBuf, sizeof(fkdrBuf), "%.2f", fkdr);
      std::string fkdrCol = StatColors::getMcColor(StatColors::StatType::FKDR, fkdr);

      std::string res = "§b[Urchin] §f" + realName + "§7's " + title + " Bedwars Stats:";
      res += "\n §7- " + title + " FKDR: " + fkdrCol + fkdrBuf;
      res += " §7(§a+" + std::to_string(fk) + " Final Kills§7, §c+" + std::to_string(fd) + " Final Deaths§7)";

      if (wins != 0 || losses != 0) {
        double wlr = m.wlr;
        char wlrBuf[32];
        snprintf(wlrBuf, sizeof(wlrBuf), "%.2f", wlr);
        std::string wlrCol = StatColors::getMcColor(StatColors::StatType::WLR, wlr);
        res += "\n §7- " + title + " WLR: " + wlrCol + wlrBuf;
        res += " §7(§a+" + std::to_string(wins) + " Wins§7, §c+" + std::to_string(losses) + " Losses§7)";
      }

      if (m.bedsBroken != 0 || m.bedsLost != 0) {
        res += "\n §7- " + title + " Beds: §a+" + std::to_string(m.bedsBroken) + " Broken§7, §c+" + std::to_string(m.bedsLost) + " Lost";
      }

      if (!m.fromReadable.empty()) {
        res += "\n §7- Period Since: §e" + m.fromReadable;
      }

      RenderHook::enqueueTask([res]() {
        ChatSDK::showPrefixed(res);
      });
    });
  });
}

void cmd_dfkdr(const std::string &args) { sessionStats(args, Urchin::Period::Daily); }
void cmd_wfkdr(const std::string &args) { sessionStats(args, Urchin::Period::Weekly); }
void cmd_mfkdr(const std::string &args) { sessionStats(args, Urchin::Period::Monthly); }

void cmd_seraph(const std::string &args) {
  std::string playerName = args;
  while (!playerName.empty() && playerName.front() == ' ') playerName.erase(playerName.begin());
  while (!playerName.empty() && playerName.back() == ' ') playerName.pop_back();

  if (playerName.empty()) {
    ChatSDK::showPrefixed("§cusage: §f" + Config::getCommandPrefix() + "seraph <player>");
    return;
  }

  ChatSDK::showPrefixed("§7Checking Seraph blacklist for §f" + playerName + "§7...");

  ThreadTracker::spawn("Commands.cpp:1603", [playerName]() {
    SafeGuard::installSehTranslator();
    SafeGuard::run("Commands::seraphLookup", [&]() {
      auto uOpt = Hypixel::getUuidByName(playerName);
      if (!uOpt) {
          RenderHook::enqueueTask([playerName]() { ChatSDK::showPrefixed("§cPlayer not found: §f" + playerName); });
          return;
      }
      auto sT = Seraph::getPlayerTags(playerName, *uOpt, true);
      if (sT && !sT->tags.empty()) {
        std::string res = "§4[Seraph] §c" + playerName + " is blacklisted!";
        for (const auto& tag : sT->tags) {
            res += "\n§7- §f" + tag.type + "§7: " + tag.reason;
        }
        RenderHook::enqueueTask([res]() { ChatSDK::showPrefixed(res); });
      } else {
        RenderHook::enqueueTask([playerName]() { ChatSDK::showPrefixed("§a[Seraph] §f" + playerName + " is clean."); });
      }
    });
  });
}

void cmd_clearcache(const std::string &args) {
  (void)args;
  OVson::clearAllCaches();
  ChatSDK::showPrefixed("§aAll caches cleared! Stats will be re-fetched.");
}

void cmd_commands(const std::string &args) {
  std::string a = args;
  while (!a.empty() && a.front() == ' ')
    a.erase(a.begin());
  if (a == "on") {
    Config::setCommandsEnabled(true);
    ChatSDK::showPrefixed("§aCommand Interception: §fEnabled");
  } else if (a == "off") {
    Config::setCommandsEnabled(false);
    ChatSDK::showPrefixed("§cCommand Interception: §fDisabled");
    ChatSDK::showPrefixed("§7(Use ClickGUI to turn back on)");
  } else {
    bool current = Config::isCommandsEnabled();
    ChatSDK::showPrefixed(std::string("§aCommand Interception: §f") +
                          (current ? "ON" : "OFF"));
    ChatSDK::showPrefixed("§7Usage: §f.commands on|off");
  }
}

void cmd_teamreport(const std::string &args) {
  std::string channel = Config::getTeamReportChannel();
  if (!args.empty()) {
    std::string argLower = args;
    for (auto &c : argLower)
      c = (char)tolower((unsigned char)c);
    if (argLower == "pc" || argLower == "/pc")
      channel = "/pc";
    else if (argLower == "ac" || argLower == "/ac")
      channel = "/ac";
    else if (argLower == "shout" || argLower == "/shout")
      channel = "/shout";
  }

  ChatSDK::showPrefixed(std::string("§aSending team report via §f") + channel +
                        "§a...");
  OVson::sendTeamStatsReport(true, channel);
}

void cmd_play_eight_one(const std::string &args) {
  (void)args;
  ChatSDK::sendClientChat("/play bedwars_eight_one");
}
void cmd_play_eight_two(const std::string &args) {
  (void)args;
  ChatSDK::sendClientChat("/play bedwars_eight_two");
}
void cmd_play_four_three(const std::string &args) {
  (void)args;
  ChatSDK::sendClientChat("/play bedwars_four_three");
}
void cmd_play_four_four(const std::string &args) {
  (void)args;
  ChatSDK::sendClientChat("/play bedwars_four_four");
}
void cmd_play_four_four_rush(const std::string &args) {
  (void)args;
  ChatSDK::sendClientChat("/play bedwars_two_four");
}

void checkLobbyPatterns(const std::string &chatLine) {
  // todo
  (void)chatLine;
}

void cmd_irc(const std::string &args) {
  try {
    std::string a = args;
    while (!a.empty() && a.front() == ' ') a.erase(a.begin());
    while (!a.empty() && a.back() == ' ') a.pop_back();

    if (a == "list") {
      IrcService::requestUserList();
      return;
    }
    if (a == "toggle") {
      IrcService::toggleMuted();
      return;
    }
    if (a == "reconnect") {
      IrcService::reconnect();
      ChatSDK::showClientMessage("§b[IRC] §aReconnecting...");
      return;
    }
    if (a == "refresh") {
      IrcService::checkPlayerNameRefresh(true);
      ChatSDK::showClientMessage("§b[IRC] §aRefreshing local player name...");
      return;
    }
    if (a.rfind("server ", 0) == 0) {
      std::string newUrl = a.substr(7);
      while (!newUrl.empty() && newUrl.front() == ' ') newUrl.erase(newUrl.begin());
      Config::setIrcServerUrl(newUrl);
      IrcService::shutdown();
      IrcService::initialize();
      ChatSDK::showClientMessage("§b[IRC] §aServer URL updated: §f" + newUrl);
      return;
    }
    if (a.rfind("secret ", 0) == 0) {
      // IRC sign-in is verified through Mojang now; there is no shared secret.
      ChatSDK::showClientMessage("§b[IRC] §7No secret is needed any more: the server checks your Minecraft account with Mojang.");
      return;
    }
    if (a == "sync" || a == "syncranks") {
      IrcService::syncCustomRanks();
      ChatSDK::showClientMessage("§b[IRC] §aSynchronizing custom ranks from GitHub...");
      return;
    }
    if (a == "status") {
      bool off = IrcService::isAppearOffline();
      ChatSDK::showClientMessage(std::string("§b[IRC] §7Current Status: ") + (off ? "§cAppear Offline" : "§aOnline"));
      ChatSDK::showClientMessage("§8[IRC] §7Usage: §e.irc status <online|offline>");
      return;
    }
    if (a.rfind("status ", 0) == 0) {
      std::string sub = a.substr(7);
      while (!sub.empty() && sub.front() == ' ') sub.erase(sub.begin());
      while (!sub.empty() && sub.back() == ' ') sub.pop_back();
      for (char &c : sub) c = (char)tolower((unsigned char)c);
      if (sub == "online") {
        IrcService::setAppearOffline(false);
        ChatSDK::showClientMessage("§b[IRC] §7Status set to §aOnline §7(Visible to everyone).");
        return;
      } else if (sub == "offline") {
        IrcService::setAppearOffline(true);
        ChatSDK::showClientMessage("§b[IRC] §7Status set to §cAppear Offline §7(Hidden from user list).");
        return;
      } else {
        ChatSDK::showClientMessage("§c[IRC] Invalid status. Usage: §e.irc status <online|offline>");
        return;
      }
    }
    if (a.rfind("ranks ", 0) == 0) {
      std::string newUrl = a.substr(6);
      while (!newUrl.empty() && newUrl.front() == ' ') newUrl.erase(newUrl.begin());
      Config::setIrcRanksUrl(newUrl);
      IrcService::syncCustomRanks();
      ChatSDK::showClientMessage("§b[IRC] §aCustom ranks URL updated and syncing: §f" + newUrl);
      return;
    }

    std::string currentIrcUser = IrcService::getCurrentUsername();
    if (currentIrcUser.empty()) currentIrcUser = "Not connected";
    ChatSDK::showClientMessage("§b[IRC] §f--- IRC Commands §7(User: §e" + currentIrcUser + "§7) ---");
    ChatSDK::showClientMessage("§8[IRC] §e@<message> §7- Send message to global IRC chat.");
    ChatSDK::showClientMessage("§8[IRC] §e.irc help §7- Show this help menu.");
    ChatSDK::showClientMessage("§8[IRC] §e.irc list §7- List online users.");
    ChatSDK::showClientMessage("§8[IRC] §e.irc status [online|offline] §7- Check or toggle appear offline.");
    ChatSDK::showClientMessage("§8[IRC] §e.irc refresh §7- Refresh local player name.");
    ChatSDK::showClientMessage("§8[IRC] §e.irc reconnect §7- Reconnect to IRC server.");
    ChatSDK::showClientMessage("§8[IRC] §e.irc toggle §7- Mute/unmute IRC notifications.");
    ChatSDK::showClientMessage("§8[IRC] §e.irc sync §7- Sync custom ranks from GitHub.");
    ChatSDK::showClientMessage("§8[IRC] §e.irc ranks <url> §7- Set GitHub raw JSON URL for ranks.");
    ChatSDK::showClientMessage("§8[IRC] §e.irc server <url> §7- Set WebSocket server URL.");
    ChatSDK::showClientMessage("§8[IRC] §e.msg <user> <message> §7- Send private message (DM).");
  } catch (...) {}
}

void cmd_msg(const std::string &args) {
  try {
    std::istringstream iss(args);
    std::string target;
    iss >> target;
    std::string text;
    std::getline(iss, text);
    while (!text.empty() && text.front() == ' ') text.erase(text.begin());

    if (target.empty() || text.empty()) {
      ChatSDK::showClientMessage("§8[IRC] §cUsage: " + Config::getCommandPrefix() + "msg <user> <message>");
      return;
    }
    IrcService::sendDirectMessage(target, text);
  } catch (...) {}
}

void RegisterDefaultCommands() {
  CommandRegistry::instance().registerCommand("echo", cmd_echo);
  CommandRegistry::instance().registerCommand("help", cmd_help);
  CommandRegistry::instance().registerCommand("api", cmd_api);
  CommandRegistry::instance().registerCommand("mode", cmd_mode);
  CommandRegistry::instance().registerCommand("curentstate", cmd_currentstate);
  CommandRegistry::instance().registerCommand("currentstate", cmd_currentstate);
  CommandRegistry::instance().registerCommand("lobbydebug", cmd_lobbydebug);
  CommandRegistry::instance().registerCommand("ovmode", cmd_ovmode);

  CommandRegistry::instance().registerCommand("tab", cmd_tab);
  CommandRegistry::instance().registerCommand("debugging", cmd_debugging);
  CommandRegistry::instance().registerCommand("localname", cmd_localname);
  CommandRegistry::instance().registerCommand("nickcheck", cmd_nickcheck);
  CommandRegistry::instance().registerCommand("stats", cmd_stats);
  CommandRegistry::instance().registerCommand("general", cmd_general);
  CommandRegistry::instance().registerCommand("clickgui", cmd_clickgui);
  CommandRegistry::instance().registerCommand("lookat", cmd_lookat);
  CommandRegistry::instance().registerCommand("clearcache", cmd_clearcache);
  CommandRegistry::instance().registerCommand("tech", cmd_tech);
  CommandRegistry::instance().registerCommand("ac", cmd_ac);
  CommandRegistry::instance().registerCommand("reportspam", cmd_reportspam);
  CommandRegistry::instance().registerCommand("commands", cmd_commands);
  CommandRegistry::instance().registerCommand("teamreport", cmd_teamreport);
  CommandRegistry::instance().registerCommand("noapikey", cmd_noapikey);
  CommandRegistry::instance().registerCommand("numdenicker", cmd_numdenicker);
  CommandRegistry::instance().registerCommand("1s", cmd_play_eight_one);
  CommandRegistry::instance().registerCommand("2s", cmd_play_eight_two);
  CommandRegistry::instance().registerCommand("3s", cmd_play_four_three);
  CommandRegistry::instance().registerCommand("4s", cmd_play_four_four);
  CommandRegistry::instance().registerCommand("4v4", cmd_play_four_four_rush);
  CommandRegistry::instance().registerCommand("urchin", cmd_urchin);
  CommandRegistry::instance().registerCommand("dfkdr", cmd_dfkdr);
  CommandRegistry::instance().registerCommand("wfkdr", cmd_wfkdr);
  CommandRegistry::instance().registerCommand("mfkdr", cmd_mfkdr);
  CommandRegistry::instance().registerCommand("monthlyfkdr", cmd_mfkdr);
  CommandRegistry::instance().registerCommand("seraph", cmd_seraph);

  CommandRegistry::instance().registerCommand("irc", cmd_irc);
  CommandRegistry::instance().registerCommand("msg", cmd_msg);
  CommandRegistry::instance().registerCommand("w", cmd_msg);
  CommandRegistry::instance().registerCommand("tell", cmd_msg);
}
