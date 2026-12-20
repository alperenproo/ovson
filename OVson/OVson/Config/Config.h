#pragma once
#include <string>
#include <utility>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

namespace Config {
bool initialize(HMODULE selfModule);
HMODULE getModuleHandle();
std::string getDataDirectory();
void update();
bool save();
std::string exportConfigText();
std::string exportConfigToFile();
bool importConfigText(const std::string &json, std::string *error = nullptr);
bool importConfigFromFile(const std::string &path, std::string *error = nullptr);
std::string getProfilesDirectory();
std::vector<std::string> listProfiles();
bool saveProfile(const std::string &name);
bool loadProfile(const std::string &name, std::string *error = nullptr);
bool deleteProfile(const std::string &name);
bool saveNow();
const std::string &getApiKey();
void setApiKey(const std::string &key);

bool isKeylessModeEnabled();
void setKeylessModeEnabled(bool enabled);

// overlay mode: "gui", "chat", "invisible"
const std::string &getOverlayMode();
void setOverlayMode(const std::string &mode);

bool isAutoGGEnabled();
void setAutoGGEnabled(bool enabled);
const std::string &getAutoGGMessage();
void setAutoGGMessage(const std::string &msg);

bool isTabEnabled();
void setTabEnabled(bool enabled);

bool isBetterTabModeEnabled();
void setBetterTabModeEnabled(bool enabled);

bool isBetterTabCompact();
void setBetterTabCompact(bool compact);

float getBetterTabX();
void setBetterTabX(float x);
float getBetterTabY();
void setBetterTabY(float y);
float getBetterTabScale();
void setBetterTabScale(float scale);

DWORD getBetterTabBgColor();
void setBetterTabBgColor(DWORD color);
float getBetterTabBgAlpha();
void setBetterTabBgAlpha(float alpha);
// the line above the BetterTab table: shown or not, and its text
bool isBetterTabTitleEnabled();
void setBetterTabTitleEnabled(bool enabled);
const std::string &getBetterTabTitle();
void setBetterTabTitle(const std::string &title);

bool isPreGameChatStatsEnabled();
void setPreGameChatStatsEnabled(bool enabled);

bool isLobbyMentionStatsEnabled();
void setLobbyMentionStatsEnabled(bool enabled);

bool isChatStatsEnabled();
void setChatStatsEnabled(bool enabled);
const std::string &getChatStatsFormat();
void setChatStatsFormat(const std::string &format);
const std::string &getChatStatsStyle();
void setChatStatsStyle(const std::string &style);

const std::string &getLunarLogPath();
void setLunarLogPath(const std::string &path);

const std::string &getBadlionLogPath();
void setBadlionLogPath(const std::string &path);

const std::string &getLegacyBadlionLogPath();
void setLegacyBadlionLogPath(const std::string &path);

const std::string &getSortMode(); // General sort metric (Stars, FKDR, etc.)
void setSortMode(const std::string &mode);

const std::string &getTabDisplayMode(); // What stat shows in Tab
void setTabDisplayMode(const std::string &mode);

bool isTabSortDescending();
void setTabSortDescending(bool desc);

bool isDebugging();
void setDebugging(bool enabled);

bool isNickedBypass();
void setNickedBypass(bool enabled);

bool isMojangCapeEnabled();
void setMojangCapeEnabled(bool enabled);
int getMojangCapeStyle();
void setMojangCapeStyle(int style);
bool isMojangCapeOnlyNicked();
void setMojangCapeOnlyNicked(bool onlyNicked);

bool isRawMouseFixEnabled();
void setRawMouseFixEnabled(bool enabled);

bool isBlockHitSoundEnabled();
void setBlockHitSoundEnabled(bool enabled);
bool isBlockHitSoundDebugEnabled();
void setBlockHitSoundDebugEnabled(bool enabled);
const std::string &getBlockHitSoundSource();
void setBlockHitSoundSource(const std::string &source);
const std::string &getBlockHitSoundFilename();
void setBlockHitSoundFilename(const std::string &filename);
float getBlockHitSoundVolume();
void setBlockHitSoundVolume(float volumePercent);
bool isBlockHitWaitForServerEnabled();
void setBlockHitWaitForServerEnabled(bool enabled);
bool isMediaOverlayEnabled();
void setMediaOverlayEnabled(bool enabled);
float getMediaOverlayX();
void setMediaOverlayX(float x);
float getMediaOverlayY();
void setMediaOverlayY(float y);
float getMediaOverlayScale();
void setMediaOverlayScale(float scale);
int getMediaOverlayLayout();
void setMediaOverlayLayout(int layout);
unsigned long getMediaOverlayBgColor();
void setMediaOverlayBgColor(unsigned long rgb);
unsigned long getMediaOverlayAccentColor();
void setMediaOverlayAccentColor(unsigned long rgb);
unsigned long getMediaOverlayTextColor();
void setMediaOverlayTextColor(unsigned long rgb);
float getMediaOverlayOpacity();
void setMediaOverlayOpacity(float opacity);
float getMediaOverlayCorner();
void setMediaOverlayCorner(float radius);
bool isMediaOverlayArtEnabled();
void setMediaOverlayArtEnabled(bool enabled);
bool isMediaOverlayAlbumColors();   // tint from the album art
void setMediaOverlayAlbumColors(bool enabled);

bool isMuteOwnStepsEnabled();
void setMuteOwnStepsEnabled(bool enabled);
bool isBowDistanceEnabled();
void setBowDistanceEnabled(bool enabled);
bool isPreventBowDropEnabled();
void setPreventBowDropEnabled(bool enabled);
bool isSteadyShopClicksEnabled();
void setSteadyShopClicksEnabled(bool enabled);

int getNickScoreThreshold();
void setNickScoreThreshold(int threshold);
bool isNickRollEnabled();
void setNickRollEnabled(bool enabled);
bool isNickScorePingEnabled();
void setNickScorePingEnabled(bool enabled);
bool isNickScoreAlertEveryEnabled();
void setNickScoreAlertEveryEnabled(bool enabled);
bool isNickRollLogAllEnabled();
void setNickRollLogAllEnabled(bool enabled);

bool isTeamColoredHitboxesEnabled();
void setTeamColoredHitboxesEnabled(bool enabled);
bool isTeamHitboxesFilled();
void setTeamHitboxesFilled(bool filled);
bool isNickRollAutoRerollEnabled();
void setNickRollAutoRerollEnabled(bool enabled);
int getNickRollRerollDelayMs();
void setNickRollRerollDelayMs(int milliseconds);
int getNickRollRerollCap();
void setNickRollRerollCap(int cap);
int getNickRollToggleKey();
void setNickRollToggleKey(int virtualKey);
const std::string &getNickRollTargetWord();
void setNickRollTargetWord(const std::string &targetWord);
bool isNickRollLimboRecoveryEnabled();
void setNickRollLimboRecoveryEnabled(bool enabled);
int getNickRollLobbySwapInterval();
void setNickRollLobbySwapInterval(int interval);

// click gui settings
int getClickGuiKey();
void setClickGuiKey(int key);
int getUninjectKey();
void setUninjectKey(int key);
bool isUninjectKeyEnabled();
void setUninjectKeyEnabled(bool enabled);
void suppressUninjectCheck();     // suppress for 1 second after key assignment
bool isUninjectCheckSuppressed(); // true while suppression is active

bool isNotificationsEnabled();
void setNotificationsEnabled(bool enabled);

bool isClickGuiOn();
void setClickGuiOn(bool on);

// commands toggle
bool isCommandsEnabled();
void setCommandsEnabled(bool enabled);

// theme customization
DWORD getThemeColor();
void setThemeColor(DWORD color);
void setThemeColorLive(DWORD color); // no disk write (chroma)

bool isChromaEnabled();
void setChromaEnabled(bool enabled);

float getChromaSpeed();
void setChromaSpeed(float speed);

// motion blur (gonna make this work one day) (DID ITTTTT)
bool isMotionBlurEnabled();
void setMotionBlurEnabled(bool enabled);
float getMotionBlurAmount();
void setMotionBlurAmount(float amount);
int getMotionBlurMode();          // 0 camera, 1 trail, 2 both
void setMotionBlurMode(int mode);
int getMotionBlurQuality();       // 0 low, 1 medium, 2 high
void setMotionBlurQuality(int quality);
int getMotionBlurTrailBlend();    // phosphor: 0 smooth, 1 bright, 2 soft
void setMotionBlurTrailBlend(int blend);
// the held item: kept sharp, or its own trail strength (0..1)
bool isMotionBlurKeepHandSharp();
void setMotionBlurKeepHandSharp(bool keep);
float getMotionBlurHandAmount();
void setMotionBlurHandAmount(float amount);

bool isNameTagsEnabled();
void setNameTagsEnabled(bool enabled);

std::vector<std::pair<std::string, bool>> getNameTagStats();
void setNameTagStats(const std::vector<std::pair<std::string, bool>> &stats);

// tags general
bool isTagsEnabled();
void setTagsEnabled(bool enabled);
const std::string &getActiveTagService();
void setActiveTagService(const std::string &service);
bool isMuteTagAlertsEnabled();
void setMuteTagAlertsEnabled(bool enabled);
const std::vector<std::string> &getMutedTagPlayers();
void addMutedTagPlayer(const std::string &name);
void removeMutedTagPlayer(const std::string &name);
bool isMuteSelfTagAlertsEnabled();
void setMuteSelfTagAlertsEnabled(bool enabled);
bool isMuteTeamTagAlertsEnabled();
void setMuteTeamTagAlertsEnabled(bool enabled);

const std::string &getClickGuiTheme();
void setClickGuiTheme(const std::string &theme);
const std::string &getClickGuiLayout();
void setClickGuiLayout(const std::string &layout);
float getClickGuiX();
float getClickGuiY();
float getClickGuiWidth();
float getClickGuiHeight();
void setClickGuiBounds(float x, float y, float width, float height);
const std::string &getLayoutBData();
void setLayoutBData(const std::string &data);
const std::string &getBedwarsSettingsData();
void setBedwarsSettingsData(const std::string &data);

bool isLiquidGlassWiggleEnabled();
void setLiquidGlassWiggleEnabled(bool enabled);

bool isLiquidGlassGlowEnabled();
void setLiquidGlassGlowEnabled(bool enabled);

float getLiquidGlassRefractStrength();
void setLiquidGlassRefractStrength(float str);

float getLiquidGlassEdgeWidth();
void setLiquidGlassEdgeWidth(float w);

float getLiquidGlassCardEdgeWidth();
void setLiquidGlassCardEdgeWidth(float w);

float getLiquidGlassDarkness();
void setLiquidGlassDarkness(float d);

bool isChatBypasserEnabled();
void setChatBypasserEnabled(bool enabled);

bool isSmartChatBypassEnabled();
void setSmartChatBypassEnabled(bool enabled);

// overlay
bool isOvShowStar();
void setOvShowStar(bool show);
bool isOvShowFk();
void setOvShowFk(bool show);
bool isOvShowFkdr();
void setOvShowFkdr(bool show);
bool isOvShowWins();
void setOvShowWins(bool show);
bool isOvShowWlr();
void setOvShowWlr(bool show);
bool isOvShowWs();
void setOvShowWs(bool show);
bool isOvShowKills();
void setOvShowKills(bool show);
bool isOvShowKdr();
void setOvShowKdr(bool show);
bool isOvShowBeds();
void setOvShowBeds(bool show);
bool isOvShowBlr();
void setOvShowBlr(bool show);
bool isOvShowPing();
void setOvShowPing(bool show);
// stats overlay: persisted on/off + appearance
bool isOvEnabled();
void setOvEnabled(bool enabled);
float getOvOpacity();          // 0.2 - 1.0 background opacity
void setOvOpacity(float v);
float getOvScale();            // 0.7 - 1.5 UI scale
void setOvScale(float v);
bool isOvCompact();            // tighter rows
const std::string &getUiFont();
void setUiFont(const std::string &family);
float getClickGuiScale();      // 0.8 - 1.5 ClickGUI interface scale
void setClickGuiScale(float v);
bool isClickGuiBgGlow();       // purple backdrop behind the ClickGUI panel
void setClickGuiBgGlow(bool b);
DWORD getClickGuiBgColor();    // 0 = default purple/blue/pink palette
void setClickGuiBgColor(DWORD color);
void setOvCompact(bool b);
float getOvPosX();
float getOvPosY();
void setOvPos(float fx, float fy);
bool isOvShowTags();
void setOvShowTags(bool show);

// bettertab
bool isProShowStar();
void setProShowStar(bool show);
bool isProShowFk();
void setProShowFk(bool show);
bool isProShowFkdr();
void setProShowFkdr(bool show);
bool isProShowWins();
void setProShowWins(bool show);

std::string getSpoofIp();
void setSpoofIp(const std::string& ip);
bool isProShowWlr();
void setProShowWlr(bool show);
bool isProShowWs();
void setProShowWs(bool show);
bool isProShowKills();
void setProShowKills(bool show);
bool isProShowKdr();
void setProShowKdr(bool show);
bool isProShowBeds();
void setProShowBeds(bool show);
bool isProShowBlr();
void setProShowBlr(bool show);
bool isProShowPing();
void setProShowPing(bool show);
bool isProShowTags();
void setProShowTags(bool show);
bool isProShowHp();
void setProShowHp(bool show);

// deprecated
bool isShowStar();
void setShowStar(bool show);
bool isShowFk();
void setShowFk(bool show);
bool isShowFkdr();
void setShowFkdr(bool show);
bool isShowWins();
void setShowWins(bool show);
bool isShowWlr();
void setShowWlr(bool show);
bool isShowWs();
void setShowWs(bool show);
bool isShowKills();
void setShowKills(bool show);
bool isShowKdr();
void setShowKdr(bool show);
bool isShowBeds();
void setShowBeds(bool show);
bool isShowBlr();
void setShowBlr(bool show);
bool isShowPing();
void setShowPing(bool show);

// urchin tags
bool isUrchinEnabled();
void setUrchinEnabled(bool enabled);
const std::string &getUrchinApiKey();
void setUrchinApiKey(const std::string &key);

// seraph tags
bool isSeraphEnabled();
void setSeraphEnabled(bool enabled);
const std::string &getSeraphApiKey();
void setSeraphApiKey(const std::string &key);

// aurora API (number denicker)
const std::string &getAuroraApiKey();
void setAuroraApiKey(const std::string &key);
bool isNumberDenickerEnabled();
void setNumberDenickerEnabled(bool enabled);
int getPingDisplayMode();
void setPingDisplayMode(int mode);

// granular debugging
enum class DebugCategory {
  General,
  GameDetection,
  Urchin,
  Seraph,
  GUI
};

bool isDebugEnabled(DebugCategory cat);
void setDebugEnabled(DebugCategory cat, bool enabled);
bool isGlobalDebugEnabled();
void setGlobalDebugEnabled(bool enabled);
bool isDiscordRpcEnabled();
void setDiscordRpcEnabled(bool enabled);
const std::string &getDiscordAppId();
void setDiscordAppId(const std::string &id);

bool isTechEnabled();
void setTechEnabled(bool enabled);
float getTechX();
void setTechX(float x);
float getTechY();
void setTechY(float y);

// team stats
bool isTeamReportEnabled();
void setTeamReportEnabled(bool enabled);
const std::string &getTeamReportChannel();
void setTeamReportChannel(const std::string &channel);

const std::string &getCommandPrefix();
void setCommandPrefix(const std::string &prefix);

bool isForgeEnvironment();

// ac
bool isAnticheatEnabled();
void setAnticheatEnabled(bool e);
bool isAnticheatNoSlowEnabled();
void setAnticheatNoSlowEnabled(bool e);
bool isAnticheatAutoBlockEnabled();
void setAnticheatAutoBlockEnabled(bool e);
bool isAnticheatEagleEnabled();
void setAnticheatEagleEnabled(bool e);
bool isAnticheatScaffoldEnabled();
void setAnticheatScaffoldEnabled(bool e);
bool isAnticheatCheckSelfEnabled();
void setAnticheatCheckSelfEnabled(bool e);
int getAnticheatVl();
void setAnticheatVl(int vl);
int getAnticheatCheckVl(const char *check);
int getAnticheatCooldownSec();
void setAnticheatCooldownSec(int sec);

bool isFpsBoostEnabled();
void setFpsBoostEnabled(bool enabled);
bool isFpsBoostEntityCull();
void setFpsBoostEntityCull(bool enabled);
float getFpsBoostEntityDistance();
void setFpsBoostEntityDistance(float blocks);
bool isFpsBoostTileCull();
void setFpsBoostTileCull(bool enabled);
float getFpsBoostTileDistance();
void setFpsBoostTileDistance(float blocks);
bool isFpsBoostOcclusion();
void setFpsBoostOcclusion(bool enabled);
bool isFpsBoostOcclusionPlayers();
void setFpsBoostOcclusionPlayers(bool enabled);

// IRC
bool isIrcEnabled();
void setIrcEnabled(bool enabled);
bool isIrcDingEnabled();
void setIrcDingEnabled(bool enabled);
bool isIrcMuted();
void setIrcMuted(bool muted);
bool isIrcAppearOffline();
void setIrcAppearOffline(bool offline);
const std::string &getIrcServerUrl();
void setIrcServerUrl(const std::string &url);
const std::string &getIrcRanksUrl();
void setIrcRanksUrl(const std::string &url);
} // namespace Config
