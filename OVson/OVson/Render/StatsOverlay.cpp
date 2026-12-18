#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "StatsOverlay.h"
#include "../Config/Config.h"
#include "../Config/StatColors.h"
#include "../Java.h"
#include "../Logic/StatsTracker.h"
#include "../Services/Hypixel.h"
#include "../Services/SeraphService.h"
#include "../Services/UrchinService.h"
#include "../Utils/BedwarsPrestiges.h"
#include "../Utils/GlGuard.h"
#include "../Utils/Logger.h"
#include "../Utils/stb_image.h"
#include "../resource.h"
#include "FontRenderer.h"
#include "RenderUtils.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <gl/GL.h>
#include <iomanip>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

static std::ofstream g_overlayDebugLog;

bool StatsOverlay::s_initialized = false;
bool StatsOverlay::s_enabled = true;
bool StatsOverlay::s_lastInsertState = false;
GLuint StatsOverlay::s_displayList = 0;
bool StatsOverlay::s_dirty = true;
int StatsOverlay::s_lastStatsCount = 0;

void StatsOverlay::init() {
  s_initialized = true;
  s_enabled = Config::isOvEnabled();
}

void StatsOverlay::setEnabled(bool enabled) {
  s_enabled = enabled;
  Config::setOvEnabled(enabled);
}

bool StatsOverlay::isEnabled() { return Config::isOvEnabled(); }

void StatsOverlay::shutdown() {
  s_initialized = false;
}

static void writeOverlayLog(const char *msg) {
  if (!g_overlayDebugLog.is_open()) {
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    std::string exePath(path);
    size_t lastSlash = exePath.find_last_of("\\/");
    std::string dir = exePath.substr(0, lastSlash);
    std::string logPath = dir + "\\ovson_overlay_debug.txt";
    g_overlayDebugLog.open(logPath, std::ios::app);
  }
  if (g_overlayDebugLog.is_open()) {
    g_overlayDebugLog << msg << std::endl;
    g_overlayDebugLog.flush();
  }
}

namespace {

FontRenderer g_font;
bool s_rendering = false;

inline float alphaFloat(uint32_t argb, float masterAlpha) {
  float a = ((argb >> 24) & 0xFF) / 255.0f;
  if (a <= 0.001f)
    a = 1.0f;
  return a * masterAlpha;
}

inline uint32_t withAlpha(uint32_t argb, float masterAlpha) {
  float baseA = ((argb >> 24) & 0xFF) / 255.0f;
  if (baseA <= 0.001f)
    baseA = 1.0f;
  uint32_t finalA =
      static_cast<uint32_t>(std::clamp(baseA * masterAlpha, 0.004f, 1.0f) *
                                255.0f +
                            0.5f);
  return (finalA << 24) | (argb & 0x00FFFFFF);
}

inline uint32_t getThemeAccent() {
  uint32_t c = Config::getThemeColor();
  return (c & 0x00FFFFFF) ? (0xFF000000 | (c & 0x00FFFFFF)) : 0xFF5EEAD4;
}

inline uint32_t hsbToRgb(float hue, float sat, float val) {
  float r = 0.0f, g = 0.0f, b = 0.0f;
  if (sat <= 0.0f) {
    r = g = b = val;
  } else {
    float h = (hue - std::floor(hue)) * 6.0f;
    int i = (int)h;
    float f = h - (float)i;
    float p = val * (1.0f - sat);
    float q = val * (1.0f - sat * f);
    float t = val * (1.0f - sat * (1.0f - f));
    switch (i) {
    case 0: r = val; g = t;   b = p;   break;
    case 1: r = q;   g = val; b = p;   break;
    case 2: r = p;   g = val; b = t;   break;
    case 3: r = p;   g = val; b = q;   break;
    case 4: r = t;   g = p;   b = val; break;
    default:r = val; g = p;   b = q;   break;
    }
  }
  return 0xFF000000 | ((uint32_t)(r * 255.0f + 0.5f) << 16) |
         ((uint32_t)(g * 255.0f + 0.5f) << 8) |
         (uint32_t)(b * 255.0f + 0.5f);
}

inline std::string toUpperCopy(std::string s) {
  for (char &c : s)
    c = (char)std::toupper((unsigned char)c);
  return s;
}

inline std::string toLowerCopy(std::string s) {
  for (char &c : s)
    c = (char)std::tolower((unsigned char)c);
  return s;
}

std::string prestigeStarText(const Hypixel::PlayerStats &stats) {
  const std::string f = BedwarsStars::GetFormattedLevel(stats);
  std::string out;
  for (size_t i = 0; i < f.size(); ++i) {
    const unsigned char c = (unsigned char)f[i];
    if (c == 0xC2 && i + 2 < f.size() && (unsigned char)f[i + 1] == 0xA7) {
      out.append(f, i, 3);
      i += 2;
    } else if (c == 0xA7 && i + 1 < f.size()) {
      out.append(f, i, 2);
      i += 1;
    } else if (c >= '0' && c <= '9') {
      out.push_back((char)c);
    }
  }
  return out.empty() ? std::to_string(stats.bedwarsStar) : out;
}

std::string formatRatio(double r) {
  if (r < 0.0)
    return "0.00";
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.2f", r);
  return std::string(buf);
}

std::string formatCommas(int value) {
  if (value < 0)
    value = 0;
  std::string s = std::to_string(value);
  int insertPos = (int)s.length() - 3;
  while (insertPos > 0) {
    s.insert(insertPos, ",");
    insertPos -= 3;
  }
  return s;
}

uint32_t teamIndicatorColor(const std::string &team) {
  std::string t = toUpperCopy(team);
  if (t == "RED")       return 0xFFF43F5E;
  if (t == "BLUE")      return 0xFF2563EB;
  if (t == "GREEN")     return 0xFF10B981;
  if (t == "YELLOW")    return 0xFFFBBF24;
  if (t == "AQUA")      return 0xFF00E5FF;
  if (t == "WHITE")     return 0xFFF8FAFC;
  if (t == "PINK")      return 0xFFF472B6;
  if (t == "GRAY")      return 0xFF94A3B8;
  return 0xFF64748B;
}

uint32_t teamNameColor(const std::string &team) {
  std::string t = toUpperCopy(team);
  if (t == "RED")       return 0xFFFFA4B4;
  if (t == "BLUE")      return 0xFF93C5FD;
  if (t == "GREEN")     return 0xFFA7F3D0;
  if (t == "YELLOW")    return 0xFFFDE68A;
  if (t == "AQUA")      return 0xFF67E8F9;
  if (t == "WHITE")     return 0xFFFFFFFF;
  if (t == "PINK")      return 0xFFFBCFE8;
  if (t == "GRAY")      return 0xFFE2E8F0;
  return 0xFFF1F5F9;
}

inline float measureText(const std::string &text, float scale) {
  return g_font.getStringWidth(text) * (scale / 0.5f);
}

std::string truncateText(const std::string &text, float maxWidth, float scale) {
  if (text.empty() || measureText(text, scale) <= maxWidth)
    return text;
  const std::string ellipsis = "...";
  float elW = measureText(ellipsis, scale);
  if (elW >= maxWidth)
    return "";
  std::string out;
  out.reserve(text.size());
  for (char c : text) {
    if (measureText(out + c, scale) + elW > maxWidth)
      break;
    out.push_back(c);
  }
  return out + ellipsis;
}

inline void drawTextLeft(float x, float y, const std::string &text,
                         uint32_t color, float scale) {
  g_font.drawString(std::round(x), std::round(y), text, color, scale);
}

inline void drawTextRight(float rightX, float y, const std::string &text,
                          uint32_t color, float scale) {
  float w = measureText(text, scale);
  g_font.drawString(std::round(rightX - w), std::round(y), text, color, scale);
}

inline void drawTextCenter(float centerX, float y, const std::string &text,
                           uint32_t color, float scale) {
  float w = measureText(text, scale);
  g_font.drawString(std::round(centerX - w * 0.5f), std::round(y), text, color,
                    scale);
}

void drawSortChevron(float cx, float cy, float size, bool descending,
                     uint32_t color, float masterAlpha) {
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_LINE_SMOOTH);
  glLineWidth(1.8f);

  float r = ((color >> 16) & 0xFF) / 255.0f;
  float g = ((color >> 8) & 0xFF) / 255.0f;
  float b = (color & 0xFF) / 255.0f;
  float a = alphaFloat(color, masterAlpha);
  glColor4f(r, g, b, a);

  float dy = descending ? (size * 0.5f) : (-size * 0.5f);
  glBegin(GL_LINE_STRIP);
  glVertex2f(cx - size, cy - dy);
  glVertex2f(cx, cy + dy);
  glVertex2f(cx + size, cy - dy);
  glEnd();

  glDisable(GL_LINE_SMOOTH);
  glEnable(GL_TEXTURE_2D);
}

float drawBadgePill(float x, float centerY, const std::string &label,
                    uint32_t accentRgb, float masterAlpha,
                    bool rightAligned = false, float textScale = 0.34f) {
  const float padX = 5.0f;
  const float pillH = 14.0f;
  float textW = measureText(label, textScale);
  float pillW = std::ceil(textW + padX * 2.0f);
  float drawX = rightAligned ? std::round(x - pillW) : std::round(x);
  float drawY = std::round(centerY - pillH * 0.5f);

  uint32_t baseRgb = 0xFF000000 | (accentRgb & 0x00FFFFFF);
  RenderUtils::drawRoundedRect(drawX, drawY, pillW, pillH, 3.0f, baseRgb,
                               0.18f * masterAlpha);

  uint32_t textCol = RenderUtils::lerpColor(baseRgb, 0xFFFFFFFF, 0.35f);
  g_font.drawString(std::round(drawX + (pillW - textW) * 0.5f),
                    std::round(centerY - 23.5f * textScale), label,
                    withAlpha(textCol, masterAlpha), textScale);
  return pillW;
}

static GLuint s_ovsonLogoTex = 0;
static bool s_ovsonLogoAttempted = false;

static GLuint loadOvsonLogoTexture() {
  if (s_ovsonLogoAttempted)
    return s_ovsonLogoTex;
  s_ovsonLogoAttempted = true;

  HMODULE hMod = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCSTR>(&StatsOverlay::render), &hMod);
  if (hMod) {
    HRSRC hRes = FindResourceA(hMod, MAKEINTRESOURCEA(269), MAKEINTRESOURCEA(10));
    if (hRes) {
      HGLOBAL hData = LoadResource(hMod, hRes);
      DWORD size = SizeofResource(hMod, hRes);
      if (hData && size > 0) {
        void *pData = LockResource(hData);
        if (pData) {
          int w = 0, h = 0, ch = 0;
          unsigned char *pixels = stbi_load_from_memory(
              (const stbi_uc *)pData, (int)size, &w, &h, &ch, 4);
          if (pixels && w > 0 && h > 0) {
            glGenTextures(1, &s_ovsonLogoTex);
            glBindTexture(GL_TEXTURE_2D, s_ovsonLogoTex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, pixels);
            glBindTexture(GL_TEXTURE_2D, 0);
            stbi_image_free(pixels);
            return s_ovsonLogoTex;
          }
        }
      }
    }
  }

  const char *candidatePaths[] = {
      "assets\\ovson_logo.png",
      "OVsonLoader\\slint_ui\\ovson_logo.png",
      "C:\\Users\\HPC1\\Desktop\\son ov\\prkabul\\OVson\\assets\\ovson_logo.png",
      "C:\\Users\\HPC1\\Desktop\\son ov\\prkabul\\OVsonLoader\\slint_ui\\ovson_logo.png"
  };
  for (const char *path : candidatePaths) {
    int w = 0, h = 0, ch = 0;
    unsigned char *pixels = stbi_load(path, &w, &h, &ch, 4);
    if (pixels && w > 0 && h > 0) {
      glGenTextures(1, &s_ovsonLogoTex);
      glBindTexture(GL_TEXTURE_2D, s_ovsonLogoTex);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA,
                   GL_UNSIGNED_BYTE, pixels);
      glBindTexture(GL_TEXTURE_2D, 0);
      stbi_image_free(pixels);
      return s_ovsonLogoTex;
    }
  }

  return 0;
}

static void drawOvsonLogo(float x, float y, float w, float h, float alpha) {
  GLuint tex = loadOvsonLogoTexture();
  if (tex != 0) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1.0f, 1.0f, 1.0f, alpha);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(x, y);
    glTexCoord2f(1.0f, 0.0f); glVertex2f(x + w, y);
    glTexCoord2f(1.0f, 1.0f); glVertex2f(x + w, y + h);
    glTexCoord2f(0.0f, 1.0f); glVertex2f(x, y + h);
    glEnd();
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
  } else {
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    float cx = x + w * 0.5f;
    float cy = y + h * 0.5f;
    float rx = w * 0.5f;
    float ry = h * 0.5f;

    glColor4f(0.10f, 0.11f, 0.15f, alpha * 0.95f);
    glBegin(GL_POLYGON);
    glVertex2f(cx, cy - ry);
    glVertex2f(cx + rx, cy - ry * 0.5f);
    glVertex2f(cx + rx, cy + ry * 0.5f);
    glVertex2f(cx, cy + ry);
    glVertex2f(cx - rx, cy + ry * 0.5f);
    glVertex2f(cx - rx, cy - ry * 0.5f);
    glEnd();

    glColor4f(0.24f, 0.28f, 0.38f, alpha * 0.9f);
    glLineWidth(1.2f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(cx, cy - ry);
    glVertex2f(cx + rx, cy - ry * 0.5f);
    glVertex2f(cx + rx, cy + ry * 0.5f);
    glVertex2f(cx, cy + ry);
    glVertex2f(cx - rx, cy + ry * 0.5f);
    glVertex2f(cx - rx, cy - ry * 0.5f);
    glEnd();

    RenderUtils::drawCircle(cx, cy, rx * 0.56f, 0xFFFFFFFF, alpha * 0.95f);
    RenderUtils::drawCircle(cx, cy, rx * 0.30f, 0xFF14161E, alpha * 0.95f);
    glEnable(GL_TEXTURE_2D);
  }
}

struct TagBadgeInfo {
  std::string label;
  uint32_t color;
};

std::vector<TagBadgeInfo> resolvePlayerTagBadges(const Hypixel::PlayerStats &stats) {
  std::vector<TagBadgeInfo> badges;

  if (!stats.tagsDisplay.empty()) {
    const std::string &s = stats.tagsDisplay;
    size_t i = 0;
    while (i < s.size()) {
      size_t openBracket = s.find('[', i);
      if (openBracket == std::string::npos) break;
      size_t closeBracket = s.find(']', openBracket);
      if (closeBracket == std::string::npos) break;

      std::string tagCode = s.substr(openBracket + 1, closeBracket - openBracket - 1);

      uint32_t col = 0xFFF43F5E;
      if (openBracket >= 2 && (unsigned char)s[openBracket - 2] == 0xA7) {
        char c = (char)tolower((unsigned char)s[openBracket - 1]);
        if (c == '4') col = 0xFFF43F5E;
        else if (c == 'c') col = 0xFFFB7185;
        else if (c == '5') col = 0xFFC084FC;
        else if (c == 'd') col = 0xFFE879F9;
        else if (c == '6') col = 0xFFF59E0B;
        else if (c == 'e') col = 0xFFFACC15;
        else if (c == 'a') col = 0xFF34D399;
      } else {
        if (tagCode == "CC" || tagCode == "BC") col = 0xFFF43F5E;
        else if (tagCode == "C") col = 0xFFC084FC;
        else if (tagCode == "RN" || tagCode == "S") col = 0xFFF59E0B;
        else if (tagCode == "!") col = 0xFFFACC15;
      }

      if (!tagCode.empty()) {
        badges.push_back({tagCode, col});
      }
      i = closeBracket + 1;
    }
  }

  if (badges.empty()) {
    std::string activeS = Config::getActiveTagService();
    bool allowU = (activeS == "Urchin" || activeS == "Both");
    bool allowS = (activeS == "Seraph" || activeS == "Both");

    for (const auto &tag : stats.rawTags) {
      std::string upper = toUpperCopy(tag);
      bool isU = (upper.rfind("URCHIN:", 0) == 0);
      bool isS = (upper.rfind("SERAPH:", 0) == 0);
      if ((isU && allowU) || (isS && allowS)) {
        if (upper.find("CLOSET") != std::string::npos) {
          badges.push_back({"CC", 0xFFF43F5E});
        } else if (upper.find("BLATANT") != std::string::npos) {
          badges.push_back({"BC", 0xFFEF4444});
        } else if (upper.find("CHEATER") != std::string::npos ||
                   upper.find("CONFIRMED") != std::string::npos) {
          badges.push_back({"C", 0xFFC084FC});
        } else if (upper.find("REPLAY") != std::string::npos) {
          badges.push_back({"RN", 0xFFFBBF24});
        } else if (upper.find("SNIPER") != std::string::npos) {
          badges.push_back({"S", 0xFFFB923C});
        } else if (upper.find("CAUTION") != std::string::npos ||
                   upper.find("SUSPICIOUS") != std::string::npos) {
          badges.push_back({"!", 0xFFFACC15});
        }
      }
    }
  }

  return badges;
}

int resolvePlayerPing(const Hypixel::PlayerStats &stats) {
  int p = stats.lastPing;
  int pMode = Config::getPingDisplayMode();
  if (pMode == 1 && stats.auroraPing != -1)
    p = stats.auroraPing;
  else if (pMode == 2 && stats.auroraPingRecentAvg != -1)
    p = stats.auroraPingRecentAvg;
  return p;
}

static float s_panelX = -1.0f;
static float s_panelY = 48.0f;
static bool s_isDragging = false;
static float s_dragOffsetX = 0.0f;
static float s_dragOffsetY = 0.0f;
static bool s_wasMouseDown = false;

static float s_openAnim = 0.0f;
static float s_animPanelH = 0.0f;
static ULONGLONG s_lastFrameTick = 0;

static std::string s_lastSeenConfigSort;
static std::string s_activeSortKey = "Team";

}

void StatsOverlay::render(void *hdcPtr) {
  if (s_rendering)
    return;

  std::string mode = Config::getOverlayMode();
  if (mode != "gui")
    return;

  s_rendering = true;
  HDC hdc = (HDC)hdcPtr;
  static bool s_loggedOnce = false;
  if (!s_loggedOnce) {
    writeOverlayLog("StatsOverlay::render() called for first time");
    s_loggedOnce = true;
  }

  if (!g_font.isInitialized()) {
    if (hdc) {
      g_font.init(hdc);
    }
  }

  bool isMcScreenOpen = false;

  jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
  JNIEnv *env = lc->getEnv();
  if (!env || !mcCls) {
    s_rendering = false;
    return;
  }

  jfieldID f_mc = lc->GetStaticFieldID(mcCls, "theMinecraft",
                                       "Lnet/minecraft/client/Minecraft;",
                                       "field_71432_P", "S", "Lave;");
  if (!f_mc) {
    s_rendering = false;
    return;
  }

  jobject mc = env->GetStaticObjectField(mcCls, f_mc);
  if (!mc) {
    s_rendering = false;
    return;
  }

  jfieldID f_screen = lc->GetFieldID(mcCls, "currentScreen",
                                     "Lnet/minecraft/client/gui/GuiScreen;",
                                     "field_71462_r", "m", "Laxu;");
  if (!f_screen)
    f_screen =
        lc->FindFieldBySignature(mcCls, "Lnet/minecraft/client/gui/GuiScreen;");
  if (!f_screen)
    f_screen = lc->FindFieldBySignature(mcCls, "Laxu;");

  jobject screen = f_screen ? env->GetObjectField(mc, f_screen) : nullptr;

  if (screen) {
    isMcScreenOpen = true;
    jclass chatCls = lc->GetClass("net.minecraft.client.gui.GuiChat");
    if (chatCls && env->IsInstanceOf(screen, chatCls)) {
      jfieldID f_inputField = lc->GetFieldID(
          chatCls, "inputField", "Lnet/minecraft/client/gui/GuiTextField;",
          "field_146415_a", "a", "Lavw;");
      if (!f_inputField)
        f_inputField = lc->FindFieldBySignature(
            chatCls, "Lnet/minecraft/client/gui/GuiTextField;");
      if (!f_inputField)
        f_inputField = lc->FindFieldBySignature(chatCls, "Lavw;");

      jobject inputField =
          f_inputField ? env->GetObjectField(screen, f_inputField) : nullptr;

      if (inputField) {
        jclass tfCls = env->GetObjectClass(inputField);

        jmethodID m_getText = lc->GetMethodID(
            tfCls, "getText", "()Ljava/lang/String;", "func_146179_b", "b");
        if (!m_getText)
          m_getText = lc->FindMethodBySignature(tfCls, "()Ljava/lang/String;");

        jstring textJ =
            m_getText ? (jstring)env->CallObjectMethod(inputField, m_getText)
                      : nullptr;
        if (env->ExceptionCheck()) {
          env->ExceptionClear();
          textJ = nullptr;
        }

        if (textJ) {
          const char *utf = env->GetStringUTFChars(textJ, 0);
          if (utf) {
            const std::string &cp = ::Config::getCommandPrefix();
            bool isDoubled =
                (strlen(utf) >= cp.length() * 2 &&
                 strncmp(utf + cp.length(), cp.c_str(), cp.length()) == 0);
            if (!cp.empty() && strncmp(utf, cp.c_str(), cp.length()) == 0 &&
                !isDoubled) {
              jfieldID f_x = lc->GetFieldID(tfCls, "xPosition", "I",
                                            "field_146209_f", "a");
              jfieldID f_y = lc->GetFieldID(tfCls, "yPosition", "I",
                                            "field_146210_g", "f");
              jfieldID f_w =
                  lc->GetFieldID(tfCls, "width", "I", "field_146218_h", "i");
              jfieldID f_h =
                  lc->GetFieldID(tfCls, "height", "I", "field_146219_i", "j");

              if (f_x && f_y && f_w && f_h) {
                float x = (float)env->GetIntField(inputField, f_x);
                float y = (float)env->GetIntField(inputField, f_y);
                float w = (float)env->GetIntField(inputField, f_w);
                float h = (float)env->GetIntField(inputField, f_h);

                jclass screenCls =
                    lc->GetClass("net.minecraft.client.gui.GuiScreen");
                jfieldID f_sw = screenCls
                                    ? lc->GetFieldID(screenCls, "width", "I",
                                                     "field_146294_l", "l")
                                    : nullptr;
                jfieldID f_sh = screenCls
                                    ? lc->GetFieldID(screenCls, "height", "I",
                                                     "field_146295_m", "m")
                                    : nullptr;

                float sw =
                    (f_sw) ? (float)env->GetIntField(screen, f_sw) : 427.0f;
                float sh =
                    (f_sh) ? (float)env->GetIntField(screen, f_sh) : 240.0f;

                GlGuard::GlMatrixGuard _chatPr(GL_PROJECTION);
                glLoadIdentity();
                glOrtho(0, sw, sh, 0, -1, 1);

                GlGuard::GlMatrixGuard _chatMv(GL_MODELVIEW);
                glLoadIdentity();

                GlGuard::GlAttribGuard _chatAttr(
                    GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT |
                    GL_LINE_BIT | GL_TEXTURE_BIT);
                GlGuard::GlTextureGuard _chatTex;

                glDisable(GL_TEXTURE_2D);
                glDisable(GL_DEPTH_TEST);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glEnable(GL_LINE_SMOOTH);

                float time = (float)(GetTickCount64() % 4000) / 4000.0f;

                for (int i = 0; i < 2; i++) {
                  glLineWidth(1.0f + (i * 1.0f));
                  glBegin(GL_LINE_LOOP);
                  for (int j = 0; j < 4; j++) {
                    float shift = (float)j / 4.0f + time;
                    uint32_t color = hsbToRgb(shift, 0.8f, 1.0f);
                    float r = ((color >> 16) & 0xFF) / 255.0f;
                    float g = ((color >> 8) & 0xFF) / 255.0f;
                    float b = (color & 0xFF) / 255.0f;
                    glColor4f(r, g, b, i == 0 ? 0.9f : 0.25f);

                    if (j == 0) glVertex2f(x - 2.0f, y - 1.0f);
                    if (j == 1) glVertex2f(x + w + 2.0f, y - 1.0f);
                    if (j == 2) glVertex2f(x + w + 2.0f, y + h - 2.0f);
                    if (j == 3) glVertex2f(x - 2.0f, y + h - 2.0f);
                  }
                  glEnd();
                }
              }
            }
            env->ReleaseStringUTFChars(textJ, utf);
          }
          env->DeleteLocalRef(textJ);
        }
        env->DeleteLocalRef(tfCls);
        env->DeleteLocalRef(inputField);
      }
    }
    env->DeleteLocalRef(screen);
  }

  static LARGE_INTEGER s_qpcFreq = [] {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f;
  }();
  static LARGE_INTEGER s_qpcLast = {};
  LARGE_INTEGER qpcNow;
  QueryPerformanceCounter(&qpcNow);
  float dt = (s_qpcLast.QuadPart == 0)
                 ? 0.016f
                 : std::clamp((float)((double)(qpcNow.QuadPart - s_qpcLast.QuadPart) /
                                      (double)s_qpcFreq.QuadPart),
                              0.0005f, 0.1f);
  s_qpcLast = qpcNow;
  s_lastFrameTick = GetTickCount64();

  s_enabled = Config::isOvEnabled();
  float targetOpen = s_enabled ? 1.0f : 0.0f;
  float lerpFactor = 1.0f - std::exp(-16.0f * dt);
  s_openAnim += (targetOpen - s_openAnim) * lerpFactor;
  if (std::fabs(targetOpen - s_openAnim) < 0.003f)
    s_openAnim = targetOpen;

  if (!s_enabled && s_openAnim <= 0.01f) {
    if (mc) env->DeleteLocalRef(mc);
    s_isDragging = false;
    s_rendering = false;
    return;
  }

  float masterAlpha = std::clamp(s_openAnim, 0.0f, 1.0f);

  GLint viewport[4] = {0, 0, 1920, 1080};
  glGetIntegerv(GL_VIEWPORT, viewport);
  const float pixelW = (viewport[2] > 0) ? (float)viewport[2] : 1920.0f;
  const float pixelH = (viewport[3] > 0) ? (float)viewport[3] : 1080.0f;
  const float uiScale = Config::getOvScale();
  const float bgOpacity = Config::getOvOpacity();
  float screenWidth = pixelW / uiScale;
  float screenHeight = pixelH / uiScale;
  struct FontPixelScaleGuard {
    explicit FontPixelScaleGuard(float s) { FontRenderer::setPixelScale(s); }
    ~FontPixelScaleGuard() { FontRenderer::setPixelScale(1.0f); }
  } fontPixelScaleGuard(uiScale);

  GlGuard::GlMatrixGuard _gPr(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0, screenWidth, screenHeight, 0, -1, 1);

  GlGuard::GlMatrixGuard _gMv(GL_MODELVIEW);
  glLoadIdentity();

  GlGuard::GlAttribGuard _gAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT |
                                  GL_CURRENT_BIT | GL_TEXTURE_BIT |
                                  GL_LINE_BIT | GL_SCISSOR_BIT);
  GlGuard::GlTextureGuard _gTex;
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_LIGHTING);
  glDisable(GL_CULL_FACE);
  glDisable(GL_ALPHA_TEST);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  struct RowEntry {
    std::string name;
    std::string lowerName;
    std::string denickedReal;
    Hypixel::PlayerStats stats;
    std::vector<TagBadgeInfo> tags;
    double fkdr = 0.0;
    double kdr = 0.0;
    double blr = 0.0;
    double wlr = 0.0;
    int ping = -1;
    bool isFresh = false;
    bool isSelf = false;
  };

  std::string localLower = toLowerCopy(OVson::getRealLocalUsername());
  std::unordered_map<std::string, std::string> nickMapCopy;
  {
    std::lock_guard<std::mutex> nLock(OVson::g_nickMapMutex);
    nickMapCopy = OVson::g_nickToRealMap;
  }

  std::vector<RowEntry> rows;
  const bool inHypixelGame = OVson::isInHypixelGame();
  const bool inPreGame = OVson::isInPreGameLobby();
  const bool inReplay = OVson::isInReplay();
  const bool inAnyMatch = inHypixelGame || inPreGame || inReplay;

  if (inAnyMatch) {
    const bool activeMatch = inHypixelGame && !inPreGame;

    {
      std::lock_guard<std::recursive_mutex> lock(OVson::g_statsMutex);
      rows.reserve(OVson::g_playerStatsMap.size());
      std::unordered_set<std::string> seen;

      for (const auto &pair : OVson::g_playerStatsMap) {
        if (activeMatch && pair.second.teamColor.empty())
          continue;

        std::string lower = toLowerCopy(pair.first);
        if (seen.count(lower))
          continue;
        seen.insert(lower);

        std::string bestName = pair.first;
        for (const auto &cand : OVson::g_playerStatsMap) {
          if (toLowerCopy(cand.first) == lower) {
            for (char c : cand.first) {
              if (isupper((unsigned char)c)) {
                bestName = cand.first;
                break;
              }
            }
          }
        }

        RowEntry e;
        e.name = bestName;
        e.lowerName = lower;
        e.stats = pair.second;

        auto nit = nickMapCopy.find(pair.first);
        if (nit == nickMapCopy.end())
          nit = nickMapCopy.find(lower);
        if (nit != nickMapCopy.end() && !nit->second.empty() &&
            toLowerCopy(nit->second) != lower) {
          e.denickedReal = nit->second;
        }

        e.tags = resolvePlayerTagBadges(e.stats);
        e.fkdr = (e.stats.bedwarsFinalDeaths == 0)
                     ? (double)e.stats.bedwarsFinalKills
                     : (double)e.stats.bedwarsFinalKills /
                           (double)e.stats.bedwarsFinalDeaths;
        e.kdr = (e.stats.bedwarsDeaths == 0)
                    ? (double)e.stats.bedwarsKills
                    : (double)e.stats.bedwarsKills / (double)e.stats.bedwarsDeaths;
        e.blr = (e.stats.bedwarsBedsLost == 0)
                    ? (double)e.stats.bedwarsBedsBroken
                    : (double)e.stats.bedwarsBedsBroken /
                          (double)e.stats.bedwarsBedsLost;
        e.wlr = (e.stats.bedwarsLosses == 0)
                    ? (double)e.stats.bedwarsWins
                    : (double)e.stats.bedwarsWins / (double)e.stats.bedwarsLosses;
        e.ping = resolvePlayerPing(e.stats);
        e.isFresh = Hypixel::isFreshAccount(e.stats);
        e.isSelf = (!localLower.empty() && lower == localLower);

        rows.push_back(std::move(e));
      }
    }
  }

  if (mc)
    env->DeleteLocalRef(mc);

  std::string cfgSort = Config::getSortMode();
  if (cfgSort != s_lastSeenConfigSort) {
    s_lastSeenConfigSort = cfgSort;
    if (!cfgSort.empty())
      s_activeSortKey = cfgSort;
  }
  std::string sortLower = toLowerCopy(s_activeSortKey);
  bool isDesc = Config::isTabSortDescending();

  std::sort(rows.begin(), rows.end(),
            [&sortLower, isDesc](const RowEntry &a, const RowEntry &b) {
              auto cmpNum = [isDesc, &a, &b](double va, double vb) {
                if (std::fabs(va - vb) > 1e-6)
                  return isDesc ? (va > vb) : (va < vb);
                return a.lowerName < b.lowerName;
              };

              if (sortLower != "team" && sortLower != "player" &&
                  sortLower != "ping" && sortLower != "tags") {
                if (a.stats.isNicked != b.stats.isNicked)
                  return isDesc ? a.stats.isNicked : b.stats.isNicked;
              }

              if (sortLower == "star" || sortLower == "lvl")
                return cmpNum((double)a.stats.bedwarsStar,
                              (double)b.stats.bedwarsStar);
              if (sortLower == "fk" || sortLower == "finals")
                return cmpNum((double)a.stats.bedwarsFinalKills,
                              (double)b.stats.bedwarsFinalKills);
              if (sortLower == "fkdr")
                return cmpNum(a.fkdr, b.fkdr);
              if (sortLower == "kills")
                return cmpNum((double)a.stats.bedwarsKills,
                              (double)b.stats.bedwarsKills);
              if (sortLower == "kdr")
                return cmpNum(a.kdr, b.kdr);
              if (sortLower == "beds")
                return cmpNum((double)a.stats.bedwarsBedsBroken,
                              (double)b.stats.bedwarsBedsBroken);
              if (sortLower == "blr")
                return cmpNum(a.blr, b.blr);
              if (sortLower == "wins")
                return cmpNum((double)a.stats.bedwarsWins,
                              (double)b.stats.bedwarsWins);
              if (sortLower == "wlr")
                return cmpNum(a.wlr, b.wlr);
              if (sortLower == "ws")
                return cmpNum((double)a.stats.winstreak,
                              (double)b.stats.winstreak);
              if (sortLower == "ping") {
                int pa = (a.ping < 0) ? 9999 : a.ping;
                int pb = (b.ping < 0) ? 9999 : b.ping;
                return cmpNum((double)pa, (double)pb);
              }
              if (sortLower == "tags") {
                int ta = (int)a.tags.size() * 10 + (a.stats.isNicked ? 5 : 0);
                int tb = (int)b.tags.size() * 10 + (b.stats.isNicked ? 5 : 0);
                return cmpNum((double)ta, (double)tb);
              }

              const std::string &teamA = a.stats.teamColor;
              const std::string &teamB = b.stats.teamColor;
              if (teamA.empty() != teamB.empty())
                return !teamA.empty();
              if (teamA != teamB)
                return isDesc ? (teamA < teamB) : (teamA > teamB);
              return a.lowerName < b.lowerName;
            });

  constexpr uint32_t kSurface = 0xFF0D0E12;
  constexpr uint32_t kBorder = 0xFF24272F;
  constexpr uint32_t kTextPrimary = 0xFFE6E8EC;
  constexpr uint32_t kTextMuted = 0xFF8B919C;
  constexpr uint32_t kTextFaint = 0xFF5B616D;
  constexpr uint32_t kNickColor = 0xFFF87171;

  constexpr float kHeaderFontScale = 0.36f;
  constexpr float kBodyFontScale = 0.46f;
  constexpr float kSmallFontScale = 0.34f;
  constexpr float kOuterPadX = 14.0f;
  constexpr float kCellPadRight = 10.0f;
  constexpr float kRadius = 8.0f;

  auto textTop = [](float cy, float scale) {
    return std::round(cy - 23.5f * scale);
  };

  struct ColumnDef {
    const char *id;
    const char *header;
    const char *sortKey;
    const char *configSortName;
    float minWidth;
    float maxWidth;
    bool enabled;
    bool rightAligned;
    float x = 0.0f;
    float width = 0.0f;
  };

  const bool showStarCol = Config::isOvShowStar();

  std::vector<ColumnDef> columns = {
      {"PLAYER", "PLAYER", "Team",  "Team",  150.0f, 240.0f, true,                    false},
      {"TAGS",   "TAGS",   "Tags",  nullptr,  54.0f, 130.0f, Config::isOvShowTags(),  false},
      {"STAR",   "STAR",   "Star",  "Star",   50.0f,  80.0f, showStarCol,             true},
      {"FKDR",   "FKDR",   "FKDR",  "FKDR",   56.0f,  86.0f, Config::isOvShowFkdr(),  true},
      {"FK",     "FINALS", "FK",    "FK",     62.0f,  96.0f, Config::isOvShowFk(),    true},
      {"WLR",    "WLR",    "WLR",   "WLR",    52.0f,  84.0f, Config::isOvShowWlr(),   true},
      {"WINS",   "WINS",   "Wins",  "Wins",   58.0f,  92.0f, Config::isOvShowWins(),  true},
      {"BEDS",   "BEDS",   "Beds",  nullptr,  54.0f,  86.0f, Config::isOvShowBeds(),  true},
      {"BLR",    "BLR",    "BLR",   nullptr,  50.0f,  84.0f, Config::isOvShowBlr(),   true},
      {"KDR",    "KDR",    "KDR",   nullptr,  50.0f,  84.0f, Config::isOvShowKdr(),   true},
      {"KILLS",  "KILLS",  "Kills", nullptr,  58.0f,  92.0f, Config::isOvShowKills(), true},
      {"WS",     "WS",     "WS",    "WS",     44.0f,  76.0f, Config::isOvShowWs(),    true},
      {"PING",   "PING",   "Ping",  nullptr,  56.0f,  84.0f, Config::isOvShowPing(),  true}};

  for (auto &c : columns) {
    if (!c.enabled)
      continue;
    float w = std::max(c.minWidth,
                       measureText(c.header, kHeaderFontScale) + 22.0f);

    for (const auto &r : rows) {
      float cellNeed = 0.0f;
      if (std::strcmp(c.id, "PLAYER") == 0) {
        float nameW = measureText(r.name, kBodyFontScale);
        if (!r.denickedReal.empty())
          nameW += measureText("  " + r.denickedReal, kSmallFontScale);
        if (r.isSelf)
          nameW += measureText("  YOU", kSmallFontScale);
        cellNeed = 12.0f + nameW + 12.0f;
      } else if (std::strcmp(c.id, "TAGS") == 0) {
        float acc = 8.0f;
        for (size_t ti = 0; ti < std::min<size_t>(r.tags.size(), 3); ++ti)
          acc += measureText(r.tags[ti].label, kSmallFontScale) + 14.0f;
        cellNeed = acc;
      } else if (!r.stats.isNicked && r.stats.isFetched) {
        std::string sample;
        if (std::strcmp(c.id, "STAR") == 0)
          sample = r.isFresh ? "FRESH" : std::to_string(r.stats.bedwarsStar);
        else if (std::strcmp(c.id, "FKDR") == 0)
          sample = formatRatio(r.fkdr);
        else if (std::strcmp(c.id, "FK") == 0)
          sample = formatCommas(r.stats.bedwarsFinalKills);
        else if (std::strcmp(c.id, "WLR") == 0)
          sample = formatRatio(r.wlr);
        else if (std::strcmp(c.id, "WINS") == 0)
          sample = formatCommas(r.stats.bedwarsWins);
        else if (std::strcmp(c.id, "BEDS") == 0)
          sample = formatCommas(r.stats.bedwarsBedsBroken);
        else if (std::strcmp(c.id, "BLR") == 0)
          sample = formatRatio(r.blr);
        else if (std::strcmp(c.id, "KDR") == 0)
          sample = formatRatio(r.kdr);
        else if (std::strcmp(c.id, "KILLS") == 0)
          sample = formatCommas(r.stats.bedwarsKills);
        else if (std::strcmp(c.id, "WS") == 0)
          sample = std::to_string(r.stats.winstreak);
        if (!sample.empty())
          cellNeed = measureText(sample, kBodyFontScale) + 20.0f;
      }
      if (cellNeed > w)
        w = cellNeed;
    }
    c.width = std::clamp(std::ceil(w), c.minWidth, c.maxWidth);
  }

  float cursorX = kOuterPadX;
  for (auto &c : columns) {
    if (!c.enabled)
      continue;
    c.x = cursorX;
    cursorX += c.width;
  }

  const float panelWidth =
      std::max(320.0f, cursorX + (kOuterPadX - kCellPadRight));
  constexpr float kTopBarH = 34.0f;
  constexpr float kColHeaderH = 24.0f;
  const float kRowH = Config::isOvCompact() ? 21.0f : 26.0f;
  constexpr float kEmptyStateH = 58.0f;
  constexpr float kBodyPadY = 4.0f;
  constexpr float kOverflowFooterH = 22.0f;

  float maxAvailBodyH = std::max(kRowH * 4.0f, screenHeight - 140.0f);
  int maxVisibleRows = std::max(4, (int)std::floor(maxAvailBodyH / kRowH));
  int totalRows = (int)rows.size();
  bool hasOverflow = (totalRows > maxVisibleRows);
  int visibleRows = hasOverflow ? maxVisibleRows : totalRows;
  int hiddenRows = totalRows - visibleRows;

  float targetBodyH =
      (totalRows == 0)
          ? kEmptyStateH
          : (visibleRows * kRowH + kBodyPadY * 2.0f +
             (hasOverflow ? kOverflowFooterH : 0.0f));
  float targetPanelH = kTopBarH + kColHeaderH + targetBodyH;

  if (s_animPanelH <= 1.0f) {
    s_animPanelH = targetPanelH;
  } else {
    float hLerp = 1.0f - std::exp(-20.0f * dt);
    s_animPanelH += (targetPanelH - s_animPanelH) * hLerp;
    if (std::fabs(targetPanelH - s_animPanelH) < 0.5f)
      s_animPanelH = targetPanelH;
  }
  float panelHeight = std::round(s_animPanelH);

  if (!s_isDragging && s_panelX < 0.0f) {
    const float fx = Config::getOvPosX(), fy = Config::getOvPosY();
    if (fx >= 0.0f && fy >= 0.0f) {
      s_panelX = std::round(fx * screenWidth);
      s_panelY = std::round(fy * screenHeight);
    } else {
      s_panelX = std::round((screenWidth - panelWidth) * 0.5f);
      s_panelY = std::round(screenHeight * 0.12f);
    }
  }
  auto savePanelPos = [&]() {
    if (screenWidth > 0.0f && screenHeight > 0.0f)
      Config::setOvPos(s_panelX / screenWidth, s_panelY / screenHeight);
  };

  bool cursorUnlocked = isMcScreenOpen || Config::isClickGuiOn();
  float mouseX = -1000.0f;
  float mouseY = -1000.0f;
  bool clickTriggered = false;

  if (hdc) {
    HWND hwnd = WindowFromDC(hdc);
    bool isForeground = (hwnd && GetForegroundWindow() == hwnd);
    POINT pt;
    if (isForeground && cursorUnlocked && GetCursorPos(&pt)) {
      ScreenToClient(hwnd, &pt);
      mouseX = (float)pt.x / uiScale;
      mouseY = (float)pt.y / uiScale;

      bool isLButtonDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
      clickTriggered = (isLButtonDown && !s_wasMouseDown);
      s_wasMouseDown = isLButtonDown;

      if (isLButtonDown) {
        if (!s_isDragging && clickTriggered) {
          if (mouseX >= s_panelX && mouseX <= s_panelX + panelWidth &&
              mouseY >= s_panelY && mouseY <= s_panelY + kTopBarH) {
            s_isDragging = true;
            s_dragOffsetX = mouseX - s_panelX;
            s_dragOffsetY = mouseY - s_panelY;
          }
        }
        if (s_isDragging) {
          s_panelX = std::round(mouseX - s_dragOffsetX);
          s_panelY = std::round(mouseY - s_dragOffsetY);
        }
      } else {
        if (s_isDragging) savePanelPos();
        s_isDragging = false;
      }
    } else {
      if (s_isDragging) savePanelPos();
      s_isDragging = false;
      s_wasMouseDown = false;
    }
  }

  if (s_panelX + panelWidth > screenWidth - 4.0f)
    s_panelX = std::max(4.0f, screenWidth - panelWidth - 4.0f);
  if (s_panelY + panelHeight > screenHeight - 4.0f)
    s_panelY = std::max(4.0f, screenHeight - panelHeight - 4.0f);
  if (s_panelX < 4.0f)
    s_panelX = 4.0f;
  if (s_panelY < 4.0f)
    s_panelY = 4.0f;

  const float slideOffsetY = (1.0f - masterAlpha) * -6.0f;
  const float px = std::round(s_panelX);
  const float py = std::round(s_panelY + slideOffsetY);
  const uint32_t accentCol = getThemeAccent();

  {
    const float sh = masterAlpha * (0.4f + 0.6f * bgOpacity);
    RenderUtils::drawRoundedRect(px - 6.0f, py - 4.0f, panelWidth + 12.0f,
                                 panelHeight + 12.0f, kRadius + 5.0f,
                                 0xFF000000, 0.07f * sh);
    RenderUtils::drawRoundedRect(px - 3.0f, py - 2.0f, panelWidth + 6.0f,
                                 panelHeight + 6.0f, kRadius + 2.5f,
                                 0xFF000000, 0.14f * sh);
    RenderUtils::drawRoundedRect(px - 1.0f, py, panelWidth + 2.0f,
                                 panelHeight + 2.0f, kRadius + 1.0f,
                                 0xFF000000, 0.24f * sh);
    RenderUtils::drawGlow(px, py, panelWidth, panelHeight, kRadius, accentCol,
                          0.10f * sh);
  }
  RenderUtils::drawRoundedRect(px, py, panelWidth, panelHeight, kRadius,
                               kSurface, bgOpacity * masterAlpha);

  {
    int scX = std::max(0, (int)std::floor(px * uiScale));
    int scW = std::max(1, (int)std::ceil(panelWidth * uiScale));
    int scTop = (int)std::floor(py * uiScale);
    int scH = std::max(1, (int)std::ceil(panelHeight * uiScale));
    int scY = (int)pixelH - (scTop + scH);
    glEnable(GL_SCISSOR_TEST);
    glScissor(scX, scY, scW, scH);
  }

  {
    const float barCy = py + kTopBarH * 0.5f;
    const float logoH = 18.0f;
    const float logoW = 16.5f;
    drawOvsonLogo(px + kOuterPadX, std::round(barCy - logoH * 0.5f), logoW,
                  logoH, masterAlpha);

    const char *ctxLabel = inReplay      ? "REPLAY"
                           : inPreGame   ? "PRE-GAME"
                           : inAnyMatch  ? "IN MATCH"
                                         : "LOBBY";
    drawTextLeft(px + kOuterPadX + logoW + 9.0f,
                 textTop(barCy, kHeaderFontScale), ctxLabel,
                 withAlpha(kTextMuted, masterAlpha), kHeaderFontScale);

    float rightEdge = px + panelWidth - kOuterPadX;
    std::string countStr =
        std::to_string(totalRows) + (totalRows == 1 ? " player" : " players");
    drawTextRight(rightEdge, textTop(barCy, kHeaderFontScale), countStr,
                  withAlpha(kTextMuted, masterAlpha), kHeaderFontScale);
    rightEdge -= measureText(countStr, kHeaderFontScale) + 12.0f;

    int syncTotal = OVson::getActiveFetchCount() + OVson::getPendingStatsCount();
    if (syncTotal > 0) {
      std::string syncStr = "loading " + std::to_string(syncTotal);
      drawTextRight(rightEdge, textTop(barCy, kHeaderFontScale), syncStr,
                    withAlpha(accentCol, masterAlpha), kHeaderFontScale);
      float dotX = rightEdge - measureText(syncStr, kHeaderFontScale) - 6.0f;
      float pulse =
          0.55f + 0.45f * std::sin((float)(GetTickCount64() % 1200) / 1200.0f *
                                   6.2831853f);
      glDisable(GL_TEXTURE_2D);
      RenderUtils::drawCircle(dotX, barCy, 2.0f, accentCol,
                              pulse * masterAlpha);
    }

    RenderUtils::drawRect(px, py + kTopBarH - 1.0f, panelWidth, 1.0f,
                          0xFFFFFFFF, 0.06f * masterAlpha);
  }

  const float colBarY = py + kTopBarH;
  {
    const float hdrCy = colBarY + kColHeaderH * 0.5f;
    const float hdrTextY = textTop(hdrCy, kHeaderFontScale);

    for (const auto &c : columns) {
      if (!c.enabled)
        continue;

      float cellX = px + c.x;
      float cellW = c.width;
      bool hovered = cursorUnlocked && !s_isDragging && mouseX >= cellX &&
                     mouseX < (cellX + cellW) && mouseY >= colBarY &&
                     mouseY < (colBarY + kColHeaderH);

      std::string cSortLower = toLowerCopy(c.sortKey);
      bool isSorted = (sortLower == cSortLower) ||
                      (cSortLower == "team" && sortLower == "player") ||
                      (cSortLower == "star" && sortLower == "lvl") ||
                      (cSortLower == "fk" && sortLower == "finals");

      if (hovered && clickTriggered) {
        if (isSorted) {
          Config::setTabSortDescending(!isDesc);
        } else {
          s_activeSortKey = c.sortKey;
          if (c.configSortName) {
            Config::setSortMode(c.configSortName);
            s_lastSeenConfigSort = c.configSortName;
          }
        }
      }

      uint32_t hdrColor =
          isSorted ? kTextPrimary : (hovered ? 0xFFB4B9C2 : kTextFaint);
      float textW = measureText(c.header, kHeaderFontScale);

      if (c.rightAligned) {
        float rightAnchor = cellX + cellW - kCellPadRight;
        drawTextRight(rightAnchor, hdrTextY, c.header,
                      withAlpha(hdrColor, masterAlpha), kHeaderFontScale);
        if (isSorted)
          drawSortChevron(rightAnchor - textW - 6.0f, hdrCy, 2.6f, isDesc,
                          accentCol, masterAlpha);
      } else {
        float leftAnchor = cellX + (std::strcmp(c.id, "PLAYER") == 0 ? 12.0f
                                                                      : 4.0f);
        drawTextLeft(leftAnchor, hdrTextY, c.header,
                     withAlpha(hdrColor, masterAlpha), kHeaderFontScale);
        if (isSorted)
          drawSortChevron(leftAnchor + textW + 6.0f, hdrCy, 2.6f, isDesc,
                          accentCol, masterAlpha);
      }
    }

    RenderUtils::drawRect(px, colBarY + kColHeaderH - 1.0f, panelWidth, 1.0f,
                          0xFFFFFFFF, 0.06f * masterAlpha);
  }

  const float bodyStartY = colBarY + kColHeaderH;

  if (totalRows == 0) {
    const char *title = inAnyMatch ? "Waiting for players" : "Not in a match";
    const char *sub = inAnyMatch
                          ? "Stats load as players show up in the tab list."
                          : "Join a Bed Wars game to see player stats.";
    const float cx = px + panelWidth * 0.5f;
    drawTextCenter(cx, textTop(bodyStartY + 22.0f, 0.42f), title,
                   withAlpha(0xFFC4C8CF, masterAlpha), 0.42f);
    drawTextCenter(cx, textTop(bodyStartY + 39.0f, kSmallFontScale), sub,
                   withAlpha(kTextFaint, masterAlpha), kSmallFontScale);
  } else {
    float rowY = bodyStartY + kBodyPadY;
    const float rowBoxX = px + 6.0f;
    const float rowBoxW = panelWidth - 12.0f;

    for (int idx = 0; idx < visibleRows; ++idx) {
      const RowEntry &r = rows[idx];
      const Hypixel::PlayerStats &stats = r.stats;
      const float rowCy = rowY + kRowH * 0.5f;
      const float bodyTextY = textTop(rowCy, kBodyFontScale);

      bool rowHovered = cursorUnlocked && !s_isDragging && mouseX >= rowBoxX &&
                        mouseX <= (rowBoxX + rowBoxW) && mouseY >= rowY &&
                        mouseY < (rowY + kRowH);

      if (!r.tags.empty()) {
        RenderUtils::drawRoundedRect(rowBoxX, rowY + 1.0f, rowBoxW, kRowH - 2.0f,
                                     4.0f, r.tags[0].color,
                                     0.07f * masterAlpha);
      } else if (r.isSelf) {
        RenderUtils::drawRoundedRect(rowBoxX, rowY + 1.0f, rowBoxW, kRowH - 2.0f,
                                     4.0f, accentCol, 0.06f * masterAlpha);
      }
      if (rowHovered) {
        RenderUtils::drawRoundedRect(rowBoxX, rowY + 1.0f, rowBoxW, kRowH - 2.0f,
                                     4.0f, 0xFFFFFFFF, 0.04f * masterAlpha);
      }

      for (const auto &c : columns) {
        if (!c.enabled)
          continue;

        const float cellX = px + c.x;
        const float cellW = c.width;
        const float rightX = cellX + cellW - kCellPadRight;

        if (std::strcmp(c.id, "PLAYER") == 0) {
          RenderUtils::drawRoundedRect(cellX + 2.0f, std::round(rowCy - 5.0f),
                                       3.0f, 10.0f, 1.5f,
                                       teamIndicatorColor(stats.teamColor),
                                       0.95f * masterAlpha);

          const float nameX = cellX + 12.0f;
          float suffixW = 0.0f;
          if (r.isSelf)
            suffixW += measureText("  YOU", kSmallFontScale);
          float maxNameW = std::max(30.0f, cellW - 12.0f - 8.0f - suffixW);

          std::string nameShown = truncateText(r.name, maxNameW, kBodyFontScale);
          uint32_t nameCol =
              stats.teamColor.empty() ? kTextPrimary
                                      : teamNameColor(stats.teamColor);
          drawTextLeft(nameX, bodyTextY, nameShown,
                       withAlpha(nameCol, masterAlpha), kBodyFontScale);
          float drawnW = measureText(nameShown, kBodyFontScale);

          if (!r.denickedReal.empty()) {
            float room = maxNameW - drawnW - 6.0f;
            std::string realPart =
                truncateText(r.denickedReal, room, kSmallFontScale);
            if (!realPart.empty()) {
              drawTextLeft(nameX + drawnW + 6.0f,
                           textTop(rowCy, kSmallFontScale), realPart,
                           withAlpha(kTextMuted, masterAlpha), kSmallFontScale);
              drawnW += 6.0f + measureText(realPart, kSmallFontScale);
            }
          }

          if (r.isSelf) {
            drawTextLeft(nameX + drawnW + 6.0f, textTop(rowCy, kSmallFontScale),
                         "YOU", withAlpha(accentCol, masterAlpha),
                         kSmallFontScale);
          }
        } else if (std::strcmp(c.id, "TAGS") == 0) {
          float tagX = cellX + 2.0f;
          const float tagMaxX = cellX + cellW - 4.0f;
          for (size_t ti = 0; ti < r.tags.size(); ++ti) {
            const std::string &lbl = r.tags[ti].label;
            float estW = measureText(lbl, kSmallFontScale) + 10.0f;
            if (ti > 0 && (tagX + estW > tagMaxX)) {
              std::string more =
                  "+" + std::to_string((int)(r.tags.size() - ti));
              drawTextLeft(tagX, textTop(rowCy, kSmallFontScale), more,
                           withAlpha(kTextMuted, masterAlpha), kSmallFontScale);
              break;
            }
            float pw = drawBadgePill(tagX, rowCy, lbl, r.tags[ti].color,
                                     masterAlpha, false, kSmallFontScale);
            tagX += pw + 4.0f;
          }
        } else if (std::strcmp(c.id, "PING") == 0) {
          if (r.ping > 0) {
            uint32_t pCol =
                StatColors::getColor(StatColors::StatType::Ping, (double)r.ping);
            float unitW = measureText("ms", kSmallFontScale);
            drawTextRight(rightX, textTop(rowCy, kSmallFontScale) + 1.0f, "ms",
                          withAlpha(kTextFaint, masterAlpha), kSmallFontScale);
            drawTextRight(rightX - unitW - 2.0f, bodyTextY,
                          std::to_string(r.ping), withAlpha(pCol, masterAlpha),
                          kBodyFontScale);
          } else {
            drawTextRight(rightX, bodyTextY, "-",
                          withAlpha(kTextFaint, masterAlpha), kBodyFontScale);
          }
        } else if (stats.isNicked) {
          bool firstStatCol = std::strcmp(c.id, "STAR") == 0 ||
                              (!showStarCol && std::strcmp(c.id, "FKDR") == 0);
          if (firstStatCol)
            drawTextRight(rightX, textTop(rowCy, kSmallFontScale), "NICK",
                          withAlpha(kNickColor, masterAlpha), kSmallFontScale);
          else
            drawTextRight(rightX, bodyTextY, "-",
                          withAlpha(kTextFaint, masterAlpha), kBodyFontScale);
        } else if (!stats.isFetched) {
          drawTextRight(rightX, bodyTextY, "...",
                        withAlpha(kTextFaint, masterAlpha), kBodyFontScale);
        } else {
          std::string val;
          uint32_t col = kTextPrimary;
          if (std::strcmp(c.id, "STAR") == 0) {
            if (r.isFresh) {
              drawTextRight(rightX, textTop(rowCy, kSmallFontScale), "FRESH",
                            withAlpha(0xFFC084FC, masterAlpha),
                            kSmallFontScale);
              continue;
            }
            drawTextRight(rightX, bodyTextY, prestigeStarText(stats),
                          withAlpha(0xFFFFFFFF, masterAlpha), kBodyFontScale);
            continue;
          } else if (std::strcmp(c.id, "FKDR") == 0) {
            val = formatRatio(r.fkdr);
            col = StatColors::getColor(StatColors::StatType::FKDR, r.fkdr);
          } else if (std::strcmp(c.id, "FK") == 0) {
            val = formatCommas(stats.bedwarsFinalKills);
            col = StatColors::getColor(StatColors::StatType::FinalKills,
                                       (double)stats.bedwarsFinalKills);
          } else if (std::strcmp(c.id, "WLR") == 0) {
            val = formatRatio(r.wlr);
            col = StatColors::getColor(StatColors::StatType::WLR, r.wlr);
          } else if (std::strcmp(c.id, "WINS") == 0) {
            val = formatCommas(stats.bedwarsWins);
            col = StatColors::getColor(StatColors::StatType::Wins,
                                       (double)stats.bedwarsWins);
          } else if (std::strcmp(c.id, "BEDS") == 0) {
            val = formatCommas(stats.bedwarsBedsBroken);
            col = StatColors::getColor(StatColors::StatType::Beds,
                                       (double)stats.bedwarsBedsBroken);
          } else if (std::strcmp(c.id, "BLR") == 0) {
            val = formatRatio(r.blr);
            col = StatColors::getColor(StatColors::StatType::BLR, r.blr);
          } else if (std::strcmp(c.id, "KDR") == 0) {
            val = formatRatio(r.kdr);
            col = StatColors::getColor(StatColors::StatType::KDR, r.kdr);
          } else if (std::strcmp(c.id, "KILLS") == 0) {
            val = formatCommas(stats.bedwarsKills);
            col = StatColors::getColor(StatColors::StatType::Kills,
                                       (double)stats.bedwarsKills);
          } else if (std::strcmp(c.id, "WS") == 0) {
            val = std::to_string(stats.winstreak);
            col = StatColors::getColor(StatColors::StatType::WS,
                                       (double)stats.winstreak);
          }
          if (!val.empty())
            drawTextRight(rightX, bodyTextY, val, withAlpha(col, masterAlpha),
                          kBodyFontScale);
        }
      }

      if (idx < visibleRows - 1)
        RenderUtils::drawRect(px + kOuterPadX, rowY + kRowH - 0.5f,
                              panelWidth - kOuterPadX * 2.0f, 1.0f, 0xFFFFFFFF,
                              0.035f * masterAlpha);

      rowY += kRowH;
    }

    if (hasOverflow) {
      float footCy = rowY + kBodyPadY + kOverflowFooterH * 0.5f - 2.0f;
      std::string moreText = "+" + std::to_string(hiddenRows) + " more";
      drawTextCenter(px + panelWidth * 0.5f, textTop(footCy, kSmallFontScale),
                     moreText, withAlpha(kTextMuted, masterAlpha),
                     kSmallFontScale);
    }
  }

  glDisable(GL_SCISSOR_TEST);

  RenderUtils::drawRoundedOutline(px, py, panelWidth, panelHeight, kRadius, 1.0f,
                                  kBorder, 0.95f * masterAlpha);

  s_rendering = false;
}
