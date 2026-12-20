#include "Config.h"
#include "../Java.h"
#include "../Logic/BlockHitAudio.h"
#include "../Render/NotificationManager.h"
#include "../Utils/Json.h"
#include "../Utils/Logger.h"
#include "StatColors.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <jni.h>
#include <shlobj.h>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>
#include <windows.h>

static std::string g_configPath;
static std::string g_apiKey;
static std::string g_overlayMode = "gui"; // default to gui mode
static bool g_tabEnabled = true;
static std::string g_tabDisplayMode = "fkdr";
static bool g_tabSortDescending = true;
static std::string g_sortMode = "Team";
// Stats overlay (GUI table) appearance + persisted on/off state
static bool g_ovEnabled = true;
static float g_ovOpacity = 0.93f;
static float g_ovScale = 1.0f;
static bool g_ovCompact = false;
static float g_ovPosX = -1.0f;  // -1 = default (centred)
static float g_ovPosY = -1.0f;
// ClickGUI interface scale (0.8 - 1.5)
static float g_clickGuiScale = 1.0f;
// Interface font family (see FontRenderer::setFace)
static std::string g_uiFont = "Outfit";
static bool g_clickGuiBgGlow = true;
static DWORD g_clickGuiBgColor = 0;  // 0 = default palette
static bool g_ovShowStar = true, g_ovShowFk = true, g_ovShowFkdr = true,
            g_ovShowWins = true, g_ovShowWlr = true, g_ovShowWs = true;
static bool g_ovShowKills = false, g_ovShowKdr = false, g_ovShowBeds = false,
            g_ovShowBlr = false, g_ovShowPing = false, g_ovShowTags = true;
static bool g_chatStatsEnabled = true;
static std::string g_chatStatsFormat = "fkdr";
static std::string g_chatStatsStyle = "compact";

static bool g_proShowStar = true, g_proShowFk = true, g_proShowFkdr = true,
            g_proShowWins = true, g_proShowWlr = true, g_proShowWs = true;
static bool g_proShowKills = true, g_proShowKdr = true, g_proShowBeds = true,
            g_proShowBlr = true, g_proShowPing = true, g_proShowTags = true,
            g_proShowHp = true;

static bool g_debugging = false;
static int g_clickGuiKey = 45; // INSERT
static bool g_clickGuiOn = true;
static int g_uninjectKey = 35; // END
static bool g_uninjectKeyEnabled = true;
static bool g_notificationsEnabled = true;
static bool g_autoGGEnabled = true;
static std::string g_autoGGMessage = "gg";
static std::string g_lunarLogPath = "";
static std::string g_badlionLogPath = "";
static std::string g_legacyBadlionLogPath = "";
static DWORD g_themeColor = 0xFF3D6EF5;
static bool g_chromaEnabled = false;
static float g_chromaSpeed = 30.0f;
static bool g_motionBlurEnabled = false;
static float g_motionBlurAmount = 0.5f;
static int g_motionBlurMode = 0;        // 0 camera, 1 trail, 2 both
static int g_motionBlurQuality = 1;     // camera samples: 0 low, 1 medium, 2 high
static int g_motionBlurTrailBlend = 0;  // phosphor: 0 smooth, 1 bright, 2 soft
static bool g_motionBlurKeepHandSharp = true;
static float g_motionBlurHandAmount = 0.5f;
static bool g_teamColoredHitboxesEnabled = false;
static bool g_teamHitboxesFilled = false;
static bool g_nickRollLogAllEnabled = false;
static bool g_muteOwnStepsEnabled = false;
static bool g_bowDistanceEnabled = false;
static bool g_preventBowDropEnabled = false;
static bool g_steadyShopClicksEnabled = false;
static bool g_mojangCapeEnabled = false;
static int g_mojangCapeStyle = 0;
static bool g_mojangCapeOnlyNicked = true;
static bool g_ircEnabled = true;
static bool g_ircDing = true;
static bool g_ircMuted = false;
static bool g_ircAppearOffline = false;
static std::string g_ircServerUrl = "wss://ovson-irc.onrender.com";
static std::string g_ircRanksUrl = "https://gist.githubusercontent.com/alperenproo/012f083bed574d5e5690fe32c920cf44/raw/ranks.json";
static bool g_nameTagsEnabled = true;

static bool g_muteTagAlertsEnabled = false;
static bool g_muteSelfTagAlertsEnabled = false;
static bool g_muteTeamTagAlertsEnabled = false;
static std::vector<std::string> g_mutedTagPlayers;

static std::string serializeMutedTagPlayers() {
  std::string out;
  for (size_t i = 0; i < g_mutedTagPlayers.size(); ++i) {
    if (i) out += ',';
    out += g_mutedTagPlayers[i];
  }
  return out;
}

static void parseMutedTagPlayers(const std::string &s) {
  g_mutedTagPlayers.clear();
  if (s.empty()) return;
  size_t start = 0;
  while (true) {
    size_t comma = s.find(',', start);
    if (comma == std::string::npos) {
      g_mutedTagPlayers.push_back(s.substr(start));
      break;
    }
    g_mutedTagPlayers.push_back(s.substr(start, comma - start));
    start = comma + 1;
  }
}

static std::vector<std::pair<std::string, bool>> g_nameTagStats = {
    {"star", true},
    {"fkdr", false},
    {"fk", false},
    {"wins", false},
    {"wlr", false},
    {"ws", false},
};
static const std::vector<std::string> kNameTagValidKeys = {
    "star", "fkdr", "fk", "wins", "wlr", "ws"
};

static std::string serializeNameTagStats() {
  std::string out;
  for (size_t i = 0; i < g_nameTagStats.size(); ++i) {
    if (i) out += ',';
    out += g_nameTagStats[i].first;
    out += ':';
    out += g_nameTagStats[i].second ? '1' : '0';
  }
  return out;
}

static void parseNameTagStats(const std::string &s) {
  if (s.empty()) return;
  std::vector<std::pair<std::string, bool>> parsed;
  size_t pos = 0;
  while (pos < s.size()) {
    size_t comma = s.find(',', pos);
    if (comma == std::string::npos) comma = s.size();
    std::string entry = s.substr(pos, comma - pos);
    pos = comma + 1;
    size_t colon = entry.find(':');
    if (colon == std::string::npos) continue;
    std::string key = entry.substr(0, colon);
    bool enabled = (entry.substr(colon + 1) == "1");
    bool isValid = false;
    for (const auto &v : kNameTagValidKeys)
      if (v == key) { isValid = true; break; }
    if (isValid) parsed.push_back({key, enabled});
  }
  for (const auto &v : kNameTagValidKeys) {
    bool found = false;
    for (const auto &p : parsed)
      if (p.first == v) { found = true; break; }
    if (!found) parsed.push_back({v, false});
  }
  if (!parsed.empty()) g_nameTagStats = parsed;
}
static bool g_urchinEnabled = false;
static std::string g_urchinApiKey = "";
static bool g_seraphEnabled = false;
static std::string g_seraphApiKey = "";
static bool g_tagsEnabled = false;
static std::string g_activeTagService = "Urchin";
static bool g_chatBypasserEnabled = false;
// stored as a string for future
static std::string g_clickGuiTheme = "Solid";
static std::string g_clickGuiLayout = "A";
static float g_clickGuiX = 100.0f;
static float g_clickGuiY = 100.0f;
static float g_clickGuiWidth = 920.0f;
static float g_clickGuiHeight = 600.0f;
static std::string g_layoutBData = "";
static std::string g_bedwarsSettingsData = "";
static bool g_liquidGlassWiggle = true;
static bool g_liquidGlassGlow = true;
static float g_liquidGlassRefractStrength = 0.7f;
static float g_liquidGlassEdgeWidth = 0.6f;
static float g_liquidGlassCardEdgeWidth = 0.6f;
static float g_liquidGlassDarkness = 0.58f;
static bool g_discordRpcEnabled = true;
static std::string g_discordAppId = "1467865675262329019";
static bool g_nickedBypass = true;
static bool g_rawMouseFixEnabled = false;
static bool g_blockHitSoundEnabled = BlockHitAudio::kDefaultFeatureEnabled;
static bool g_blockHitSoundDebugEnabled =
    BlockHitAudio::kDefaultDebugLoggingEnabled;
static std::string g_blockHitSoundSource = "Default";
static std::string g_blockHitSoundFilename = "block-hit.wav";
static float g_blockHitSoundVolume = BlockHitAudio::kDefaultVolumePercent;
static int g_nickScoreThreshold = 70;
static bool g_nickRollEnabled = true;
static bool g_nickScorePingEnabled = true;
static bool g_nickScoreAlertEveryEnabled = true;
static bool g_nickRollAutoRerollEnabled = false;
static int g_nickRollToggleKey = 0x24; // VK_HOME
static bool g_blockHitWaitForServer = true;
static bool g_mediaOverlayEnabled = false;
static float g_mediaOverlayX = 0.015f;
static float g_mediaOverlayY = 0.80f;
static float g_mediaOverlayScale = 1.0f;
static int g_mediaOverlayLayout = 0;
static unsigned long g_mediaOverlayBgColor = 0x121212;
static unsigned long g_mediaOverlayAccentColor = 0x1DB954;
static unsigned long g_mediaOverlayTextColor = 0xFFFFFF;
static float g_mediaOverlayOpacity = 0.88f;
static float g_mediaOverlayCorner = 10.0f;
static bool g_mediaOverlayArt = true;
static bool g_mediaOverlayAlbumColors = true;
static int g_nickRollRerollDelayMs = 600;
static int g_nickRollRerollCap = 300;
static std::string g_nickRollTargetWord;
static bool g_nickRollLimboRecoveryEnabled = true;
static int g_nickRollLobbySwapInterval = 25;
static bool g_techEnabled = false;
static bool g_anticheatEnabled = true;
static bool g_anticheatNoSlowEnabled = true;
static bool g_anticheatAutoBlockEnabled = true;
static bool g_anticheatEagleEnabled = true;
static bool g_anticheatScaffoldEnabled = true;
static bool g_anticheatCheckSelfEnabled = true;
static int g_anticheatVl = 5;
// per check; 0 = use anticheatVl
static int g_anticheatVlNoSlow = 0;
static int g_anticheatVlAutoBlock = 0;
static int g_anticheatVlEagle = 0;
static int g_anticheatVlScaffold = 0;
static int g_anticheatCooldownSec = 4;
static bool g_fpsBoostEnabled = false;
static bool g_fpsBoostEntityCull = true;
static float g_fpsBoostEntityDistance = 48.0f;
static bool g_fpsBoostTileCull = true;
static float g_fpsBoostTileDistance = 32.0f;
static bool g_fpsBoostOcclusion = true;
static bool g_fpsBoostOcclusionPlayers = false;
static float g_techX = 0.8f;
static float g_techY = 0.02f;
static bool g_commandsEnabled = true;
static bool g_teamReportEnabled = false;
static std::string g_teamReportChannel = "/pc";
static bool g_preGameChatStatsEnabled = true;
static bool g_lobbyMentionStatsEnabled = true;
static bool g_smartChatBypassEnabled = false;
static bool g_betterTabModeEnabled = false;
static bool g_betterTabCompact = false;
static float g_betterTabX = -1.0f;
static float g_betterTabY = -1.0f;
static float g_betterTabScale = 1.0f;
static DWORD g_betterTabBgColor = 0x000000;
static float g_betterTabBgAlpha = 0.5f;
static bool g_betterTabTitleEnabled = true;
static std::string g_betterTabTitle = "OVSON OVERLAY - PLAYING BEDWARS ON HYPIXEL.NET";
static bool g_keylessMode = false;
static std::string g_commandPrefix = ".";
static std::string g_auroraApiKey = "";
static std::string g_spoofIp = "";
static bool g_numberDenickerEnabled = false;
static int g_pingDisplayMode = 0;
static HMODULE g_hModule = nullptr;

static bool g_debugGlobal = false;
static bool g_debugGameDetection = false;
static bool g_debugUrchin = false;
static bool g_debugSeraph = false;
static bool g_debugGUI = false;
static bool g_debugGeneral = false;

static std::atomic<bool> g_savePending = false;
static ULONGLONG g_lastSaveRequest = 0;

std::string Config::getDataDirectory() {
  char appdata[MAX_PATH]{};
  if (SUCCEEDED(
          SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, appdata))) {
    std::string dir = std::string(appdata) + "\\OVson";
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir;
  }
  return ".";
}

static std::string getConfigDir() { return Config::getDataDirectory(); }

static std::string getConfigPath() { return getConfigDir() + "\\config.json"; }

static std::string sanitizeNickRollTargetWord(const std::string &value) {
  std::string sanitized;
  sanitized.reserve(value.size() < 16U ? value.size() : 16U);
  for (const char c : value) {
    const bool allowed = (c >= 'A' && c <= 'Z') ||
                         (c >= 'a' && c <= 'z') ||
                         (c >= '0' && c <= '9') || c == '_';
    if (allowed)
      sanitized.push_back(c);
    if (sanitized.size() == 16U)
      break;
  }
  return sanitized;
}


constexpr int kConfigVersion = 2;

static Json::Value readLegacyConfig(const std::string &text) {
  Json::Value out = Json::Value::object();
  size_t pos = 0;
  const size_t n = text.size();
  while (pos < n) {
    size_t k0 = text.find('"', pos);
    if (k0 == std::string::npos) break;
    size_t k1 = text.find('"', k0 + 1);
    if (k1 == std::string::npos) break;
    std::string key = text.substr(k0 + 1, k1 - k0 - 1);
    size_t p = k1 + 1;
    while (p < n && (text[p] == ' ' || text[p] == '\t')) ++p;
    if (p >= n || text[p] != ':') {
      pos = k1 + 1;
      continue;
    }
    ++p;
    while (p < n && (text[p] == ' ' || text[p] == '\t')) ++p;
    if (p < n && text[p] == '"') {
      size_t v1 = text.find('"', p + 1);
      if (v1 == std::string::npos) break;
      if (!out.contains(key)) out[key] = text.substr(p + 1, v1 - p - 1);
      pos = v1 + 1;
      continue;
    }
    size_t v1 = text.find_first_of(",}\r\n", p);
    if (v1 == std::string::npos) v1 = n;
    std::string token = text.substr(p, v1 - p);
    while (!token.empty() && (token.back() == ' ' || token.back() == '\t')) token.pop_back();
    if (!out.contains(key)) {
      if (token == "true" || token == "false") {
        out[key] = token == "true";
      } else if (!token.empty()) {
        char *end = nullptr;
        const double d = std::strtod(token.c_str(), &end);
        if (end && *end == '\0') {
          if (token.find_first_of(".eE") == std::string::npos && d >= -9.0e15 && d <= 9.0e15)
            out[key] = (long long)d;
          else
            out[key] = d;
        }
      }
    }
    pos = v1;
  }
  return out;
}

static Json::Value loadConfigDocument(const std::string &text) {
  auto doc = Json::parse(text);
  int version = 0;
  if (doc && doc->is_object() && Json::getInt(&*doc, "configVersion", version) &&
      version >= kConfigVersion)
    return std::move(*doc);
  return readLegacyConfig(text);
}

namespace {
struct Setting {
  const char *key;
  std::variant<bool *, int *, DWORD *, float *, std::string *> ptr;
  std::variant<std::monostate, bool, int, DWORD, float, std::string> fallback;
};

template <class T, class D> Setting def(const char *key, T *p, D d) {
  return {key, p, T(d)};
}
template <class T> Setting keep(const char *key, T *p) {
  return {key, p, std::monostate{}};
}

const std::vector<Setting> &settingsTable() {
  static const std::vector<Setting> table = {
      def("apiKey", &g_apiKey, ""),
      def("overlayMode", &g_overlayMode, "chat"),
      def("tabEnabled", &g_tabEnabled, false),
      def("debugging", &g_debugging, false),
      def("clickGuiKey", &g_clickGuiKey, 45),
      def("clickGuiOn", &g_clickGuiOn, true),
      def("uninjectKey", &g_uninjectKey, 35),
      def("uninjectKeyEnabled", &g_uninjectKeyEnabled, true),
      def("notificationsEnabled", &g_notificationsEnabled, true),
      def("autoGGEnabled", &g_autoGGEnabled, true),
      def("autoGGMessage", &g_autoGGMessage, "gg"),
      def("themeColor", &g_themeColor, 0xFF3D6EF5),
      def("chromaEnabled", &g_chromaEnabled, false),
      def("chromaSpeed", &g_chromaSpeed, 30.0f),
      def("motionBlurEnabled", &g_motionBlurEnabled, false),
      def("motionBlurAmount", &g_motionBlurAmount, 0.5f),
      def("motionBlurMode", &g_motionBlurMode, 0),
      def("motionBlurQuality", &g_motionBlurQuality, 1),
      def("motionBlurTrailBlend", &g_motionBlurTrailBlend, 0),
      def("motionBlurKeepHandSharp", &g_motionBlurKeepHandSharp, true),
      def("motionBlurHandAmount", &g_motionBlurHandAmount, 0.5f),
      def("teamColoredHitboxesEnabled", &g_teamColoredHitboxesEnabled, false),
      def("teamHitboxesFilled", &g_teamHitboxesFilled, false),
      def("nickRollLogAllEnabled", &g_nickRollLogAllEnabled, false),
      def("muteOwnStepsEnabled", &g_muteOwnStepsEnabled, false),
      def("bowDistanceEnabled", &g_bowDistanceEnabled, false),
      def("preventBowDropEnabled", &g_preventBowDropEnabled, false),
      def("steadyShopClicksEnabled", &g_steadyShopClicksEnabled, false),
      def("mojangCapeEnabled", &g_mojangCapeEnabled, false),
      def("mojangCapeStyle", &g_mojangCapeStyle, 0),
      def("mojangCapeOnlyNicked", &g_mojangCapeOnlyNicked, true),
      def("ircEnabled", &g_ircEnabled, true),
      def("ircDing", &g_ircDing, true),
      def("ircMuted", &g_ircMuted, false),
      def("ircAppearOffline", &g_ircAppearOffline, false),
      keep("ircServerUrl", &g_ircServerUrl),
      def("nameTagsEnabled", &g_nameTagsEnabled, true),
      def("urchinEnabled", &g_urchinEnabled, false),
      def("urchinApiKey", &g_urchinApiKey, ""),
      def("seraphEnabled", &g_seraphEnabled, false),
      def("seraphApiKey", &g_seraphApiKey, ""),
      def("tagsEnabled", &g_tagsEnabled, false),
      def("activeTagService", &g_activeTagService, "Urchin"),
      def("muteTagAlertsEnabled", &g_muteTagAlertsEnabled, false),
      def("muteSelfTagAlertsEnabled", &g_muteSelfTagAlertsEnabled, false),
      def("muteTeamTagAlertsEnabled", &g_muteTeamTagAlertsEnabled, false),
      def("clickGuiTheme", &g_clickGuiTheme, "Solid"),
      keep("clickGuiLayout", &g_clickGuiLayout),
      def("clickGuiX", &g_clickGuiX, 100.0f),
      def("clickGuiY", &g_clickGuiY, 100.0f),
      def("clickGuiWidth", &g_clickGuiWidth, 920.0f),
      def("clickGuiHeight", &g_clickGuiHeight, 600.0f),
      keep("layoutBData", &g_layoutBData),
      keep("bedwarsSettingsData", &g_bedwarsSettingsData),
      def("liquidGlassWiggle", &g_liquidGlassWiggle, true),
      def("liquidGlassGlow", &g_liquidGlassGlow, true),
      def("liquidGlassRefractStrength", &g_liquidGlassRefractStrength, 0.7f),
      def("liquidGlassEdgeWidth", &g_liquidGlassEdgeWidth, 0.6f),
      def("liquidGlassCardEdgeWidth", &g_liquidGlassCardEdgeWidth, 0.6f),
      def("liquidGlassDarkness", &g_liquidGlassDarkness, 0.58f),
      def("chatBypasserEnabled", &g_chatBypasserEnabled, false),
      def("chatStatsEnabled", &g_chatStatsEnabled, true),
      def("chatStatsFormat", &g_chatStatsFormat, "fkdr"),
      def("chatStatsStyle", &g_chatStatsStyle, "Parentheses"),
      def("debugGlobal", &g_debugGlobal, false),
      def("debugGameDetection", &g_debugGameDetection, false),
      def("debugUrchin", &g_debugUrchin, false),
      def("debugSeraph", &g_debugSeraph, false),
      def("debugGUI", &g_debugGUI, false),
      def("debugGeneral", &g_debugGeneral, false),
      def("discordRpcEnabled", &g_discordRpcEnabled, true),
      def("discordAppId", &g_discordAppId, "1467865675262329019"),
      def("spoofIp", &g_spoofIp, ""),
      def("tabDisplayMode", &g_tabDisplayMode, "fkdr"),
      def("tabSortDescending", &g_tabSortDescending, true),
      def("nickedBypass", &g_nickedBypass, true),
      def("rawMouseFixEnabled", &g_rawMouseFixEnabled, false),
      def("blockHitSoundEnabled", &g_blockHitSoundEnabled, BlockHitAudio::kDefaultFeatureEnabled),
      def("blockHitSoundDebugEnabled", &g_blockHitSoundDebugEnabled, BlockHitAudio::kDefaultDebugLoggingEnabled),
      def("blockHitSoundVolume", &g_blockHitSoundVolume, BlockHitAudio::kDefaultVolumePercent),
      def("nickScoreThreshold", &g_nickScoreThreshold, 70),
      def("nickRollEnabled", &g_nickRollEnabled, true),
      def("nickScorePingEnabled", &g_nickScorePingEnabled, true),
      def("nickScoreAlertEveryEnabled", &g_nickScoreAlertEveryEnabled, true),
      def("nickRollAutoRerollEnabled", &g_nickRollAutoRerollEnabled, false),
      def("nickRollRerollDelayMs", &g_nickRollRerollDelayMs, 600),
      def("nickRollRerollCap", &g_nickRollRerollCap, 300),
      def("nickRollToggleKey", &g_nickRollToggleKey, 0x24),
      def("nickRollLimboRecoveryEnabled", &g_nickRollLimboRecoveryEnabled, true),
      def("nickRollLobbySwapInterval", &g_nickRollLobbySwapInterval, 25),
      def("blockHitWaitForServer", &g_blockHitWaitForServer, true),
      def("mediaOverlayEnabled", &g_mediaOverlayEnabled, false),
      def("mediaOverlayX", &g_mediaOverlayX, 0.015f),
      def("mediaOverlayY", &g_mediaOverlayY, 0.80f),
      def("mediaOverlayScale", &g_mediaOverlayScale, 1.0f),
      def("mediaOverlayLayout", &g_mediaOverlayLayout, 0),
      def("mediaOverlayOpacity", &g_mediaOverlayOpacity, 0.88f),
      def("mediaOverlayCorner", &g_mediaOverlayCorner, 10.0f),
      def("mediaOverlayArt", &g_mediaOverlayArt, true),
      def("mediaOverlayAlbumColors", &g_mediaOverlayAlbumColors, true),
      def("sortMode", &g_sortMode, "Team"),
      def("ovEnabled", &g_ovEnabled, true),
      keep("ovShowStar", &g_ovShowStar),
      keep("ovShowKills", &g_ovShowKills),
      keep("proShowStar", &g_proShowStar),
      keep("proShowKills", &g_proShowKills),
      def("techEnabled", &g_techEnabled, false),
      def("techX", &g_techX, 0.8f),
      def("techY", &g_techY, 0.02f),
      def("commandsEnabled", &g_commandsEnabled, true),
      def("teamReportEnabled", &g_teamReportEnabled, false),
      def("teamReportChannel", &g_teamReportChannel, "/pc"),
      def("preGameChatStatsEnabled", &g_preGameChatStatsEnabled, true),
      def("lobbyMentionStatsEnabled", &g_lobbyMentionStatsEnabled, true),
      def("smartChatBypassEnabled", &g_smartChatBypassEnabled, false),
      def("betterTabModeEnabled", &g_betterTabModeEnabled, false),
      def("betterTabCompact", &g_betterTabCompact, false),
      def("betterTabX", &g_betterTabX, -1.0f),
      def("betterTabY", &g_betterTabY, -1.0f),
      def("betterTabScale", &g_betterTabScale, 1.0f),
      def("betterTabBgColor", &g_betterTabBgColor, 0x000000),
      def("betterTabBgAlpha", &g_betterTabBgAlpha, 0.5f),
      def("betterTabTitleEnabled", &g_betterTabTitleEnabled, true),
      def("betterTabTitle", &g_betterTabTitle, "OVSON OVERLAY - PLAYING BEDWARS ON HYPIXEL.NET"),
      def("commandPrefix", &g_commandPrefix, "."),
      def("auroraApiKey", &g_auroraApiKey, ""),
      def("numberDenickerEnabled", &g_numberDenickerEnabled, false),
      def("pingDisplayMode", &g_pingDisplayMode, 0),
      def("anticheatEnabled", &g_anticheatEnabled, true),
      def("anticheatNoSlowEnabled", &g_anticheatNoSlowEnabled, true),
      def("anticheatAutoBlockEnabled", &g_anticheatAutoBlockEnabled, true),
      def("anticheatEagleEnabled", &g_anticheatEagleEnabled, true),
      def("anticheatScaffoldEnabled", &g_anticheatScaffoldEnabled, true),
      def("anticheatCheckSelfEnabled", &g_anticheatCheckSelfEnabled, true),
      def("anticheatVl", &g_anticheatVl, 5),
      def("anticheatVlNoSlow", &g_anticheatVlNoSlow, 0),
      def("anticheatVlAutoBlock", &g_anticheatVlAutoBlock, 0),
      def("anticheatVlEagle", &g_anticheatVlEagle, 0),
      def("anticheatVlScaffold", &g_anticheatVlScaffold, 0),
      def("anticheatCooldownSec", &g_anticheatCooldownSec, 4),
      def("fpsBoostEnabled", &g_fpsBoostEnabled, false),
      def("fpsBoostEntityCull", &g_fpsBoostEntityCull, true),
      def("fpsBoostEntityDistance", &g_fpsBoostEntityDistance, 48.0f),
      def("fpsBoostTileCull", &g_fpsBoostTileCull, true),
      def("fpsBoostTileDistance", &g_fpsBoostTileDistance, 32.0f),
      def("fpsBoostOcclusion", &g_fpsBoostOcclusion, true),
      def("fpsBoostOcclusionPlayers", &g_fpsBoostOcclusionPlayers, false),
      def("lunarLogPath", &g_lunarLogPath, ""),
      def("badlionLogPath", &g_badlionLogPath, ""),
      def("legacyBadlionLogPath", &g_legacyBadlionLogPath, ""),
      keep("ovShowFk", &g_ovShowFk),
      keep("ovShowFkdr", &g_ovShowFkdr),
      keep("ovShowWins", &g_ovShowWins),
      keep("ovShowWlr", &g_ovShowWlr),
      keep("ovShowWs", &g_ovShowWs),
      keep("ovShowKdr", &g_ovShowKdr),
      keep("ovShowBeds", &g_ovShowBeds),
      keep("ovShowBlr", &g_ovShowBlr),
      keep("ovShowPing", &g_ovShowPing),
      keep("ovShowTags", &g_ovShowTags),
      keep("proShowFk", &g_proShowFk),
      keep("proShowFkdr", &g_proShowFkdr),
      keep("proShowWins", &g_proShowWins),
      keep("proShowWlr", &g_proShowWlr),
      keep("proShowWs", &g_proShowWs),
      keep("proShowKdr", &g_proShowKdr),
      keep("proShowBeds", &g_proShowBeds),
      keep("proShowBlr", &g_proShowBlr),
      keep("proShowPing", &g_proShowPing),
      keep("proShowTags", &g_proShowTags),
      keep("proShowHp", &g_proShowHp),
      def("ovOpacity", &g_ovOpacity, 0.93f),
      def("ovScale", &g_ovScale, 1.0f),
      def("ovCompact", &g_ovCompact, false),
      def("ovPosX", &g_ovPosX, -1.0f),
      def("ovPosY", &g_ovPosY, -1.0f),
      def("clickGuiScale", &g_clickGuiScale, 1.0f),
      def("clickGuiBgGlow", &g_clickGuiBgGlow, true),
      def("clickGuiBgColor", &g_clickGuiBgColor, 0),
  };
  return table;
}

void readSetting(const Json::Value *doc, const Setting &s) {
  std::visit(
      [&](auto *p) {
        using T = std::remove_pointer_t<decltype(p)>;
        const Json::Value *v = Json::member(doc, s.key);
        bool ok = false;
        if constexpr (std::is_same_v<T, bool>) {
          ok = Json::asBool(v, *p);
        } else if constexpr (std::is_same_v<T, int>) {
          ok = Json::asInt(v, *p);
        } else if constexpr (std::is_same_v<T, DWORD>) {
          long long x = 0;
          ok = Json::asInt64(v, x);
          if (ok) *p = (DWORD)x;
        } else if constexpr (std::is_same_v<T, float>) {
          double d = 0.0;
          ok = Json::asDouble(v, d);
          if (ok) *p = (float)d;
        } else {
          ok = Json::asString(v, *p);
        }
        if (!ok && !std::holds_alternative<std::monostate>(s.fallback))
          *p = std::get<T>(s.fallback);
      },
      s.ptr);
}

double tidy(float f) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.6g", (double)f);
  return std::strtod(buf, nullptr);
}

void writeSetting(Json::Value &out, const Setting &s) {
  std::visit(
      [&](auto *p) {
        using T = std::remove_pointer_t<decltype(p)>;
        if constexpr (std::is_same_v<T, float>)
          out[s.key] = tidy(*p);
        else
          out[s.key] = *p;
      },
      s.ptr);
}
}  // namespace

static Json::Value buildConfigJson() {
  Json::Value out = Json::Value::object();
  out["configVersion"] = kConfigVersion;
  for (const Setting &s : settingsTable()) writeSetting(out, s);
  // checked / encoded on load (see Config::initialize)
  out["mutedTagPlayers"] = serializeMutedTagPlayers();
  out["nameTagStats"] = serializeNameTagStats();
  out["ircRanksUrl"] = g_ircRanksUrl;
  out["blockHitSoundSource"] = g_blockHitSoundSource;
  out["blockHitSoundFilename"] = g_blockHitSoundFilename;
  out["mediaOverlayBgColor"] = (unsigned long long)g_mediaOverlayBgColor;
  out["mediaOverlayAccentColor"] = (unsigned long long)g_mediaOverlayAccentColor;
  out["mediaOverlayTextColor"] = (unsigned long long)g_mediaOverlayTextColor;
  out["nickRollTargetWord"] = g_nickRollTargetWord;
  out["keylessMode"] = g_keylessMode;
  out["uiFont"] = g_uiFont;
  return out;
}

bool Config::initialize(HMODULE self) {
  g_hModule = self;
  g_configPath = getConfigPath();
  FILE *f = nullptr;
  fopen_s(&f, g_configPath.c_str(), "r");
  if (!f) {
    g_apiKey.clear();
    g_overlayMode = "gui";
    g_tabEnabled = true;
    g_tabDisplayMode = "fkdr";
    g_tabSortDescending = true;
    return save();
  }
  char buf[2048];
  std::string all;
  while (fgets(buf, sizeof(buf), f))
    all += buf;
  fclose(f);
  const Json::Value document = loadConfigDocument(all);
  const Json::Value *doc = &document;
  for (const Setting &s : settingsTable())
    readSetting(doc, s);

  std::string val;

  if (Json::getString(doc, "mutedTagPlayers", val))
    parseMutedTagPlayers(val);
  else
    g_mutedTagPlayers.clear();

  {
    std::string ntStats;
    if (Json::getString(doc, "nameTagStats", ntStats))
      parseNameTagStats(ntStats);
  }

  if (Json::getString(doc, "ircRanksUrl", val) && !val.empty() && val.find("ovson/ranks") == std::string::npos)
    g_ircRanksUrl = val;
  else
    g_ircRanksUrl = "https://gist.githubusercontent.com/alperenproo/012f083bed574d5e5690fe32c920cf44/raw/ranks.json";

  g_clickGuiX = std::clamp(g_clickGuiX, -4096.0f, 4096.0f);
  g_clickGuiY = std::clamp(g_clickGuiY, -4096.0f, 4096.0f);
  g_clickGuiWidth = std::clamp(g_clickGuiWidth, 640.0f, 1920.0f);
  g_clickGuiHeight = std::clamp(g_clickGuiHeight, 520.0f, 1200.0f);

  if (Json::getString(doc, "blockHitSoundSource", val))
    g_blockHitSoundSource = BlockHitAudio::soundSourceName(
        BlockHitAudio::parseSoundSource(val));
  else
    g_blockHitSoundSource = "Default";
  if (Json::getString(doc, "blockHitSoundFilename", val) &&
      BlockHitAudio::isSafeWavFilename(val))
    g_blockHitSoundFilename = val;
  else
    g_blockHitSoundFilename =
        std::string(BlockHitAudio::kDefaultCustomFilename);
  g_blockHitSoundVolume =
      BlockHitAudio::sanitizeVolumePercent(g_blockHitSoundVolume);
  if (g_nickScoreThreshold < 0) g_nickScoreThreshold = 0;
  if (g_nickScoreThreshold > 100) g_nickScoreThreshold = 100;
  if (g_nickRollRerollDelayMs < 250) g_nickRollRerollDelayMs = 250;
  if (g_nickRollRerollDelayMs > 5000) g_nickRollRerollDelayMs = 5000;
  if (g_nickRollToggleKey < 1 || g_nickRollToggleKey > 254)
    g_nickRollToggleKey = 0x24;
  if (g_nickRollLobbySwapInterval < 0) g_nickRollLobbySwapInterval = 0;
  if (g_nickRollLobbySwapInterval > 500) g_nickRollLobbySwapInterval = 500;
  if (g_mediaOverlayX < 0.0f) g_mediaOverlayX = 0.0f;
  if (g_mediaOverlayX > 1.0f) g_mediaOverlayX = 1.0f;
  if (g_mediaOverlayY < 0.0f) g_mediaOverlayY = 0.0f;
  if (g_mediaOverlayY > 1.0f) g_mediaOverlayY = 1.0f;
  if (g_mediaOverlayScale < 0.5f) g_mediaOverlayScale = 0.5f;
  if (g_mediaOverlayScale > 2.5f) g_mediaOverlayScale = 2.5f;
  if (g_mediaOverlayLayout < 0 || g_mediaOverlayLayout > 3)
    g_mediaOverlayLayout = 0;
  int mediaColor = 0;
  if (Json::getInt(doc, "mediaOverlayBgColor", mediaColor))
    g_mediaOverlayBgColor = static_cast<unsigned long>(mediaColor) & 0xFFFFFFul;
  if (Json::getInt(doc, "mediaOverlayAccentColor", mediaColor))
    g_mediaOverlayAccentColor =
        static_cast<unsigned long>(mediaColor) & 0xFFFFFFul;
  if (Json::getInt(doc, "mediaOverlayTextColor", mediaColor))
    g_mediaOverlayTextColor =
        static_cast<unsigned long>(mediaColor) & 0xFFFFFFul;
  if (g_mediaOverlayOpacity < 0.0f) g_mediaOverlayOpacity = 0.0f;
  if (g_mediaOverlayOpacity > 1.0f) g_mediaOverlayOpacity = 1.0f;
  if (g_mediaOverlayCorner < 0.0f) g_mediaOverlayCorner = 0.0f;
  if (g_mediaOverlayCorner > 20.0f) g_mediaOverlayCorner = 20.0f;
  if (g_nickRollRerollCap < 10) g_nickRollRerollCap = 10;
  if (g_nickRollRerollCap > 10000) g_nickRollRerollCap = 10000;
  if (Json::getString(doc, "nickRollTargetWord", val))
    g_nickRollTargetWord = sanitizeNickRollTargetWord(val);
  else
    g_nickRollTargetWord.clear();

  if (g_discordAppId == "1335272304856010773") {
    g_discordAppId = "1467865675262329019";
    save();
  }

  if (g_ovPosX > 1.0f) g_ovPosX = 1.0f;
  if (g_ovPosY > 1.0f) g_ovPosY = 1.0f;
  if (!Json::getString(doc, "uiFont", g_uiFont) || g_uiFont.empty()) g_uiFont = "Outfit";
  g_clickGuiScale = g_clickGuiScale < 0.8f ? 0.8f : (g_clickGuiScale > 1.5f ? 1.5f : g_clickGuiScale);
  g_ovOpacity = g_ovOpacity < 0.2f ? 0.2f : (g_ovOpacity > 1.0f ? 1.0f : g_ovOpacity);
  g_ovScale = g_ovScale < 0.7f ? 0.7f : (g_ovScale > 1.5f ? 1.5f : g_ovScale);

  if (!Json::getBool(doc, "keylessMode", g_keylessMode)) {
    g_keylessMode = g_apiKey.empty();
  }

  StatColors::initialize();
  {
    std::string colorsPath = getConfigDir() + "\\statcolors.json";
    FILE *cf = nullptr;
    fopen_s(&cf, colorsPath.c_str(), "r");
    if (cf) {
      char cbuf[4096];
      std::string colorJson;
      while (fgets(cbuf, sizeof(cbuf), cf))
        colorJson += cbuf;
      fclose(cf);
      if (!colorJson.empty())
        StatColors::deserializeFromJson(colorJson);
    }
  }

  return true;
}

HMODULE Config::getModuleHandle() { return g_hModule; }

static bool saveImpl();

void Config::update() {
  if (g_savePending) {
    if (GetTickCount64() - g_lastSaveRequest > 500) {
      g_savePending = false;
      saveImpl();
    }
  }
}

static bool saveImpl() {
  const std::string tmpPath = g_configPath + ".tmp";
  const std::string text = buildConfigJson().dump(2) + "\n";
  FILE *f = nullptr;
  fopen_s(&f, tmpPath.c_str(), "wb");
  if (!f)
    return false;
  const bool writeOk = fwrite(text.data(), 1, text.size(), f) == text.size() &&
                       fflush(f) == 0;
  fclose(f);
  if (!writeOk ||
      !MoveFileExA(tmpPath.c_str(), g_configPath.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    DeleteFileA(tmpPath.c_str());
    return false;
  }

  {
    std::string colorsPath = getConfigDir() + "\\statcolors.json";
    std::string colorsTmp = colorsPath + ".tmp";
    FILE *cf = nullptr;
    fopen_s(&cf, colorsTmp.c_str(), "w");
    if (cf) {
      std::string colorJson = StatColors::serializeToJson();
      fputs(colorJson.c_str(), cf);
      const bool cok = (ferror(cf) == 0) && (fflush(cf) == 0);
      fclose(cf);
      if (cok)
        MoveFileExA(colorsTmp.c_str(), colorsPath.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
      else
        DeleteFileA(colorsTmp.c_str());
    }
  }

  return true;
}

bool Config::save() {
  g_savePending = true;
  g_lastSaveRequest = GetTickCount64();
  return true;
}

bool Config::saveNow() {
  g_savePending = false;
  return saveImpl();
}

static const char *kSecretKeys[] = {"apiKey",       "urchinApiKey", "seraphApiKey",
                                    "auroraApiKey", "ircSecretKey", "spoofIp"};

static std::string readWholeFile(const std::string &path) {
  std::string out;
  FILE *f = nullptr;
  fopen_s(&f, path.c_str(), "rb");
  if (!f) return out;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
  fclose(f);
  return out;
}

static bool writeFileAtomicStr(const std::string &path, const std::string &data) {
  const std::string tmp = path + ".tmp";
  FILE *f = nullptr;
  fopen_s(&f, tmp.c_str(), "wb");
  if (!f) return false;
  const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size() &&
                  fflush(f) == 0;
  fclose(f);
  if (!ok) {
    DeleteFileA(tmp.c_str());
    return false;
  }
  return MoveFileExA(tmp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

static std::string stripSecrets(const std::string &json) {
  Json::Value doc = loadConfigDocument(json);
  for (const char *k : kSecretKeys) doc.erase(k);
  doc["configVersion"] = kConfigVersion;
  return doc.dump(2) + "\n";
}

static bool looksLikeOvsonConfig(const std::string &json) {
  size_t p = json.find_first_not_of(" \t\r\n");
  if (p == std::string::npos || json[p] != '{') return false;
  // a few keys every OVson config has
  const Json::Value doc = loadConfigDocument(json);
  return doc.contains("clickGuiKey") || doc.contains("overlayMode") || doc.contains("tabEnabled");
}

static std::string sanitizeProfileName(const std::string &name) {
  std::string out;
  for (char c : name) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ')
      out += c;
    if (out.size() >= 32) break;
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  while (!out.empty() && out.front() == ' ') out.erase(out.begin());
  return out;
}

std::string Config::exportConfigText() {
  saveNow();
  return stripSecrets(readWholeFile(g_configPath));
}

bool Config::importConfigText(const std::string &json, std::string *error) {
  if (!looksLikeOvsonConfig(json)) {
    if (error) *error = "Not an OVson config file";
    return false;
  }
  // keep the current secrets and the module handle
  const std::string apiKey = g_apiKey, urchin = g_urchinApiKey,
                    seraph = g_seraphApiKey, aurora = g_auroraApiKey,
                    spoof = g_spoofIp;
  saveNow();
  const std::string backup = readWholeFile(g_configPath);
  if (!backup.empty())
    writeFileAtomicStr(g_configPath + ".bak", backup);

  if (!writeFileAtomicStr(g_configPath, stripSecrets(json))) {
    if (error) *error = "Could not write config file";
    return false;
  }
  initialize(g_hModule);  // re-parse everything from the new file
  g_apiKey = apiKey;
  g_urchinApiKey = urchin;
  g_seraphApiKey = seraph;
  g_auroraApiKey = aurora;
  g_spoofIp = spoof;
  return saveNow();
}

std::string Config::exportConfigToFile() {
  const std::string dir = getConfigDir() + "\\exports";
  CreateDirectoryA(dir.c_str(), nullptr);
  SYSTEMTIME t;
  GetLocalTime(&t);
  char name[96];
  sprintf_s(name, "\\ovson-config-%04d%02d%02d-%02d%02d%02d.json", t.wYear,
            t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
  const std::string path = dir + name;
  if (!writeFileAtomicStr(path, exportConfigText())) return std::string();
  return path;
}

bool Config::importConfigFromFile(const std::string &path, std::string *error) {
  const std::string json = readWholeFile(path);
  if (json.empty()) {
    if (error) *error = "File is empty or unreadable";
    return false;
  }
  return importConfigText(json, error);
}

std::string Config::getProfilesDirectory() {
  const std::string dir = getConfigDir() + "\\profiles";
  CreateDirectoryA(dir.c_str(), nullptr);
  return dir;
}

std::vector<std::string> Config::listProfiles() {
  std::vector<std::string> out;
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA((getProfilesDirectory() + "\\*.json").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return out;
  do {
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
    std::string n = fd.cFileName;
    if (n.size() > 5) out.push_back(n.substr(0, n.size() - 5));
  } while (FindNextFileA(h, &fd));
  FindClose(h);
  std::sort(out.begin(), out.end());
  return out;
}

bool Config::saveProfile(const std::string &rawName) {
  const std::string name = sanitizeProfileName(rawName);
  if (name.empty()) return false;
  return writeFileAtomicStr(getProfilesDirectory() + "\\" + name + ".json",
                            exportConfigText());
}

bool Config::loadProfile(const std::string &rawName, std::string *error) {
  const std::string name = sanitizeProfileName(rawName);
  if (name.empty()) {
    if (error) *error = "Invalid profile name";
    return false;
  }
  return importConfigFromFile(getProfilesDirectory() + "\\" + name + ".json",
                              error);
}

bool Config::deleteProfile(const std::string &rawName) {
  const std::string name = sanitizeProfileName(rawName);
  if (name.empty()) return false;
  return DeleteFileA((getProfilesDirectory() + "\\" + name + ".json").c_str()) != 0;
}


const std::string &Config::getApiKey() { return g_apiKey; }

void Config::setApiKey(const std::string &key) {
  g_apiKey = key;
  save();
}

bool Config::isKeylessModeEnabled() { return g_keylessMode; }
void Config::setKeylessModeEnabled(bool enabled) {
  g_keylessMode = enabled;
  save();
}

const std::string &Config::getOverlayMode() { return g_overlayMode; }

void Config::setOverlayMode(const std::string &mode) {
  g_overlayMode = mode;
  save();
}

bool Config::isTabEnabled() { return g_tabEnabled; }
void Config::setTabEnabled(bool enabled) {
  g_tabEnabled = enabled;
  save();
}

const std::string &Config::getSortMode() { return g_sortMode; }
void Config::setSortMode(const std::string &mode) {
  g_sortMode = mode;
  save();
}

const std::string &Config::getTabDisplayMode() { return g_tabDisplayMode; }
void Config::setTabDisplayMode(const std::string &mode) {
  g_tabDisplayMode = mode;
  save();
}

bool Config::isTabSortDescending() { return g_tabSortDescending; }
void Config::setTabSortDescending(bool desc) {
  g_tabSortDescending = desc;
  save();
}

bool Config::isDebugging() { return g_debugging; }
void Config::setDebugging(bool enabled) {
  g_debugging = enabled;
  save();
}

bool Config::isNickedBypass() { return g_nickedBypass; }
void Config::setNickedBypass(bool enabled) {
  g_nickedBypass = enabled;
  save();
}

bool Config::isRawMouseFixEnabled() { return g_rawMouseFixEnabled; }
void Config::setRawMouseFixEnabled(bool enabled) {
  g_rawMouseFixEnabled = enabled;
  save();
}

bool Config::isBlockHitSoundEnabled() { return g_blockHitSoundEnabled; }
void Config::setBlockHitSoundEnabled(bool enabled) {
  if (g_blockHitSoundEnabled == enabled) return;
  g_blockHitSoundEnabled = enabled;
  save();
}

bool Config::isBlockHitSoundDebugEnabled() {
  return g_blockHitSoundDebugEnabled;
}
void Config::setBlockHitSoundDebugEnabled(bool enabled) {
  if (g_blockHitSoundDebugEnabled == enabled) return;
  g_blockHitSoundDebugEnabled = enabled;
  save();
}

const std::string &Config::getBlockHitSoundSource() {
  return g_blockHitSoundSource;
}
void Config::setBlockHitSoundSource(const std::string &source) {
  const std::string sanitized = BlockHitAudio::soundSourceName(
      BlockHitAudio::parseSoundSource(source));
  if (g_blockHitSoundSource == sanitized) return;
  g_blockHitSoundSource = sanitized;
  save();
}

const std::string &Config::getBlockHitSoundFilename() {
  return g_blockHitSoundFilename;
}
void Config::setBlockHitSoundFilename(const std::string &filename) {
  if (!BlockHitAudio::isSafeWavFilename(filename) ||
      g_blockHitSoundFilename == filename)
    return;
  g_blockHitSoundFilename = filename;
  save();
}

float Config::getBlockHitSoundVolume() { return g_blockHitSoundVolume; }
void Config::setBlockHitSoundVolume(float volumePercent) {
  const float sanitized =
      BlockHitAudio::sanitizeVolumePercent(volumePercent);
  if (g_blockHitSoundVolume == sanitized) return;
  g_blockHitSoundVolume = sanitized;
  save();
}

int Config::getNickScoreThreshold() { return g_nickScoreThreshold; }
void Config::setNickScoreThreshold(int threshold) {
  const int sanitized = threshold < 0 ? 0 : (threshold > 101 ? 101 : threshold);
  if (g_nickScoreThreshold == sanitized) return;
  g_nickScoreThreshold = sanitized;
  save();
}

bool Config::isNickRollEnabled() { return g_nickRollEnabled; }
void Config::setNickRollEnabled(bool enabled) {
  if (g_nickRollEnabled == enabled) return;
  g_nickRollEnabled = enabled;
  save();
}

bool Config::isNickScorePingEnabled() { return g_nickScorePingEnabled; }
void Config::setNickScorePingEnabled(bool enabled) {
  if (g_nickScorePingEnabled == enabled) return;
  g_nickScorePingEnabled = enabled;
  save();
}

bool Config::isNickScoreAlertEveryEnabled() {
  return g_nickScoreAlertEveryEnabled;
}
void Config::setNickScoreAlertEveryEnabled(bool enabled) {
  if (g_nickScoreAlertEveryEnabled == enabled) return;
  g_nickScoreAlertEveryEnabled = enabled;
  save();
}

bool Config::isNickRollLogAllEnabled() {
  return g_nickRollLogAllEnabled;
}
void Config::setNickRollLogAllEnabled(bool enabled) {
  if (g_nickRollLogAllEnabled == enabled) return;
  g_nickRollLogAllEnabled = enabled;
  save();
}

bool Config::isMuteOwnStepsEnabled() {
  return g_muteOwnStepsEnabled;
}
void Config::setMuteOwnStepsEnabled(bool enabled) {
  if (g_muteOwnStepsEnabled == enabled) return;
  g_muteOwnStepsEnabled = enabled;
  save();
}

bool Config::isBowDistanceEnabled() {
  return g_bowDistanceEnabled;
}
void Config::setBowDistanceEnabled(bool enabled) {
  if (g_bowDistanceEnabled == enabled) return;
  g_bowDistanceEnabled = enabled;
  save();
}

bool Config::isSteadyShopClicksEnabled() { return g_steadyShopClicksEnabled; }
void Config::setSteadyShopClicksEnabled(bool enabled) {
  if (g_steadyShopClicksEnabled == enabled) return;
  g_steadyShopClicksEnabled = enabled;
  save();
}
bool Config::isPreventBowDropEnabled() {
  return g_preventBowDropEnabled;
}
void Config::setPreventBowDropEnabled(bool enabled) {
  if (g_preventBowDropEnabled == enabled) return;
  g_preventBowDropEnabled = enabled;
  save();
}

bool Config::isMojangCapeEnabled() {
  return g_mojangCapeEnabled;
}
void Config::setMojangCapeEnabled(bool enabled) {
  if (g_mojangCapeEnabled == enabled) return;
  g_mojangCapeEnabled = enabled;
  save();
}

int Config::getMojangCapeStyle() {
  return g_mojangCapeStyle;
}
void Config::setMojangCapeStyle(int style) {
  if (g_mojangCapeStyle == style) return;
  g_mojangCapeStyle = style;
  save();
}

bool Config::isMojangCapeOnlyNicked() {
  return g_mojangCapeOnlyNicked;
}
void Config::setMojangCapeOnlyNicked(bool onlyNicked) {
  if (g_mojangCapeOnlyNicked == onlyNicked) return;
  g_mojangCapeOnlyNicked = onlyNicked;
  save();
}

bool Config::isNickRollAutoRerollEnabled() {
  return g_nickRollAutoRerollEnabled;
}
void Config::setNickRollAutoRerollEnabled(bool enabled) {
  if (g_nickRollAutoRerollEnabled == enabled) return;
  g_nickRollAutoRerollEnabled = enabled;
  save();
}

int Config::getNickRollRerollDelayMs() { return g_nickRollRerollDelayMs; }
void Config::setNickRollRerollDelayMs(int milliseconds) {
  const int sanitized =
      milliseconds < 250 ? 250 : (milliseconds > 5000 ? 5000 : milliseconds);
  if (g_nickRollRerollDelayMs == sanitized) return;
  g_nickRollRerollDelayMs = sanitized;
  save();
}

int Config::getNickRollToggleKey() { return g_nickRollToggleKey; }
void Config::setNickRollToggleKey(int virtualKey) {
  if (virtualKey < 1 || virtualKey > 254) return;
  if (g_nickRollToggleKey == virtualKey) return;
  g_nickRollToggleKey = virtualKey;
  save();
}

bool Config::isBlockHitWaitForServerEnabled() { return g_blockHitWaitForServer; }
void Config::setBlockHitWaitForServerEnabled(bool enabled) {
  if (g_blockHitWaitForServer == enabled) return;
  g_blockHitWaitForServer = enabled;
  save();
}

bool Config::isMediaOverlayEnabled() { return g_mediaOverlayEnabled; }
void Config::setMediaOverlayEnabled(bool enabled) {
  if (g_mediaOverlayEnabled == enabled) return;
  g_mediaOverlayEnabled = enabled;
  save();
}

float Config::getMediaOverlayX() { return g_mediaOverlayX; }
void Config::setMediaOverlayX(float x) {
  const float clamped = x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
  if (g_mediaOverlayX == clamped) return;
  g_mediaOverlayX = clamped;
  save();
}

float Config::getMediaOverlayY() { return g_mediaOverlayY; }
void Config::setMediaOverlayY(float y) {
  const float clamped = y < 0.0f ? 0.0f : (y > 1.0f ? 1.0f : y);
  if (g_mediaOverlayY == clamped) return;
  g_mediaOverlayY = clamped;
  save();
}

float Config::getMediaOverlayScale() { return g_mediaOverlayScale; }
void Config::setMediaOverlayScale(float scale) {
  const float clamped = scale < 0.5f ? 0.5f : (scale > 2.5f ? 2.5f : scale);
  if (g_mediaOverlayScale == clamped) return;
  g_mediaOverlayScale = clamped;
  save();
}

int Config::getMediaOverlayLayout() { return g_mediaOverlayLayout; }
void Config::setMediaOverlayLayout(int layout) {
  const int clamped = layout < 0 ? 0 : (layout > 3 ? 3 : layout);
  if (g_mediaOverlayLayout == clamped) return;
  g_mediaOverlayLayout = clamped;
  save();
}

unsigned long Config::getMediaOverlayBgColor() { return g_mediaOverlayBgColor; }
void Config::setMediaOverlayBgColor(unsigned long rgb) {
  const unsigned long masked = rgb & 0xFFFFFFul;
  if (g_mediaOverlayBgColor == masked) return;
  g_mediaOverlayBgColor = masked;
  save();
}

unsigned long Config::getMediaOverlayAccentColor() {
  return g_mediaOverlayAccentColor;
}
void Config::setMediaOverlayAccentColor(unsigned long rgb) {
  const unsigned long masked = rgb & 0xFFFFFFul;
  if (g_mediaOverlayAccentColor == masked) return;
  g_mediaOverlayAccentColor = masked;
  save();
}

unsigned long Config::getMediaOverlayTextColor() {
  return g_mediaOverlayTextColor;
}
void Config::setMediaOverlayTextColor(unsigned long rgb) {
  const unsigned long masked = rgb & 0xFFFFFFul;
  if (g_mediaOverlayTextColor == masked) return;
  g_mediaOverlayTextColor = masked;
  save();
}

float Config::getMediaOverlayOpacity() { return g_mediaOverlayOpacity; }
void Config::setMediaOverlayOpacity(float opacity) {
  const float clamped = opacity < 0.0f ? 0.0f : (opacity > 1.0f ? 1.0f : opacity);
  if (g_mediaOverlayOpacity == clamped) return;
  g_mediaOverlayOpacity = clamped;
  save();
}

float Config::getMediaOverlayCorner() { return g_mediaOverlayCorner; }
void Config::setMediaOverlayCorner(float radius) {
  const float clamped = radius < 0.0f ? 0.0f : (radius > 20.0f ? 20.0f : radius);
  if (g_mediaOverlayCorner == clamped) return;
  g_mediaOverlayCorner = clamped;
  save();
}

bool Config::isMediaOverlayAlbumColors() { return g_mediaOverlayAlbumColors; }
void Config::setMediaOverlayAlbumColors(bool enabled) {
  if (g_mediaOverlayAlbumColors == enabled) return;
  g_mediaOverlayAlbumColors = enabled;
  save();
}

bool Config::isMediaOverlayArtEnabled() { return g_mediaOverlayArt; }
void Config::setMediaOverlayArtEnabled(bool enabled) {
  if (g_mediaOverlayArt == enabled) return;
  g_mediaOverlayArt = enabled;
  save();
}

int Config::getNickRollRerollCap() { return g_nickRollRerollCap; }
void Config::setNickRollRerollCap(int cap) {
  const int sanitized = cap < 10 ? 10 : (cap > 10000 ? 10000 : cap);
  if (g_nickRollRerollCap == sanitized) return;
  g_nickRollRerollCap = sanitized;
  save();
}

const std::string &Config::getNickRollTargetWord() {
  return g_nickRollTargetWord;
}
void Config::setNickRollTargetWord(const std::string &targetWord) {
  const std::string sanitized = sanitizeNickRollTargetWord(targetWord);
  if (g_nickRollTargetWord == sanitized) return;
  g_nickRollTargetWord = sanitized;
  save();
}

bool Config::isNickRollLimboRecoveryEnabled() { return g_nickRollLimboRecoveryEnabled; }
void Config::setNickRollLimboRecoveryEnabled(bool enabled) {
  if (g_nickRollLimboRecoveryEnabled == enabled) return;
  g_nickRollLimboRecoveryEnabled = enabled;
  save();
}

int Config::getNickRollLobbySwapInterval() { return g_nickRollLobbySwapInterval; }
void Config::setNickRollLobbySwapInterval(int interval) {
  const int sanitized = interval < 0 ? 0 : (interval > 500 ? 500 : interval);
  if (g_nickRollLobbySwapInterval == sanitized) return;
  g_nickRollLobbySwapInterval = sanitized;
  save();
}

int Config::getClickGuiKey() { return g_clickGuiKey; }
void Config::setClickGuiKey(int key) {
  g_clickGuiKey = key;
  save();
}

int Config::getUninjectKey() { return g_uninjectKey; }
void Config::setUninjectKey(int key) {
  g_uninjectKey = key;
  save();
}

bool Config::isUninjectKeyEnabled() { return g_uninjectKeyEnabled; }
void Config::setUninjectKeyEnabled(bool enabled) {
  g_uninjectKeyEnabled = enabled;
  save();
}

static std::atomic<ULONGLONG> g_uninjectSuppressUntil{0};
void Config::suppressUninjectCheck() {
  g_uninjectSuppressUntil.store(GetTickCount64() + 1000);
}
bool Config::isUninjectCheckSuppressed() {
  ULONGLONG until = g_uninjectSuppressUntil.load();
  return until > 0 && GetTickCount64() < until;
}

bool Config::isNotificationsEnabled() { return g_notificationsEnabled; }
void Config::setNotificationsEnabled(bool enabled) {
  g_notificationsEnabled = enabled;
  save();
}

bool Config::isClickGuiOn() { return g_clickGuiOn; }
void Config::setClickGuiOn(bool on) {
  g_clickGuiOn = on;
  save();
}

bool Config::isAutoGGEnabled() { return g_autoGGEnabled; }
void Config::setAutoGGEnabled(bool enabled) {
  g_autoGGEnabled = enabled;
  save();
}
const std::string &Config::getAutoGGMessage() { return g_autoGGMessage; }
void Config::setAutoGGMessage(const std::string &msg) {
  g_autoGGMessage = msg;
  save();
}

DWORD Config::getThemeColor() { return g_themeColor; }
void Config::setThemeColor(DWORD color) {
  g_themeColor = color;
  save();
}
void Config::setThemeColorLive(DWORD color) { g_themeColor = color; }

bool Config::isChromaEnabled() { return g_chromaEnabled; }
void Config::setChromaEnabled(bool enabled) { g_chromaEnabled = enabled; save(); }

float Config::getChromaSpeed() { return g_chromaSpeed; }
void Config::setChromaSpeed(float speed) { g_chromaSpeed = speed; save(); }

bool Config::isMotionBlurEnabled() { return g_motionBlurEnabled; }
void Config::setMotionBlurEnabled(bool enabled) {
  g_motionBlurEnabled = enabled;
  save();
}
bool Config::isMotionBlurKeepHandSharp() { return g_motionBlurKeepHandSharp; }
void Config::setMotionBlurKeepHandSharp(bool keep) {
  g_motionBlurKeepHandSharp = keep;
  save();
}
float Config::getMotionBlurHandAmount() { return g_motionBlurHandAmount; }
void Config::setMotionBlurHandAmount(float amount) {
  g_motionBlurHandAmount = std::clamp(amount, 0.0f, 1.0f);
  save();
}
int Config::getMotionBlurMode() { return g_motionBlurMode; }
void Config::setMotionBlurMode(int mode) {
  g_motionBlurMode = mode;
  save();
}
int Config::getMotionBlurQuality() { return g_motionBlurQuality; }
void Config::setMotionBlurQuality(int quality) {
  g_motionBlurQuality = quality;
  save();
}
int Config::getMotionBlurTrailBlend() { return g_motionBlurTrailBlend; }
void Config::setMotionBlurTrailBlend(int blend) {
  g_motionBlurTrailBlend = blend;
  save();
}
float Config::getMotionBlurAmount() { return g_motionBlurAmount; }
void Config::setMotionBlurAmount(float amount) {
  g_motionBlurAmount = amount;
  save();
}

bool Config::isTeamColoredHitboxesEnabled() { return g_teamColoredHitboxesEnabled; }
void Config::setTeamColoredHitboxesEnabled(bool enabled) {
  if (g_teamColoredHitboxesEnabled == enabled) return;
  g_teamColoredHitboxesEnabled = enabled;
  save();
}

bool Config::isTeamHitboxesFilled() { return g_teamHitboxesFilled; }
void Config::setTeamHitboxesFilled(bool filled) {
  if (g_teamHitboxesFilled == filled) return;
  g_teamHitboxesFilled = filled;
  save();
}

bool Config::isNameTagsEnabled() { return g_nameTagsEnabled; }
void Config::setNameTagsEnabled(bool enabled) {
  g_nameTagsEnabled = enabled;
  save();
}

std::vector<std::pair<std::string, bool>> Config::getNameTagStats() {
  return g_nameTagStats;
}
void Config::setNameTagStats(
    const std::vector<std::pair<std::string, bool>> &stats) {
  std::vector<std::pair<std::string, bool>> out;
  for (const auto &p : stats) {
    bool valid = false;
    for (const auto &v : kNameTagValidKeys)
      if (v == p.first) { valid = true; break; }
    bool dup = false;
    for (const auto &o : out)
      if (o.first == p.first) { dup = true; break; }
    if (valid && !dup) out.push_back(p);
  }
  for (const auto &v : kNameTagValidKeys) {
    bool found = false;
    for (const auto &o : out)
      if (o.first == v) { found = true; break; }
    if (!found) out.push_back({v, false});
  }
  g_nameTagStats = out;
  save();
}

bool Config::isUrchinEnabled() { return g_urchinEnabled; }
void Config::setUrchinEnabled(bool enabled) {
  g_urchinEnabled = enabled;
  save();
}
const std::string &Config::getUrchinApiKey() { return g_urchinApiKey; }
void Config::setUrchinApiKey(const std::string &key) {
  g_urchinApiKey = key;
  save();
}

bool Config::isSeraphEnabled() { return g_seraphEnabled; }
void Config::setSeraphEnabled(bool enabled) {
  g_seraphEnabled = enabled;
  save();
}
const std::string &Config::getSeraphApiKey() { return g_seraphApiKey; }
void Config::setSeraphApiKey(const std::string &key) {
  g_seraphApiKey = key;
  save();
}

const std::string &Config::getAuroraApiKey() { return g_auroraApiKey; }
void Config::setAuroraApiKey(const std::string &key) {
  g_auroraApiKey = key;
  save();
}
bool Config::isNumberDenickerEnabled() { return g_numberDenickerEnabled; }
void Config::setNumberDenickerEnabled(bool enabled) {
  g_numberDenickerEnabled = enabled;
  save();
}

const std::string &Config::getLunarLogPath() { return g_lunarLogPath; }
void Config::setLunarLogPath(const std::string &path) {
  g_lunarLogPath = path;
  save();
}

const std::string &Config::getBadlionLogPath() { return g_badlionLogPath; }
void Config::setBadlionLogPath(const std::string &path) {
  g_badlionLogPath = path;
  save();
}

const std::string &Config::getLegacyBadlionLogPath() { return g_legacyBadlionLogPath; }
void Config::setLegacyBadlionLogPath(const std::string &path) {
  g_legacyBadlionLogPath = path;
  save();
}

int Config::getPingDisplayMode() { return g_pingDisplayMode; }
void Config::setPingDisplayMode(int mode) {
  g_pingDisplayMode = mode;
  save();
}

bool Config::isTagsEnabled() { return g_tagsEnabled; }
void Config::setTagsEnabled(bool enabled) {
  g_tagsEnabled = enabled;
  save();
}
const std::string &Config::getActiveTagService() { return g_activeTagService; }
void Config::setActiveTagService(const std::string &service) {
  g_activeTagService = service;
  save();
}
bool Config::isMuteTagAlertsEnabled() { return g_muteTagAlertsEnabled; }
void Config::setMuteTagAlertsEnabled(bool enabled) {
  g_muteTagAlertsEnabled = enabled;
  save();
}
bool Config::isMuteSelfTagAlertsEnabled() { return g_muteSelfTagAlertsEnabled; }
bool Config::isMuteTeamTagAlertsEnabled() { return g_muteTeamTagAlertsEnabled; }
void Config::setMuteTeamTagAlertsEnabled(bool enabled) {
  if (g_muteTeamTagAlertsEnabled == enabled) return;
  g_muteTeamTagAlertsEnabled = enabled;
  save();
}
void Config::setMuteSelfTagAlertsEnabled(bool enabled) {
  g_muteSelfTagAlertsEnabled = enabled;
  save();
}
const std::vector<std::string> &Config::getMutedTagPlayers() {
  return g_mutedTagPlayers;
}
void Config::addMutedTagPlayer(const std::string &name) {
  if (name.empty()) return;
  std::string lowerName = name;
  for (auto &c : lowerName) c = std::tolower(c);
  for (const auto &p : g_mutedTagPlayers) {
    std::string lp = p;
    for (auto &c : lp) c = std::tolower(c);
    if (lp == lowerName) return;
  }
  g_mutedTagPlayers.push_back(name);
  save();
}
void Config::removeMutedTagPlayer(const std::string &name) {
  std::string lowerName = name;
  for (auto &c : lowerName) c = std::tolower(c);
  for (auto it = g_mutedTagPlayers.begin(); it != g_mutedTagPlayers.end(); ++it) {
    std::string lp = *it;
    for (auto &c : lp) c = std::tolower(c);
    if (lp == lowerName) {
      g_mutedTagPlayers.erase(it);
      save();
      break;
    }
  }
}
const std::string &Config::getClickGuiTheme() { return g_clickGuiTheme; }
void Config::setClickGuiTheme(const std::string &theme) {
  g_clickGuiTheme = theme;
  save();
}

const std::string &Config::getClickGuiLayout() { return g_clickGuiLayout; }
void Config::setClickGuiLayout(const std::string &layout) {
  g_clickGuiLayout = layout;
  save();
}
float Config::getClickGuiX() { return g_clickGuiX; }
float Config::getClickGuiY() { return g_clickGuiY; }
float Config::getClickGuiWidth() { return g_clickGuiWidth; }
float Config::getClickGuiHeight() { return g_clickGuiHeight; }
void Config::setClickGuiBounds(float x, float y, float width, float height) {
  x = std::clamp(x, -4096.0f, 4096.0f);
  y = std::clamp(y, -4096.0f, 4096.0f);
  width = std::clamp(width, 640.0f, 1920.0f);
  height = std::clamp(height, 520.0f, 1200.0f);
  if (g_clickGuiX == x && g_clickGuiY == y && g_clickGuiWidth == width &&
      g_clickGuiHeight == height)
    return;
  g_clickGuiX = x;
  g_clickGuiY = y;
  g_clickGuiWidth = width;
  g_clickGuiHeight = height;
  save();
}
const std::string &Config::getLayoutBData() { return g_layoutBData; }
void Config::setLayoutBData(const std::string &data) {
  g_layoutBData = data;
  save();
}
const std::string &Config::getBedwarsSettingsData() {
  return g_bedwarsSettingsData;
}
void Config::setBedwarsSettingsData(const std::string &data) {
  g_bedwarsSettingsData = data;
  save();
}

bool Config::isLiquidGlassWiggleEnabled() { return g_liquidGlassWiggle; }
void Config::setLiquidGlassWiggleEnabled(bool enabled) {
  g_liquidGlassWiggle = enabled;
  save();
}

bool Config::isLiquidGlassGlowEnabled() { return g_liquidGlassGlow; }
void Config::setLiquidGlassGlowEnabled(bool enabled) {
  g_liquidGlassGlow = enabled;
  save();
}

float Config::getLiquidGlassRefractStrength() { return g_liquidGlassRefractStrength; }
void Config::setLiquidGlassRefractStrength(float str) {
  g_liquidGlassRefractStrength = str;
  save();
}

float Config::getLiquidGlassEdgeWidth() { return g_liquidGlassEdgeWidth; }
void Config::setLiquidGlassEdgeWidth(float w) {
  g_liquidGlassEdgeWidth = w;
  save();
}

float Config::getLiquidGlassCardEdgeWidth() { return g_liquidGlassCardEdgeWidth; }
void Config::setLiquidGlassCardEdgeWidth(float w) {
  g_liquidGlassCardEdgeWidth = w;
  save();
}

float Config::getLiquidGlassDarkness() { return g_liquidGlassDarkness; }
void Config::setLiquidGlassDarkness(float d) {
  g_liquidGlassDarkness = d;
  save();
}

bool Config::isChatBypasserEnabled() { return g_chatBypasserEnabled; }
void Config::setChatBypasserEnabled(bool enabled) {
  g_chatBypasserEnabled = enabled;
  save();
}

bool Config::isDebugEnabled(DebugCategory cat) {
  if (g_debugGlobal)
    return true;
  return false;
}

void Config::setDebugEnabled(DebugCategory cat, bool enabled) {
  switch (cat) {
  case DebugCategory::General:
    g_debugGeneral = enabled;
    break;
  case DebugCategory::GameDetection:
    g_debugGameDetection = enabled;
    break;
  case DebugCategory::Urchin:
    g_debugUrchin = enabled;
    break;
  case DebugCategory::Seraph:
    g_debugSeraph = enabled;
    break;
  case DebugCategory::GUI:
    g_debugGUI = enabled;
    break;
  }
  save();
}

bool Config::isGlobalDebugEnabled() { return g_debugGlobal; }
void Config::setGlobalDebugEnabled(bool enabled) {
  g_debugGlobal = enabled;
  save();
}

bool Config::isDiscordRpcEnabled() { return g_discordRpcEnabled; }
void Config::setDiscordRpcEnabled(bool enabled) {
  g_discordRpcEnabled = enabled;
  save();
}
const std::string &Config::getDiscordAppId() { return g_discordAppId; }
void Config::setDiscordAppId(const std::string &id) {
  g_discordAppId = id;
  save();
}

std::string Config::getSpoofIp() { return g_spoofIp; }
void Config::setSpoofIp(const std::string& ip) {
  g_spoofIp = ip;
  save();
}

bool Config::isOvShowStar() { return g_ovShowStar; }
void Config::setOvShowStar(bool b) {
  g_ovShowStar = b;
  save();
}
bool Config::isOvShowFk() { return g_ovShowFk; }
void Config::setOvShowFk(bool b) {
  g_ovShowFk = b;
  save();
}
bool Config::isOvShowFkdr() { return g_ovShowFkdr; }
void Config::setOvShowFkdr(bool b) {
  g_ovShowFkdr = b;
  save();
}
bool Config::isOvShowWins() { return g_ovShowWins; }
void Config::setOvShowWins(bool b) {
  g_ovShowWins = b;
  save();
}
bool Config::isOvShowWlr() { return g_ovShowWlr; }
void Config::setOvShowWlr(bool b) {
  g_ovShowWlr = b;
  save();
}
bool Config::isOvShowWs() { return g_ovShowWs; }
void Config::setOvShowWs(bool b) {
  g_ovShowWs = b;
  save();
}
bool Config::isOvShowKills() { return g_ovShowKills; }
void Config::setOvShowKills(bool b) {
  g_ovShowKills = b;
  save();
}
bool Config::isOvShowKdr() { return g_ovShowKdr; }
void Config::setOvShowKdr(bool b) {
  g_ovShowKdr = b;
  save();
}
bool Config::isOvShowBeds() { return g_ovShowBeds; }
void Config::setOvShowBeds(bool b) {
  g_ovShowBeds = b;
  save();
}
bool Config::isOvShowBlr() { return g_ovShowBlr; }
void Config::setOvShowBlr(bool b) {
  g_ovShowBlr = b;
  save();
}
bool Config::isOvShowPing() { return g_ovShowPing; }
void Config::setOvShowPing(bool b) {
  g_ovShowPing = b;
  save();
}
bool Config::isOvEnabled() { return g_ovEnabled; }
void Config::setOvEnabled(bool b) {
  if (g_ovEnabled == b) return;
  g_ovEnabled = b;
  save();
}
float Config::getOvOpacity() { return g_ovOpacity; }
void Config::setOvOpacity(float v) {
  v = v < 0.2f ? 0.2f : (v > 1.0f ? 1.0f : v);
  if (g_ovOpacity == v) return;
  g_ovOpacity = v;
  save();
}
float Config::getOvPosX() { return g_ovPosX; }
float Config::getOvPosY() { return g_ovPosY; }
void Config::setOvPos(float fx, float fy) {
  fx = fx < 0.0f ? 0.0f : (fx > 1.0f ? 1.0f : fx);
  fy = fy < 0.0f ? 0.0f : (fy > 1.0f ? 1.0f : fy);
  if (g_ovPosX == fx && g_ovPosY == fy) return;
  g_ovPosX = fx;
  g_ovPosY = fy;
  save();
}
float Config::getOvScale() { return g_ovScale; }
void Config::setOvScale(float v) {
  v = v < 0.7f ? 0.7f : (v > 1.5f ? 1.5f : v);
  if (g_ovScale == v) return;
  g_ovScale = v;
  save();
}
const std::string &Config::getUiFont() { return g_uiFont; }
bool Config::isClickGuiBgGlow() { return g_clickGuiBgGlow; }
DWORD Config::getClickGuiBgColor() { return g_clickGuiBgColor; }
void Config::setClickGuiBgColor(DWORD color) {
  if (g_clickGuiBgColor == color) return;
  g_clickGuiBgColor = color;
  save();
}
void Config::setClickGuiBgGlow(bool b) {
  if (g_clickGuiBgGlow == b) return;
  g_clickGuiBgGlow = b;
  save();
}
void Config::setUiFont(const std::string &family) {
  if (family.empty() || g_uiFont == family) return;
  g_uiFont = family;
  save();
}
float Config::getClickGuiScale() { return g_clickGuiScale; }
void Config::setClickGuiScale(float v) {
  v = v < 0.8f ? 0.8f : (v > 1.5f ? 1.5f : v);
  if (g_clickGuiScale == v) return;
  g_clickGuiScale = v;
  save();
}
bool Config::isOvCompact() { return g_ovCompact; }
void Config::setOvCompact(bool b) {
  if (g_ovCompact == b) return;
  g_ovCompact = b;
  save();
}
bool Config::isOvShowTags() { return g_ovShowTags; }
void Config::setOvShowTags(bool b) {
  g_ovShowTags = b;
  save();
}

bool Config::isProShowStar() { return g_proShowStar; }
void Config::setProShowStar(bool b) {
  g_proShowStar = b;
  save();
}
bool Config::isProShowFk() { return g_proShowFk; }
void Config::setProShowFk(bool b) {
  g_proShowFk = b;
  save();
}
bool Config::isProShowFkdr() { return g_proShowFkdr; }
void Config::setProShowFkdr(bool b) {
  g_proShowFkdr = b;
  save();
}
bool Config::isProShowWins() { return g_proShowWins; }
void Config::setProShowWins(bool b) {
  g_proShowWins = b;
  save();
}
bool Config::isProShowWlr() { return g_proShowWlr; }
void Config::setProShowWlr(bool b) {
  g_proShowWlr = b;
  save();
}
bool Config::isProShowWs() { return g_proShowWs; }
void Config::setProShowWs(bool b) {
  g_proShowWs = b;
  save();
}
bool Config::isProShowKills() { return g_proShowKills; }
void Config::setProShowKills(bool b) {
  g_proShowKills = b;
  save();
}
bool Config::isProShowKdr() { return g_proShowKdr; }
void Config::setProShowKdr(bool b) {
  g_proShowKdr = b;
  save();
}
bool Config::isProShowBeds() { return g_proShowBeds; }
void Config::setProShowBeds(bool b) {
  g_proShowBeds = b;
  save();
}
bool Config::isProShowBlr() { return g_proShowBlr; }
void Config::setProShowBlr(bool b) {
  g_proShowBlr = b;
  save();
}
bool Config::isProShowPing() { return g_proShowPing; }
void Config::setProShowPing(bool b) {
  g_proShowPing = b;
  save();
}
bool Config::isProShowTags() { return g_proShowTags; }
void Config::setProShowTags(bool b) {
  g_proShowTags = b;
  save();
}
bool Config::isProShowHp() { return g_proShowHp; }
void Config::setProShowHp(bool b) {
  g_proShowHp = b;
  save();
}

// aliases
bool Config::isShowStar() { return isOvShowStar(); }
void Config::setShowStar(bool b) { setOvShowStar(b); }
bool Config::isShowFk() { return isOvShowFk(); }
void Config::setShowFk(bool b) { setOvShowFk(b); }
bool Config::isShowFkdr() { return isOvShowFkdr(); }
void Config::setShowFkdr(bool b) { setOvShowFkdr(b); }
bool Config::isShowWins() { return isOvShowWins(); }
void Config::setShowWins(bool b) { setOvShowWins(b); }
bool Config::isShowWlr() { return isOvShowWlr(); }
void Config::setShowWlr(bool b) { setOvShowWlr(b); }
bool Config::isShowWs() { return isOvShowWs(); }
void Config::setShowWs(bool b) { setOvShowWs(b); }
bool Config::isShowKills() { return isOvShowKills(); }
void Config::setShowKills(bool b) { setOvShowKills(b); }
bool Config::isShowKdr() { return isOvShowKdr(); }
void Config::setShowKdr(bool b) { setOvShowKdr(b); }
bool Config::isShowBeds() { return isOvShowBeds(); }
void Config::setShowBeds(bool b) { setOvShowBeds(b); }
bool Config::isShowBlr() { return isOvShowBlr(); }
void Config::setShowBlr(bool b) { setOvShowBlr(b); }
bool Config::isShowPing() { return isOvShowPing(); }
void Config::setShowPing(bool b) { setOvShowPing(b); }

bool Config::isTechEnabled() { return g_techEnabled; }
void Config::setTechEnabled(bool enabled) {
  g_techEnabled = enabled;
  save();
}
float Config::getTechX() { return g_techX; }
void Config::setTechX(float x) {
  g_techX = x;
  save();
}
float Config::getTechY() { return g_techY; }
void Config::setTechY(float y) {
  g_techY = y;
  save();
}

bool Config::isCommandsEnabled() { return g_commandsEnabled; }
void Config::setCommandsEnabled(bool enabled) {
  g_commandsEnabled = enabled;
  save();
}

bool Config::isTeamReportEnabled() { return g_teamReportEnabled; }
void Config::setTeamReportEnabled(bool enabled) {
  g_teamReportEnabled = enabled;
  save();
}
const std::string &Config::getTeamReportChannel() {
  return g_teamReportChannel;
}
void Config::setTeamReportChannel(const std::string &channel) {
  g_teamReportChannel = channel;
  save();
}

bool Config::isPreGameChatStatsEnabled() { return g_preGameChatStatsEnabled; }
void Config::setPreGameChatStatsEnabled(bool enabled) {
  g_preGameChatStatsEnabled = enabled;
  save();
}

bool Config::isLobbyMentionStatsEnabled() { return g_lobbyMentionStatsEnabled; }
void Config::setLobbyMentionStatsEnabled(bool enabled) {
  g_lobbyMentionStatsEnabled = enabled;
  save();
}

bool Config::isChatStatsEnabled() { return g_chatStatsEnabled; }
void Config::setChatStatsEnabled(bool enabled) {
  g_chatStatsEnabled = enabled;
  save();
}
const std::string &Config::getChatStatsFormat() { return g_chatStatsFormat; }
void Config::setChatStatsFormat(const std::string &format) {
  g_chatStatsFormat = format;
  save();
}

const std::string &Config::getChatStatsStyle() { return g_chatStatsStyle; }
void Config::setChatStatsStyle(const std::string &style) {
  g_chatStatsStyle = style;
  save();
}

bool Config::isSmartChatBypassEnabled() { return g_smartChatBypassEnabled; }
void Config::setSmartChatBypassEnabled(bool enabled) {
  g_smartChatBypassEnabled = enabled;
  save();
}

bool Config::isBetterTabModeEnabled() { return g_betterTabModeEnabled; }
void Config::setBetterTabModeEnabled(bool enabled) {
  g_betterTabModeEnabled = enabled;
  save();
}
bool Config::isBetterTabCompact() { return g_betterTabCompact; }
void Config::setBetterTabCompact(bool compact) {
  g_betterTabCompact = compact;
  save();
}
float Config::getBetterTabX() { return g_betterTabX; }
void Config::setBetterTabX(float x) {
  g_betterTabX = x;
  save();
}
float Config::getBetterTabY() { return g_betterTabY; }
void Config::setBetterTabY(float y) {
  g_betterTabY = y;
  save();
}
float Config::getBetterTabScale() { return g_betterTabScale; }
void Config::setBetterTabScale(float scale) {
  g_betterTabScale = scale;
  save();
}
DWORD Config::getBetterTabBgColor() { return g_betterTabBgColor; }
void Config::setBetterTabBgColor(DWORD color) {
  g_betterTabBgColor = color & 0x00FFFFFF;
  save();
}
bool Config::isBetterTabTitleEnabled() { return g_betterTabTitleEnabled; }
void Config::setBetterTabTitleEnabled(bool enabled) {
  g_betterTabTitleEnabled = enabled;
  save();
}
const std::string &Config::getBetterTabTitle() { return g_betterTabTitle; }
void Config::setBetterTabTitle(const std::string &title) {
  g_betterTabTitle = title;
  save();
}

float Config::getBetterTabBgAlpha() { return g_betterTabBgAlpha; }
void Config::setBetterTabBgAlpha(float alpha) {
  g_betterTabBgAlpha = std::clamp(alpha, 0.0f, 1.0f);
  save();
}

const std::string &Config::getCommandPrefix() { return g_commandPrefix; }
void Config::setCommandPrefix(const std::string &prefix) {
  g_commandPrefix = prefix;
  save();
}

bool Config::isForgeEnvironment() {
  static bool checked = false;
  static bool forge = false;
  if (!checked) {
    JNIEnv *env = lc->getEnv();
    if (env) {
      jclass forgeCls =
          env->FindClass("net/minecraftforge/common/MinecraftForge");
      if (forgeCls) {
        forge = true;
        env->DeleteLocalRef(forgeCls);
      }
      if (env->ExceptionCheck())
        env->ExceptionClear();
    }
    checked = true;
  }
  return forge;
}

bool Config::isAnticheatEnabled() { return g_anticheatEnabled; }
void Config::setAnticheatEnabled(bool e) {
  g_anticheatEnabled = e;
  save();
}
bool Config::isAnticheatNoSlowEnabled() { return g_anticheatNoSlowEnabled; }
void Config::setAnticheatNoSlowEnabled(bool e) {
  g_anticheatNoSlowEnabled = e;
  save();
}
bool Config::isAnticheatAutoBlockEnabled() {
  return g_anticheatAutoBlockEnabled;
}
void Config::setAnticheatAutoBlockEnabled(bool e) {
  g_anticheatAutoBlockEnabled = e;
  save();
}
bool Config::isAnticheatEagleEnabled() { return g_anticheatEagleEnabled; }
void Config::setAnticheatEagleEnabled(bool e) {
  g_anticheatEagleEnabled = e;
  save();
}
bool Config::isAnticheatScaffoldEnabled() { return g_anticheatScaffoldEnabled; }
void Config::setAnticheatScaffoldEnabled(bool e) {
  g_anticheatScaffoldEnabled = e;
  save();
}
bool Config::isAnticheatCheckSelfEnabled() {
  return g_anticheatCheckSelfEnabled;
}
void Config::setAnticheatCheckSelfEnabled(bool e) {
  g_anticheatCheckSelfEnabled = e;
  save();
}
int Config::getAnticheatVl() { return g_anticheatVl; }
int Config::getAnticheatCheckVl(const char *check) {
  int v = 0;
  if (check) {
    if (strcmp(check, "NoSlow") == 0) v = g_anticheatVlNoSlow;
    else if (strcmp(check, "AutoBlock") == 0) v = g_anticheatVlAutoBlock;
    else if (strcmp(check, "Eagle") == 0) v = g_anticheatVlEagle;
    else if (strcmp(check, "Scaffold") == 0) v = g_anticheatVlScaffold;
  }
  return v > 0 ? v : g_anticheatVl;
}
void Config::setAnticheatVl(int vl) {
  g_anticheatVl = vl;
  save();
}
bool Config::isFpsBoostEnabled() { return g_fpsBoostEnabled; }
void Config::setFpsBoostEnabled(bool b) { g_fpsBoostEnabled = b; save(); }
bool Config::isFpsBoostEntityCull() { return g_fpsBoostEntityCull; }
void Config::setFpsBoostEntityCull(bool b) { g_fpsBoostEntityCull = b; save(); }
float Config::getFpsBoostEntityDistance() { return g_fpsBoostEntityDistance; }
void Config::setFpsBoostEntityDistance(float v) { g_fpsBoostEntityDistance = v; save(); }
bool Config::isFpsBoostTileCull() { return g_fpsBoostTileCull; }
void Config::setFpsBoostTileCull(bool b) { g_fpsBoostTileCull = b; save(); }
float Config::getFpsBoostTileDistance() { return g_fpsBoostTileDistance; }
void Config::setFpsBoostTileDistance(float v) { g_fpsBoostTileDistance = v; save(); }
bool Config::isFpsBoostOcclusion() { return g_fpsBoostOcclusion; }
void Config::setFpsBoostOcclusion(bool b) { g_fpsBoostOcclusion = b; save(); }
bool Config::isFpsBoostOcclusionPlayers() { return g_fpsBoostOcclusionPlayers; }
void Config::setFpsBoostOcclusionPlayers(bool b) { g_fpsBoostOcclusionPlayers = b; save(); }

int Config::getAnticheatCooldownSec() { return g_anticheatCooldownSec; }
void Config::setAnticheatCooldownSec(int s) {
  g_anticheatCooldownSec = s;
  save();
}

bool Config::isIrcEnabled() { return g_ircEnabled; }
void Config::setIrcEnabled(bool enabled) {
  g_ircEnabled = enabled;
  save();
}
bool Config::isIrcDingEnabled() { return g_ircDing; }
void Config::setIrcDingEnabled(bool enabled) {
  g_ircDing = enabled;
  save();
}
bool Config::isIrcMuted() { return g_ircMuted; }
void Config::setIrcMuted(bool muted) {
  g_ircMuted = muted;
  save();
}
bool Config::isIrcAppearOffline() { return g_ircAppearOffline; }
void Config::setIrcAppearOffline(bool offline) {
  g_ircAppearOffline = offline;
  save();
}
const std::string &Config::getIrcServerUrl() { return g_ircServerUrl; }
void Config::setIrcServerUrl(const std::string &url) {
  g_ircServerUrl = url;
  save();
}
const std::string &Config::getIrcRanksUrl() { return g_ircRanksUrl; }
void Config::setIrcRanksUrl(const std::string &url) {
  g_ircRanksUrl = url;
  save();
}
