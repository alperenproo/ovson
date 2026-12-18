#pragma once
#include "../Render/FontRenderer.h"
#include "../Services/Hypixel.h"
#include "../Services/SeraphService.h"
#include "../Services/UrchinService.h"
#include <Windows.h>
#include <atomic>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Render {
namespace ClickGUIState {

extern bool        s_open;
extern bool        s_init;
extern FontRenderer g_guiFont;
extern float       s_animAlpha;
extern float       s_targetAlpha;
extern float       s_openingScale;

extern float g_perfFps;
extern float g_perfGuiMs;
extern float g_perfGuiCpuMs;

extern int   s_activeTab;
extern int   s_targetTab;
extern float s_tabIndicatorY;
extern float s_contentSlide;
extern float s_contentAlpha;

extern bool s_lastLButton;
extern bool s_lastInsert;
extern bool s_lastBackspace;

extern std::string s_playerSearch;
extern std::string s_moduleSearch;
extern std::string s_apiKeyInput;
extern std::string s_autoGGInput;
extern std::string s_urchinKeyInput;
extern std::string s_seraphKeyInput;
extern std::string s_auroraApiKeyInput;
extern std::string s_prefixInput;
extern std::string s_muteTagPlayerInput;
extern std::string s_nickRollTargetInput;
extern std::string s_profileNameInput;

extern bool s_typingSearch;
extern bool s_typingModuleSearch;
extern bool s_typingApiKey;
extern bool s_typingAutoGG;
extern bool s_typingUrchinKey;
extern bool s_typingSeraphKey;
extern bool s_typingAuroraApiKey;
extern bool s_typingPrefix;
extern bool s_typingMuteTagPlayer;
extern bool s_typingNickRollTarget;
extern bool s_typingProfileName;
extern bool s_inputSelected;
extern bool s_waitingForNickRollKey;

extern float s_scrollOffset;
extern float s_targetScroll;
extern float s_maxScroll;

extern bool  s_isDropdownOpen;
extern float s_dropdownAnim;
extern bool  s_isTagsDropdownOpen;
extern float s_tagsDropdownAnim;
extern bool  s_isSortOrderDropdownOpen;
extern float s_sortOrderDropdownAnim;
extern bool  s_isPingModeDropdownOpen;
extern float s_pingModeDropdownAnim;
extern bool  s_isColumnTargetDropdownOpen;
extern float s_columnTargetDropdownAnim;
extern bool  s_isSortColumnDropdownOpen;
extern float s_sortColumnDropdownAnim;
extern bool  s_isTabDisplayDropdownOpen;
extern float s_tabDisplayDropdownAnim;

extern float s_accentHue;     // 0..1
extern float s_accentSat;     // 0..1
extern float s_accentVal;     // 0..1
extern bool  s_accentDragSV;
extern bool  s_accentDragHue;
extern bool  s_accentInit;

extern int   s_colorSelectedStat;
extern bool  s_colorPickerOpen;
extern char  s_cpMinBuf[16];
extern char  s_cpMaxBuf[16];
extern int   s_cpMinLen;
extern int   s_cpMaxLen;
extern int   s_cpEditingField;  // 0=none, 1=min, 2=max
extern int   s_cpEditRangeIdx;  // -1 = new, >=0 = editing existing

extern int                                    s_columnTargetMode;
extern Hypixel::PlayerStats                   s_lookupResult;
extern bool                                   s_hasLookup;
extern bool                                   s_searching;
extern std::string                            s_lookupName;
extern std::optional<Urchin::PlayerTags>      s_lookupUrchinTags;
extern std::optional<Seraph::PlayerTags>      s_lookupSeraphTags;
extern std::optional<Urchin::MonthlyStats>    s_lookupUrchinMonthly;
extern std::atomic<bool>                      s_tagsFetched;
extern GLuint                                 s_lookupSkinTexId;
extern int                                    s_lookupSkinTexW;
extern int                                    s_lookupSkinTexH;
extern float                                  s_skinYaw;
extern float                                  s_skinPitch;
extern bool                                   s_skinDragging;
extern float                                  s_lastDragX;
extern float                                  s_lastDragY;
extern bool                                   s_skinIsSlim;
extern std::string                            s_lookupSkinUuid;
extern std::atomic<bool>                      s_skinLoading;
extern std::vector<uint8_t>                   s_skinPendingData;
extern int                                    s_skinPendingW;
extern int                                    s_skinPendingH;
extern std::atomic<bool>                      s_skinPendingReady;
extern GLuint                                 s_lookupCapeTexId;
extern std::vector<uint8_t>                   s_capePendingData;  // empty = no cape
extern int                                    s_capePendingW;
extern int                                    s_capePendingH;
extern std::atomic<bool>                      s_capePendingReady;
extern GLuint                                 s_lookupHeadTexId;
extern std::vector<uint8_t>                   s_headPendingData;
extern int                                    s_headPendingW;
extern int                                    s_headPendingH;
extern std::atomic<bool>                      s_headPendingReady;
bool isTypingNative();
void stopTyping();
void triggerPlayerSearch(const std::string &searchName);

extern float g_x;
extern float g_y;
extern float g_w;
extern float g_h;
extern bool  s_dragging;
extern float s_dragOffsetX;
extern float s_dragOffsetY;
extern bool  s_waitingForKey;
extern bool  s_waitingForUninjectKey;
extern void *s_waitingPluginKeybind;
extern void *s_openPluginColor;

struct SwitchAnim {
  float currX = 0.0f;
  float targetX = 0.0f;
};
extern SwitchAnim s_switches[50];

} // namespace ClickGUIState
} // namespace Render

