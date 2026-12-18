#include "Helpers.h"
#include "Theme.h"
#include "State.h"
#include "../Render/RenderUtils.h"
#include "../Config/Config.h"
#include "LiquidGlass.h"
#include "../Java.h"
#include <Windows.h>
#include <gl/GL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace Render {
namespace ClickGUIHelpers {

static inline float colorA(DWORD c) {
  return ((c >> 24) & 0xFF) / 255.0f;
}

static float s_guiScale = 1.0f;

static int s_activeSliderId = -1;
static int s_activeNumericId = -1;
static std::string s_numericBuffer;
static bool s_numericCommit = false;
static bool s_numericCancel = false;
static int s_activeHexId = -1;
static std::string s_hexBuffer;
static bool s_hexCommit = false;
static bool s_hexCancel = false;

struct PickerState {
  float hue = 0.0f;
  float saturation = 1.0f;
  float value = 1.0f;
  bool initialized = false;
  bool draggingSv = false;
  bool draggingHue = false;
  std::uint32_t synchronizedColor = 0;
};
static std::unordered_map<int, PickerState> s_pickerStates;

static std::uint32_t hsvToColor(float hue, float saturation, float value) {
  const float h6 = hue * 6.0f;
  const int sector = static_cast<int>(h6) % 6;
  const float fraction = h6 - static_cast<int>(h6);
  const float p = value * (1.0f - saturation);
  const float q = value * (1.0f - fraction * saturation);
  const float t = value * (1.0f - (1.0f - fraction) * saturation);
  float r = value, g = p, b = q;
  switch (sector) {
  case 0: r = value; g = t; b = p; break;
  case 1: r = q; g = value; b = p; break;
  case 2: r = p; g = value; b = t; break;
  case 3: r = p; g = q; b = value; break;
  case 4: r = t; g = p; b = value; break;
  default: r = value; g = p; b = q; break;
  }
  return 0xFF000000u |
         (static_cast<std::uint32_t>(r * 255.0f + 0.5f) << 16) |
         (static_cast<std::uint32_t>(g * 255.0f + 0.5f) << 8) |
         static_cast<std::uint32_t>(b * 255.0f + 0.5f);
}

static void colorToHsv(std::uint32_t color, float &hue, float &saturation,
                       float &value) {
  const float r = ((color >> 16) & 0xFF) / 255.0f;
  const float g = ((color >> 8) & 0xFF) / 255.0f;
  const float b = (color & 0xFF) / 255.0f;
  const float maximum = (std::max)(r, (std::max)(g, b));
  const float minimum = (std::min)(r, (std::min)(g, b));
  const float delta = maximum - minimum;
  value = maximum;
  saturation = maximum > 0.0f ? delta / maximum : 0.0f;
  hue = 0.0f;
  if (delta > 0.0001f) {
    if (maximum == r)
      hue = std::fmod((g - b) / delta, 6.0f);
    else if (maximum == g)
      hue = (b - r) / delta + 2.0f;
    else
      hue = (r - g) / delta + 4.0f;
    hue /= 6.0f;
    if (hue < 0.0f)
      hue += 1.0f;
  }
}

bool isEditorActive() { return s_activeNumericId >= 0 || s_activeHexId >= 0; }

void clearEditorText() {
  if (s_activeHexId >= 0) s_hexBuffer.clear();
  else if (s_activeNumericId >= 0) s_numericBuffer.clear();
}

void cancelInlineEditors() {
  s_activeNumericId = -1;
  s_numericBuffer.clear();
  s_numericCommit = false;
  s_numericCancel = false;
  s_activeHexId = -1;
  s_hexBuffer.clear();
  s_hexCommit = false;
  s_hexCancel = false;
}

bool handleEditorMessage(UINT msg, WPARAM wParam, LPARAM) {
  if (s_activeNumericId < 0 && s_activeHexId < 0)
    return false;
  if (msg == WM_KILLFOCUS) {
    if (s_activeNumericId >= 0) s_numericCancel = true;
    if (s_activeHexId >= 0) s_hexCancel = true;
    return true;
  }
  if (msg == WM_KEYDOWN) {
    if (wParam == VK_ESCAPE) {
      if (s_activeNumericId >= 0) s_numericCancel = true;
      if (s_activeHexId >= 0) s_hexCancel = true;
      return true;
    }
    if (wParam == VK_RETURN) {
      if (s_activeNumericId >= 0) s_numericCommit = true;
      if (s_activeHexId >= 0) s_hexCommit = true;
      return true;
    }
    if (wParam == 'V' && (GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
      if (OpenClipboard(nullptr)) {
        if (HANDLE data = GetClipboardData(CF_TEXT)) {
          if (const char *text = static_cast<const char *>(GlobalLock(data))) {
            for (const char *p = text; *p; ++p) {
              if (s_activeHexId >= 0 && s_hexBuffer.size() < 7) {
                const char c = static_cast<char>(std::toupper(
                    static_cast<unsigned char>(*p)));
                if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') ||
                    (c == '#' && s_hexBuffer.empty()))
                  s_hexBuffer.push_back(c);
              } else if (s_activeNumericId >= 0 &&
                         s_numericBuffer.size() < 20) {
                char c = *p == ',' ? '.' : *p;
                if ((c >= '0' && c <= '9') || c == '.' || c == '-')
                  s_numericBuffer.push_back(c);
              }
            }
            GlobalUnlock(data);
          }
        }
        CloseClipboard();
      }
      return true;
    }
  }
  if (msg == WM_CHAR) {
    const char c = static_cast<char>(wParam);
    if (s_activeHexId >= 0) {
      if (c == 8) {
        if (!s_hexBuffer.empty()) s_hexBuffer.pop_back();
      } else if (c == 13) {
        s_hexCommit = true;
      } else if (s_hexBuffer.size() < 7) {
        const char upper = static_cast<char>(
            std::toupper(static_cast<unsigned char>(c)));
        if ((upper >= '0' && upper <= '9') ||
            (upper >= 'A' && upper <= 'F') ||
            (upper == '#' && s_hexBuffer.empty()))
          s_hexBuffer.push_back(upper);
      }
    } else {
      if (c == 8) {
        if (!s_numericBuffer.empty()) s_numericBuffer.pop_back();
      } else if (c == 13) {
        s_numericCommit = true;
      } else if (s_numericBuffer.size() < 20 &&
                 ((c >= '0' && c <= '9') || c == '.' || c == ',' ||
                  c == '-')) {
        s_numericBuffer.push_back(c == ',' ? '.' : c);
      }
    }
    return true;
  }
  return false;
}

bool drawNumericInput(int id, float x, float y, float w, float h, float &value,
                      float minValue, float maxValue, int decimals,
                      const char *suffix, float mx, float my, bool clickEvent,
                      float alpha) {
  const bool hovered = mx >= x && mx <= x + w && my >= y && my <= y + h;
  bool changed = false;
  if (clickEvent && hovered) {
    s_activeNumericId = id;
    char valueText[32]{};
    std::snprintf(valueText, sizeof(valueText), "%.*f",
                  std::clamp(decimals, 0, 4), value);
    s_numericBuffer = valueText;
    s_numericCommit = false;
    s_numericCancel = false;
  } else if (clickEvent && s_activeNumericId == id) {
    s_numericCommit = true;
  }

  const bool active = s_activeNumericId == id;
  if (active && s_numericCancel) {
    cancelInlineEditors();
  } else if (active && s_numericCommit) {
    char *end = nullptr;
    const float entered = std::strtof(s_numericBuffer.c_str(), &end);
    if (end != s_numericBuffer.c_str() && end && *end == '\0' &&
        std::isfinite(entered)) {
      const float clamped = std::clamp(entered, minValue, maxValue);
      changed = clamped != value;
      value = clamped;
    }
    cancelInlineEditors();
  }

  const bool focused = s_activeNumericId == id;
  glDisable(GL_TEXTURE_2D);
  drawTextInput(x, y, w, h, focused, hovered, alpha);
  glEnable(GL_TEXTURE_2D);
  std::string display;
  if (focused) {
    display = s_numericBuffer;
    if ((GetTickCount64() / 500) % 2 == 0)
      display += '|';
  } else {
    char valueText[48]{};
    std::snprintf(valueText, sizeof(valueText), "%.*f%s",
                  std::clamp(decimals, 0, 4), value, suffix ? suffix : "");
    display = valueText;
  }
  ClickGUIState::g_guiFont.drawString(
      x + 7.0f, y + h * 0.5f - 6.0f, display.c_str(),
      applyAlpha(focused ? ClickGUITheme::textPrimary()
                         : ClickGUITheme::accent(),
                 alpha),
      0.38f);
  return changed;
}

float colorPickerHeight(bool includeRainbow) {
  return includeRainbow ? 230.0f : 196.0f;
}

bool drawColorPicker(int id, float x, float y, float width,
                     std::uint32_t &color, float mx, float my, bool lClick,
                     bool clickEvent, float alpha, bool *rainbow) {
  PickerState &state = s_pickerStates[id];
  const std::uint32_t opaqueColor = 0xFF000000u | (color & 0x00FFFFFFu);
  if (!state.initialized ||
      (!state.draggingSv && !state.draggingHue && s_activeHexId != id &&
       opaqueColor != state.synchronizedColor)) {
    colorToHsv(opaqueColor, state.hue, state.saturation, state.value);
    state.synchronizedColor = opaqueColor;
    state.initialized = true;
  }

  const float pickerH = colorPickerHeight(rainbow != nullptr);
  glDisable(GL_TEXTURE_2D);
  drawThemeCard(x - 8.0f, y - 8.0f, width + 16.0f, pickerH + 16.0f,
                isHovered(mx, my, x - 8.0f, y - 8.0f, width + 16.0f,
                          pickerH + 16.0f),
                alpha);

  const float svX = x;
  const float svY = y;
  const float svW = (std::max)(120.0f, width);
  const float svH = 104.0f;
  const std::uint32_t hueColor = hsvToColor(state.hue, 1.0f, 1.0f);
  const float hueR = ((hueColor >> 16) & 0xFF) / 255.0f;
  const float hueG = ((hueColor >> 8) & 0xFF) / 255.0f;
  const float hueB = (hueColor & 0xFF) / 255.0f;
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glShadeModel(GL_SMOOTH);
  glBegin(GL_QUADS);
  glColor4f(1, 1, 1, alpha); glVertex2f(svX, svY);
  glColor4f(hueR, hueG, hueB, alpha); glVertex2f(svX + svW, svY);
  glColor4f(hueR, hueG, hueB, alpha); glVertex2f(svX + svW, svY + svH);
  glColor4f(1, 1, 1, alpha); glVertex2f(svX, svY + svH);
  glEnd();
  glBegin(GL_QUADS);
  glColor4f(0, 0, 0, 0); glVertex2f(svX, svY);
  glColor4f(0, 0, 0, 0); glVertex2f(svX + svW, svY);
  glColor4f(0, 0, 0, alpha); glVertex2f(svX + svW, svY + svH);
  glColor4f(0, 0, 0, alpha); glVertex2f(svX, svY + svH);
  glEnd();

  const float cursorX = svX + state.saturation * svW;
  const float cursorY = svY + (1.0f - state.value) * svH;
  glShadeModel(GL_FLAT);
  glColor4f(1, 1, 1, alpha);
  glLineWidth(1.5f);
  glBegin(GL_LINE_LOOP);
  for (int index = 0; index < 18; ++index) {
    const float angle = index * 6.2831853f / 18.0f;
    glVertex2f(cursorX + std::cos(angle) * 5.0f,
               cursorY + std::sin(angle) * 5.0f);
  }
  glEnd();
  glLineWidth(1.0f);

  if (isHovered(mx, my, svX, svY, svW, svH) && lClick &&
      !state.draggingHue)
    state.draggingSv = true;
  bool changed = false;
  if (state.draggingSv) {
    if (lClick) {
      state.saturation = std::clamp((mx - svX) / svW, 0.0f, 1.0f);
      state.value = std::clamp(1.0f - (my - svY) / svH, 0.0f, 1.0f);
      changed = true;
    } else {
      state.draggingSv = false;
    }
  }

  const float hueX = x;
  const float hueY = svY + svH + 8.0f;
  const float hueH = 12.0f;
  static const float stops[7][3] = {
      {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {0, 1, 1},
      {0, 0, 1}, {1, 0, 1}, {1, 0, 0}};
  glShadeModel(GL_SMOOTH);
  for (int index = 0; index < 6; ++index) {
    const float left = hueX + svW * index / 6.0f;
    const float right = hueX + svW * (index + 1) / 6.0f;
    glBegin(GL_QUADS);
    glColor4f(stops[index][0], stops[index][1], stops[index][2], alpha);
    glVertex2f(left, hueY); glVertex2f(left, hueY + hueH);
    glColor4f(stops[index + 1][0], stops[index + 1][1],
              stops[index + 1][2], alpha);
    glVertex2f(right, hueY + hueH); glVertex2f(right, hueY);
    glEnd();
  }
  const float hueCursor = hueX + state.hue * svW;
  glShadeModel(GL_FLAT);
  glColor4f(1, 1, 1, alpha);
  glBegin(GL_LINES);
  glVertex2f(hueCursor, hueY - 2.0f);
  glVertex2f(hueCursor, hueY + hueH + 2.0f);
  glEnd();
  glEnable(GL_TEXTURE_2D);
  if (isHovered(mx, my, hueX, hueY - 4.0f, svW, hueH + 8.0f) && lClick &&
      !state.draggingSv)
    state.draggingHue = true;
  if (state.draggingHue) {
    if (lClick) {
      state.hue = std::clamp((mx - hueX) / svW, 0.0f, 0.9999f);
      changed = true;
    } else {
      state.draggingHue = false;
    }
  }

  std::uint32_t selected = hsvToColor(state.hue, state.saturation, state.value);
  const float controlsY = hueY + hueH + 9.0f;
  glDisable(GL_TEXTURE_2D);
  RenderUtils::drawRoundedRect(x, controlsY, 28.0f, 26.0f, 5.0f, selected,
                               alpha);
  glEnable(GL_TEXTURE_2D);
  const float hexX = x + 36.0f;
  const float hexW = 90.0f;
  const bool hexHovered = isHovered(mx, my, hexX, controlsY, hexW, 26.0f);
  if (clickEvent && hexHovered) {
    s_activeHexId = id;
    char buffer[12]{};
    std::snprintf(buffer, sizeof(buffer), "#%06X", selected & 0xFFFFFFu);
    s_hexBuffer = buffer;
    s_hexCommit = s_hexCancel = false;
    s_activeNumericId = -1;
  } else if (clickEvent && s_activeHexId == id) {
    s_hexCommit = true;
  }
  if (s_activeHexId == id && s_hexCancel) {
    s_activeHexId = -1;
    s_hexBuffer.clear();
    s_hexCancel = false;
  } else if (s_activeHexId == id && s_hexCommit) {
    std::string digits = s_hexBuffer;
    if (!digits.empty() && digits.front() == '#') digits.erase(digits.begin());
    if (digits.size() == 6) {
      char *end = nullptr;
      const unsigned long parsed = std::strtoul(digits.c_str(), &end, 16);
      if (end && *end == '\0') {
        selected = 0xFF000000u | static_cast<std::uint32_t>(parsed);
        colorToHsv(selected, state.hue, state.saturation, state.value);
        changed = true;
      }
    }
    s_activeHexId = -1;
    s_hexBuffer.clear();
    s_hexCommit = false;
  }
  glDisable(GL_TEXTURE_2D);
  drawTextInput(hexX, controlsY, hexW, 26.0f, s_activeHexId == id,
                hexHovered, alpha);
  glEnable(GL_TEXTURE_2D);
  char selectedHex[12]{};
  std::snprintf(selectedHex, sizeof(selectedHex), "#%06X",
                selected & 0xFFFFFFu);
  std::string hexDisplay = s_activeHexId == id ? s_hexBuffer : selectedHex;
  if (s_activeHexId == id && (GetTickCount64() / 500) % 2 == 0)
    hexDisplay += '|';
  ClickGUIState::g_guiFont.drawString(
      hexX + 8.0f, controlsY + 7.0f, hexDisplay.c_str(),
      applyAlpha(ClickGUITheme::textPrimary(), alpha), 0.38f);

  static const std::uint32_t presets[8] = {
      0xFF3D6EF5, 0xFF19B0FF, 0xFF2EE6B8, 0xFF43E08B,
      0xFF9B6BF5, 0xFFFA3EC0, 0xFFFF5436, 0xFFFFA319};
  const float presetStart = x + 136.0f;
  const float presetGap = 5.0f;
  const float presetSize = std::clamp(
      (svW - (presetStart - x) - presetGap * 7.0f) / 8.0f, 16.0f, 26.0f);
  float presetX = presetStart;
  glDisable(GL_TEXTURE_2D);
  for (int index = 0; index < 8; ++index) {
    const bool presetHovered =
        isHovered(mx, my, presetX, controlsY, presetSize, 26.0f);
    if ((selected & 0xFFFFFFu) == (presets[index] & 0xFFFFFFu) ||
        presetHovered)
      RenderUtils::drawRoundedOutline(
          presetX - 2.0f, controlsY - 2.0f, presetSize + 4.0f, 30.0f, 5.0f,
          1.0f, 0xFFFFFFFF, (presetHovered ? 0.5f : 0.9f) * alpha);
    RenderUtils::drawRoundedRect(presetX, controlsY, presetSize, 26.0f, 4.0f,
                                 presets[index], alpha);
    if (clickEvent && presetHovered) {
      selected = presets[index];
      colorToHsv(selected, state.hue, state.saturation, state.value);
      changed = true;
    }
    presetX += presetSize + presetGap;
  }
  glEnable(GL_TEXTURE_2D);

  if (rainbow) {
    const float rainbowY = controlsY + 36.0f;
    const bool rainbowHovered =
        isHovered(mx, my, x, rainbowY, 130.0f, 26.0f);
    glDisable(GL_TEXTURE_2D);
    drawSwitch(100000 + id, x, rainbowY + 4.0f, *rainbow,
               rainbowHovered, alpha);
    glEnable(GL_TEXTURE_2D);
    ClickGUIState::g_guiFont.drawString(
        x + 52.0f, textY(rainbowY + 4.0f, 18.0f, 0.40f), "Rainbow",
        applyAlpha(ClickGUITheme::textPrimary(), alpha), 0.40f);
    if (clickEvent && rainbowHovered)
      *rainbow = !*rainbow;
  }

  if (changed) {
    selected = hsvToColor(state.hue, state.saturation, state.value);
    color = selected;
    state.synchronizedColor = selected;
  }
  return changed;
}

void setMouseGrabbed(bool grabbed) {
  JNIEnv *env = lc->getEnv();
  if (!env)
    return;
  jclass mouseCls = lc->GetClass("org.lwjgl.input.Mouse");
  if (!mouseCls)
    return;
  jmethodID m_setGrabbed =
      env->GetStaticMethodID(mouseCls, "setGrabbed", "(Z)V");
  if (env->ExceptionCheck()) env->ExceptionClear();
  jmethodID m_isGrabbed = env->GetStaticMethodID(mouseCls, "isGrabbed", "()Z");
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (m_isGrabbed) {
    const bool now = env->CallStaticBooleanMethod(mouseCls, m_isGrabbed) == JNI_TRUE;
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (now == grabbed) return;
  }
  if (m_setGrabbed) {
    env->CallStaticVoidMethod(mouseCls, m_setGrabbed, grabbed);
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
}

bool isIngame() {
  JNIEnv *env = lc->getEnv();
  if (!env)
    return false;
  jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
  if (!mcCls)
    return false;
  jmethodID m_getMc = Remap::staticMethodID(env, mcCls, "getMinecraft", "()Lnet/minecraft/client/Minecraft;");
  if (!m_getMc) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    m_getMc = Remap::staticMethodID(env, mcCls, "func_71410_x", "()Lnet/minecraft/client/Minecraft;");
  }
  if (!m_getMc) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    m_getMc = Remap::staticMethodID(env, mcCls, "A", "()Lave;");
  }
  if (!m_getMc) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    return false;
  }
  jobject mcObj = env->CallStaticObjectMethod(mcCls, m_getMc);
  if (!mcObj)
    return false;

  jfieldID f_player = lc->GetFieldID(mcCls, "thePlayer", "Lnet/minecraft/client/entity/EntityPlayerSP;", "field_71439_g", "h");
  if (env->ExceptionCheck()) env->ExceptionClear();
  jobject player = f_player ? env->GetObjectField(mcObj, f_player) : nullptr;
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (!player) {
    env->DeleteLocalRef(mcObj);
    return false;
  }
  env->DeleteLocalRef(player);

  jfieldID f_world = lc->GetFieldID(mcCls, "theWorld", "Lnet/minecraft/client/multiplayer/WorldClient;", "field_71441_e", "f");
  if (env->ExceptionCheck()) env->ExceptionClear();
  jobject world = f_world ? env->GetObjectField(mcObj, f_world) : nullptr;
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (!world) {
    env->DeleteLocalRef(mcObj);
    return false;
  }
  env->DeleteLocalRef(world);

  jfieldID f_screen = Remap::fieldID(env, mcCls, "currentScreen", "Lnet/minecraft/client/gui/GuiScreen;");
  if (!f_screen) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    f_screen = Remap::fieldID(env, mcCls, "field_71462_r", "Lnet/minecraft/client/gui/GuiScreen;");
  }
  if (!f_screen) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    f_screen = Remap::fieldID(env, mcCls, "m", "Laxu;");
  }
  if (!f_screen) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    env->DeleteLocalRef(mcObj);
    return true;
  }
  jobject screen = env->GetObjectField(mcObj, f_screen);
  if (env->ExceptionCheck()) env->ExceptionClear();
  bool ingame = (screen == nullptr);
  if (screen)
    env->DeleteLocalRef(screen);
  env->DeleteLocalRef(mcObj);
  return ingame;
}

void drawSwitch(int id, float x, float y, bool enabled, bool hovered,
                float alpha) {
  using namespace ClickGUITheme;
  const bool glass = (style() == Style::LiquidGlass);

  float w = 34.0f;
  float h = 18.0f;

  static std::unordered_map<int, float> anims;
  if (anims.find(id) == anims.end())
    anims[id] = enabled ? 1.0f : 0.0f;
  anims[id] += ((enabled ? 1.0f : 0.0f) - anims[id]) * 0.22f;
  float t = anims[id];

  if (glass) {
    // background pill (bp)
    DWORD off = 0x33FFFFFF; // glassy off state
    DWORD on  = accent();
    DWORD bg  = RenderUtils::lerpColor(off, on, t);
    if (hovered)
      bg = RenderUtils::lerpColor(bg, 0xFFFFFFFF, 0.12f);
    Render::LiquidGlass::drawRect(x, y, w, h, h / 2.0f, alpha, bg);
    
    float pad = 2.5f;
    float knobD = h - 2 * pad;
    float knobX = x + pad + t * (w - h);
    
    RenderUtils::drawCircle(knobX + knobD / 2.0f, y + h / 2.0f,
                            knobD / 2.0f + 1.5f, 0x55000000,
                            0.8f * alpha); // knob shadow
    
    RenderUtils::drawCircle(knobX + knobD / 2.0f, y + h / 2.0f,
                            knobD / 2.0f, 0xFFFFFFFF, alpha);
                            
    RenderUtils::drawCircle(knobX + knobD / 2.0f - 1, y + h / 2.0f - 1,
                            (knobD / 2.0f) * 0.55f, 0x66FFFFFF,
                            alpha); 
    return;
  }

  w = 44.0f;
  h = 25.0f;
  y -= 3.5f;
  const float r = h * 0.5f;
  if (t > 0.01f)
    RenderUtils::drawGlow(x, y, w, h, r, accent(), 0.22f * t * alpha);
  DWORD track = RenderUtils::lerpColor(surface2(), accent(), t);
  RenderUtils::drawRoundedRect(x, y, w, h, r, track, colorA(track) * alpha);
  DWORD bd = RenderUtils::lerpColor(hairlineStrong(), 0xFF5E86F7, t);
  RenderUtils::drawRoundedOutline(x, y, w, h, r, 1.0f, bd,
                                  colorA(bd) * (0.5f + 0.3f * (1.0f - t)) * alpha);
  const float knobR = 9.5f;
  float kcx = x + 2.0f + t * 21.0f + knobR;
  float kcy = y + h * 0.5f;
  RenderUtils::drawCircle(kcx, kcy + 1.5f, knobR, 0x55000000, 0.6f * alpha);
  RenderUtils::drawCircle(kcx, kcy, knobR, 0xFFFFFFFF, alpha);
}

bool drawSlider(int id, float x, float y, float w, float h, float &val, float minVal, float maxVal, float mx, float my, bool lClick, float alpha) {
  bool interacting = false;
  float knobR = h / 2.0f;

  const float hitPadX = knobR + 3.0f;
  const float hitPadY = knobR + 5.0f;
  const bool hovered = mx >= x - hitPadX && mx <= x + w + hitPadX &&
                       my >= y - hitPadY && my <= y + h + hitPadY;
  if (!lClick)
    s_activeSliderId = -1;
  else if (s_activeSliderId < 0 && hovered)
    s_activeSliderId = id;

  if (lClick && s_activeSliderId == id) {
    if (s_activeNumericId == id)
      cancelInlineEditors();
    interacting = true;
    float pct = (mx - x) / w;
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 1.0f) pct = 1.0f;
    val = minVal + pct * (maxVal - minVal);
  }
  
  float pct = (val - minVal) / (maxVal - minVal);
  if (pct < 0.0f) pct = 0.0f;
  if (pct > 1.0f) pct = 1.0f;
  
  bool glass = (Config::getClickGuiTheme() == "LiquidGlass");
  if (glass) {
    Render::LiquidGlass::drawRect(x, y + h/2.0f - 2.0f, w, 4.0f, 2.0f, alpha, 0x33FFFFFF);
    Render::LiquidGlass::drawRect(x, y + h/2.0f - 2.0f, w * pct, 4.0f, 2.0f, alpha, ClickGUITheme::accent());
    float kx = x + w * pct;
    RenderUtils::drawCircle(kx, y + h/2.0f, knobR + 1.0f, 0x55000000, alpha * 0.8f);
    RenderUtils::drawCircle(kx, y + h/2.0f, knobR, 0xFFFFFFFF, alpha);
  } else {
    using namespace ClickGUITheme;
    RenderUtils::drawRoundedRect(x, y + h/2.0f - 1.5f, w, 3.0f, 1.5f,
                                 0xFF202025, alpha * 0.7f);
    if (w * pct > 0.5f) {
      RenderUtils::drawRoundedRect(x, y + h/2.0f - 1.5f, w * pct, 3.0f, 1.5f,
                                   accent(), alpha);
    }
    float kx = x + w * pct;
    RenderUtils::drawCircle(kx, y + h/2.0f + 0.5f, 6.0f, 0x44000000, 0.5f * alpha);
    RenderUtils::drawCircle(kx, y + h/2.0f, 6.0f, 0xFFFFFFFF, alpha);
  }
  
  return interacting;
}

namespace {
DWORD bgCol(DWORD def, float shade) {
  DWORD c = Config::getClickGuiBgColor();
  if (c == 0) return def;
  c |= 0xFF000000;
  return shade >= 0.0f ? RenderUtils::lerpColor(c, 0xFFFFFFFF, shade)
                       : RenderUtils::lerpColor(c, 0xFF000000, -shade);
}

struct PanelWash {
  float cx, cy, radius;
  DWORD color;
  float alpha;
};

void drawRoundedWashes(float x, float y, float w, float h, float r,
                       const PanelWash *washes, int count) {
  const float PI = 3.1415926535f;
  if (w <= 0.0f || h <= 0.0f) return;
  if (r < 0.0f) r = 0.0f;
  if (r > w * 0.5f) r = w * 0.5f;
  if (r > h * 0.5f) r = h * 0.5f;

  constexpr int kArc = 8;
  constexpr int kEdge = 20;
  constexpr int kRings = 18;
  constexpr int kPts = 4 * (kArc + kEdge);
  static float ox[kPts], oy[kPts];

  const float cxs[4] = {x + r, x + w - r, x + w - r, x + r};
  const float cys[4] = {y + r, y + r, y + h - r, y + h - r};
  const float start[4] = {PI, PI * 1.5f, 0.0f, PI * 0.5f};
  int n = 0;
  for (int c = 0; c < 4; ++c) {
    for (int s = 0; s < kArc; ++s) {  // corner arc
      const float a = start[c] + (PI * 0.5f) * (float)s / (float)kArc;
      ox[n] = cxs[c] + cosf(a) * r;
      oy[n] = cys[c] + sinf(a) * r;
      ++n;
    }
    const float ea = start[c] + PI * 0.5f;
    const float x0 = cxs[c] + cosf(ea) * r, y0 = cys[c] + sinf(ea) * r;
    const int nc = (c + 1) % 4;
    const float x1 = cxs[nc] + cosf(start[nc]) * r;
    const float y1 = cys[nc] + sinf(start[nc]) * r;
    for (int s = 0; s < kEdge; ++s) {
      const float t = (float)s / (float)kEdge;
      ox[n] = x0 + (x1 - x0) * t;
      oy[n] = y0 + (y1 - y0) * t;
      ++n;
    }
  }

  const float mx = x + w * 0.5f, my = y + h * 0.5f;
  GLint prevShade = GL_SMOOTH;
  glGetIntegerv(GL_SHADE_MODEL, &prevShade);
  glShadeModel(GL_SMOOTH);
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  for (int wi = 0; wi < count; ++wi) {
    const PanelWash &wv = washes[wi];
    if (wv.alpha <= 0.0f || wv.radius <= 0.0f) continue;
    const float cr = ((wv.color >> 16) & 0xFF) / 255.0f;
    const float cg = ((wv.color >> 8) & 0xFF) / 255.0f;
    const float cb = (wv.color & 0xFF) / 255.0f;
    auto vtx = [&](float px, float py) {
      const float dx = px - wv.cx, dy = py - wv.cy;
      float f = 1.0f - sqrtf(dx * dx + dy * dy) / wv.radius;
      if (f < 0.0f) f = 0.0f;
      glColor4f(cr, cg, cb, wv.alpha * f);
      glVertex2f(px, py);
    };
    for (int k = 0; k < kRings; ++k) {
      const float s0 = (float)k / (float)kRings;
      const float s1 = (float)(k + 1) / (float)kRings;
      glBegin(GL_TRIANGLE_STRIP);
      for (int i = 0; i <= kPts; ++i) {
        const int j = i % kPts;
        vtx(mx + (ox[j] - mx) * s0, my + (oy[j] - my) * s0);
        vtx(mx + (ox[j] - mx) * s1, my + (oy[j] - my) * s1);
      }
      glEnd();
    }
  }

  glShadeModel((GLenum)prevShade);
  glEnable(GL_TEXTURE_2D);
}
} // namespace

void drawThemePanel(float x, float y, float w, float h, float alpha) {
  using namespace ClickGUITheme;
  const float r = panelRadius();

  if (style() == Style::LiquidGlass) {
    Render::LiquidGlass::drawRect(x, y, w, h, r, alpha, panelBg(), true);
    return;
  }

  for (int i = 6; i >= 1; --i) {
    float sp = i * 2.0f;
    RenderUtils::drawRoundedRect(x - sp, y - sp, w + 2.0f * sp, h + 2.0f * sp,
                                 r + sp, 0x000000,
                                 0.05f * (1.0f - i / 7.0f) * alpha);
  }
  DWORD bd = hairlineStrong();
  DWORD bg = panelBg();
  RenderUtils::drawRoundedRect(x - 1, y - 1, w + 2, h + 2, r,
                                bd, colorA(bd) * alpha);
  RenderUtils::drawRoundedRect(x, y, w, h, r, bg, colorA(bg) * alpha);

  if (!Config::isClickGuiBgGlow())
    return;

  float t = (float)GetTickCount64() / 1000.0f;
  float ph1 = (sinf(t / 2.6f) + 1.0f) * 0.5f;
  float ph2 = (sinf(t / 3.4f + 2.0f) + 1.0f) * 0.5f;
  float ph3 = (sinf(t / 4.1f + 4.0f) + 1.0f) * 0.5f;

  const PanelWash washes[3] = {
      {x + w * 0.85f, y + h * 0.82f, h * 1.2f,
       RenderUtils::lerpColor(bgCol(0xFF8A5BE8, 0.0f), bgCol(0xFFB44DE0, 0.18f), ph1),
       0.40f * alpha},
      {x + w * 0.12f, y + h * 0.18f, h * 0.8f,
       RenderUtils::lerpColor(bgCol(0xFF4D6FE0, -0.20f), bgCol(0xFF5B8AF0, -0.05f), ph2),
       0.28f * alpha},
      {x + w * 0.45f, y + h * 1.02f, h * 0.95f,
       RenderUtils::lerpColor(bgCol(0xFFD8559E, 0.10f), bgCol(0xFF8A5BE8, 0.0f), ph3),
       0.20f * alpha},
  };
  drawRoundedWashes(x, y, w, h, r, washes, 3);
}

void drawThemeSidebar(float x, float y, float w, float h, float alpha) {
  using namespace ClickGUITheme;
  const float r = panelRadius();
  DWORD bg = sidebarBg();
  RenderUtils::drawRoundedRect(x, y, w, h, r, bg, colorA(bg) * alpha);
  RenderUtils::drawRect(x + w - 12, y, 12, h, bg, colorA(bg) * alpha);
  DWORD sep = (style() == Style::LiquidGlass) ? 0xFFFFFFFF : border();
  float sepA = (style() == Style::LiquidGlass) ? 0.13f : 1.0f;
  RenderUtils::drawRect(x + w, y + 16, 1, h - 32, sep,
                        sepA * (sep == border() ? colorA(sep) : 1.0f) * alpha);
}

void drawThemeCard(float x, float y, float w, float h, bool hovered,
                   float alpha, bool active) {
  using namespace ClickGUITheme;
  const float r = std::min(cardRadius(), std::max(5.0f, h * 0.28f));
  const bool bigCard = (h >= 48.0f && w >= 120.0f);

  static std::unordered_map<long long, float> s_hov;
  if (s_hov.size() > 1024) s_hov.clear();
  long long key = (long long)(x * 2.0f) * 1000003LL + (long long)(y * 2.0f);
  float &hv = s_hov[key];
  animTo(hv, hovered ? 1.0f : 0.0f, 16.0f);
  float act = active ? 1.0f : 0.0f;
  float strip = bigCard ? (hv > act ? hv : act) : act;

  DWORD fill = RenderUtils::lerpColor(cardBg(), cardHover(), hv);

  if (style() == Style::LiquidGlass) {
    Render::LiquidGlass::drawRect(x, y, w, h, r, alpha, fill);
    if (strip > 0.01f && bigCard)
      RenderUtils::drawRoundedRect(x + 5, y + 10, 2.5f, h - 20, 1.25f,
                                   accent(), strip * alpha);
    return;
  }

  RenderUtils::drawRoundedRect(x, y, w, h, r, fill, colorA(fill) * alpha);
  DWORD bd = RenderUtils::lerpColor(hairline(), hairlineStrong(),
                                    hv > act ? hv : act);
  RenderUtils::drawRoundedOutline(x, y, w, h, r, 1.0f, bd, colorA(bd) * alpha);
  if (strip > 0.01f && bigCard) {
    RenderUtils::drawGlow(x + 3.0f, y + 12.0f, 2.5f, h - 24.0f, 1.25f, accent(),
                          0.18f * strip * alpha);
    RenderUtils::drawRoundedRect(x + 3.0f, y + 12.0f, 2.5f, h - 24.0f, 1.25f,
                                 accent(), strip * alpha);
  }
}

void drawThemeButton(float x, float y, float w, float h, bool hovered,
                     bool pressed, float alpha) {
  using namespace ClickGUITheme;
  const float r = std::min(buttonRadius(), std::max(4.0f, h * 0.3f));
  if (style() == Style::LiquidGlass) {
    if (hovered)
      RenderUtils::drawRoundedRect(x - 2, y - 2, w + 4, h + 4, r + 2, accent(),
                                   0.25f * alpha);
    RenderUtils::drawRoundedRect(x, y, w, h, r, 0xFF0A0A12, 0.55f * alpha);
    DWORD fill = (pressed || hovered) ? cardHover() : cardBg();
    Render::LiquidGlass::drawRect(x, y, w, h, r, alpha, fill);
    return;
  }
  DWORD fill = (hovered || pressed) ? surface2() : surface1();
  RenderUtils::drawRoundedRect(x, y, w, h, r, fill, colorA(fill) * alpha);
  DWORD bd = (hovered || pressed) ? hairlineStrong() : hairline();
  RenderUtils::drawRoundedOutline(x, y, w, h, r, 1.0f, bd, colorA(bd) * alpha);
}

void drawSectionLabel(float x, float y, const std::string &text, float alpha) {
  if (!ClickGUIState::s_moduleSearch.empty()) return;
  std::string up = text;
  for (auto &c : up)
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
  ClickGUIState::g_guiFont.drawString(
      x, y, up, applyAlpha(ClickGUITheme::textMuted(), alpha), 0.38f);
}

float textY(float boxY, float boxH, float scale) {
  return std::round(boxY + boxH * 0.5f - 23.5f * scale);
}

float textW(const std::string &text, float scale) {
  return ClickGUIState::g_guiFont.getStringWidth(text) * (scale / 0.5f);
}

void drawTextV(float x, float boxY, float boxH, const std::string &text,
               uint32_t color, float scale) {
  ClickGUIState::g_guiFont.drawString(std::round(x), textY(boxY, boxH, scale),
                                      text, color, scale);
}

void drawTextC(float boxX, float boxY, float boxW, float boxH,
               const std::string &text, uint32_t color, float scale) {
  float w = textW(text, scale);
  ClickGUIState::g_guiFont.drawString(std::round(boxX + (boxW - w) * 0.5f),
                                      textY(boxY, boxH, scale), text, color,
                                      scale);
}

void drawTextR(float rightX, float boxY, float boxH, const std::string &text,
               uint32_t color, float scale) {
  float w = textW(text, scale);
  ClickGUIState::g_guiFont.drawString(std::round(rightX - w),
                                      textY(boxY, boxH, scale), text, color,
                                      scale);
}

void drawSearchText(float x, float y, const std::string &text, uint32_t color,
                    float scale) {
  auto &font = ClickGUIState::g_guiFont;
  const std::string &query = ClickGUIState::s_moduleSearch;
  if (query.empty() || text.empty()) {
    font.drawString(x, y, text, color, scale);
    return;
  }

  auto lower = [](std::string v) {
    for (auto &c : v) c = (char)::tolower((unsigned char)c);
    return v;
  };
  const std::string lt = lower(text);
  std::vector<std::string> tokens;
  {
    std::istringstream iss(lower(query));
    std::string tok;
    while (iss >> tok)
      if (tok.size() >= 2 || query.size() == 1) tokens.push_back(tok);
  }

  std::vector<std::pair<size_t, size_t>> ranges;
  for (const auto &tok : tokens) {
    size_t pos = lt.find(tok);
    if (pos == std::string::npos) continue;
    bool overlap = false;
    for (auto &r : ranges)
      if (pos < r.first + r.second && r.first < pos + tok.size()) overlap = true;
    if (!overlap) ranges.push_back({pos, tok.size()});
  }

  const float a = ((color >> 24) & 0xFF) / 255.0f;
  const DWORD acc = ClickGUITheme::accent();
  if (!ranges.empty()) {
    glDisable(GL_TEXTURE_2D);
    for (auto &r : ranges) {
      float px = x + textW(text.substr(0, r.first), scale);
      float w = textW(text.substr(r.first, r.second), scale);
      RenderUtils::drawRoundedRect(px - 2.0f, y + 9.0f * scale, w + 4.0f,
                                   29.0f * scale, 3.0f, acc, 0.22f * a);
    }
    glEnable(GL_TEXTURE_2D);
  }
  font.drawString(x, y, text, color, scale);
  if (!ranges.empty()) {
    const DWORD hi = RenderUtils::lerpColor(acc, 0xFFFFFFFF, 0.45f);
    for (auto &r : ranges) {
      float px = x + textW(text.substr(0, r.first), scale);
      font.drawString(px, y, text.substr(r.first, r.second),
                      ClickGUITheme::applyAlpha(hi, a), scale);
    }
  }
}

void setGuiScale(float s) { s_guiScale = (s > 0.1f) ? s : 1.0f; }
float guiScale() { return s_guiScale; }

static LARGE_INTEGER s_frameLast = {};
static float s_frameDt = 1.0f / 60.0f;

void beginFrame() {
  static LARGE_INTEGER s_freq = [] {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f;
  }();
  LARGE_INTEGER now;
  QueryPerformanceCounter(&now);
  if (s_frameLast.QuadPart != 0) {
    float dt = (float)((double)(now.QuadPart - s_frameLast.QuadPart) /
                       (double)s_freq.QuadPart);
    s_frameDt = std::clamp(dt, 0.0005f, 0.1f);
  }
  s_frameLast = now;
}

float frameDt() { return s_frameDt; }

void animTo(float &v, float target, float speed) {
  float k = 1.0f - std::exp(-speed * s_frameDt);
  v += (target - v) * k;
  if (std::fabs(target - v) < 0.002f)
    v = target;
}

float cardExpandHeight(const char *key, float target) {
  static std::unordered_map<std::string, float> s_heights;
  auto it = s_heights.find(key);
  if (it == s_heights.end()) {
    s_heights.emplace(key, target);
    return target;
  }
  float &h = it->second;
  animTo(h, target, 16.0f);
  if (std::fabs(target - h) < 0.5f) h = target;
  return h;
}

CardClip::CardClip(float x, float y, float w, float h, bool active) {
  if (!active) return;
  m_on = true;
  m_hadScissor = glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE;
  glGetIntegerv(GL_SCISSOR_BOX, m_prev);
  GLint vp[4] = {0, 0, 0, 0};
  glGetIntegerv(GL_VIEWPORT, vp);
  const float gs = s_guiScale;
  int bx = (int)std::floor(x * gs);
  int bw = (int)std::ceil(w * gs);
  int bh = (int)std::ceil(h * gs);
  int by = vp[3] - ((int)std::floor(y * gs) + bh);
  if (m_hadScissor) {
    const int x1 = std::max(bx, m_prev[0]), y1 = std::max(by, m_prev[1]);
    const int x2 = std::min(bx + bw, m_prev[0] + m_prev[2]);
    const int y2 = std::min(by + bh, m_prev[1] + m_prev[3]);
    bx = x1; by = y1; bw = std::max(0, x2 - x1); bh = std::max(0, y2 - y1);
  }
  glEnable(GL_SCISSOR_TEST);
  glScissor(bx, by, bw, bh);
}

CardClip::~CardClip() {
  if (!m_on) return;
  glScissor(m_prev[0], m_prev[1], m_prev[2], m_prev[3]);
  if (!m_hadScissor) glDisable(GL_SCISSOR_TEST);
}

void drawDropdownButton(float x, float y, float w, float h, const char *text,
                        bool hovered, bool open, float alpha) {
  using namespace ClickGUITheme;
  const float r = std::min(controlRadius(), std::max(4.0f, h * 0.26f));
  glDisable(GL_TEXTURE_2D);
  if (style() == Style::LiquidGlass) {
    RenderUtils::drawRoundedRect(x, y, w, h, r, 0xFF0A0A12, 0.45f * alpha);
    Render::LiquidGlass::drawRect(x, y, w, h, r, alpha,
                                  (hovered || open) ? cardHover() : cardBg());
    if (open)
      RenderUtils::drawRoundedOutline(x, y, w, h, r, 1.0f, accentBorder(),
                                      colorA(accentBorder()) * alpha);
  } else {
    DWORD fill = (hovered || open) ? surface2() : surface1();
    RenderUtils::drawRoundedRect(x, y, w, h, r, fill, colorA(fill) * alpha);
    DWORD bd = open ? accentBorder() : (hovered ? hairlineStrong() : hairline());
    RenderUtils::drawRoundedOutline(x, y, w, h, r, 1.0f, bd, colorA(bd) * alpha);
  }
  glEnable(GL_TEXTURE_2D);
  drawTextV(x + 10.0f, y, h, text ? text : "",
            applyAlpha(textPrimary(), alpha), 0.40f);
  drawChevron(x + w - 13.0f, y + h * 0.5f, 3.2f, open, textSecondary(),
              alpha);
}

static long long s_ddKbMenu = 0;
static int s_ddKbIndex = -1;
static int s_ddKbDelta = 0;
static bool s_ddKbEnter = false;

void dropdownKeyInput(int delta, bool enter) {
  s_ddKbDelta += delta;
  if (enter) s_ddKbEnter = true;
}

void dropdownKeyReset() {
  s_ddKbMenu = 0;
  s_ddKbIndex = -1;
  s_ddKbDelta = 0;
  s_ddKbEnter = false;
}

int drawDropdownMenu(float x, float y, float w, const char *const *items,
                     int count, int selected, float mx, float my,
                     bool clickEvent, float anim, float alpha) {
  using namespace ClickGUITheme;
  if (anim <= 0.01f || count <= 0)
    return -1;

  int kbIndex = -1;
  bool kbPick = false;
  if (anim > 0.8f) {
    const long long menuKey = (long long)(x * 2.0f) * 1000003LL + (long long)(y * 2.0f);
    if (menuKey != s_ddKbMenu) {
      s_ddKbMenu = menuKey;
      s_ddKbIndex = -1;
    }
    if (s_ddKbDelta != 0) {
      if (s_ddKbIndex < 0) s_ddKbIndex = selected >= 0 ? selected : 0;
      s_ddKbIndex = ((s_ddKbIndex + s_ddKbDelta) % count + count) % count;
      s_ddKbDelta = 0;
    }
    kbIndex = s_ddKbIndex;
    if (s_ddKbEnter) {
      s_ddKbEnter = false;
      kbPick = true;
    }
  }
  const float itemH = 26.0f;
  const float pad = 4.0f;
  const float r = 7.0f;
  const float a = alpha * anim;
  const float yy = y + 4.0f - (1.0f - anim) * 6.0f;
  const float hh = pad * 2.0f + itemH * count;

  glDisable(GL_TEXTURE_2D);
  const bool glass = (style() == Style::LiquidGlass);
  RenderUtils::drawRoundedRect(x - 1.0f, yy + 2.0f, w + 2.0f, hh + 3.0f,
                               r + 1.0f, 0xFF000000, 0.35f * a);
  if (glass) {
    RenderUtils::drawRoundedRect(x, yy, w, hh, r, 0xFF0A0A12, 0.82f * a);
    Render::LiquidGlass::drawRect(x, yy, w, hh, r, a, cardBg());
  } else {
    RenderUtils::drawRoundedRect(x, yy, w, hh, r, 0xFF121419, 0.98f * a);
    RenderUtils::drawRoundedOutline(x, yy, w, hh, r, 1.0f, hairlineStrong(),
                                    colorA(hairlineStrong()) * a);
  }

  int clicked = -1;
  for (int i = 0; i < count; ++i) {
    float iy = yy + pad + i * itemH;
    bool hov = isHovered(mx, my, x + pad, iy, w - pad * 2.0f, itemH) ||
               (i == kbIndex);
    bool sel = (i == selected);
    glDisable(GL_TEXTURE_2D);
    if (hov) {
      if (glass)
        Render::LiquidGlass::drawRect(x + pad, iy, w - pad * 2.0f, itemH, 5.0f,
                                      a, cardHover());
      else
        RenderUtils::drawRoundedRect(x + pad, iy, w - pad * 2.0f, itemH, 5.0f,
                                     0xFFFFFFFF, 0.06f * a);
    }
    if (sel)
      RenderUtils::drawCircle(x + w - pad - 10.0f, iy + itemH * 0.5f, 2.5f,
                              accent(), a);
    glEnable(GL_TEXTURE_2D);
    uint32_t tc = sel ? textPrimary() : (hov ? 0xFFE4E6EA : textSecondary());
    drawTextV(x + pad + 8.0f, iy, itemH, items[i], applyAlpha(tc, a), 0.40f);
    if (clickEvent && hov && anim > 0.8f)
      clicked = i;
  }
  if (kbPick) clicked = (kbIndex >= 0) ? kbIndex : (selected >= 0 ? selected : -1);
  if (clicked >= 0) dropdownKeyReset();
  return clicked;
}

int drawSegmented(float x, float y, float w, float h,
                  const char *const *labels, int count, int selected,
                  float mx, float my, bool clickEvent, float alpha) {
  using namespace ClickGUITheme;
  if (count <= 0)
    return -1;
  const float r = std::max(4.0f, h * 0.3f);
  const float segW = w / (float)count;

  glDisable(GL_TEXTURE_2D);
  const bool glass = (style() == Style::LiquidGlass);
  if (glass) {
    RenderUtils::drawRoundedRect(x, y, w, h, r, 0xFF0A0A12, 0.45f * alpha);
    Render::LiquidGlass::drawRect(x, y, w, h, r, alpha, cardBg());
  } else {
    DWORD ins = inset();
    RenderUtils::drawRoundedRect(x, y, w, h, r, ins, colorA(ins) * alpha);
    RenderUtils::drawRoundedOutline(x, y, w, h, r, 1.0f, hairline(),
                                    colorA(hairline()) * alpha);
  }

  static std::unordered_map<long long, float> s_pos;
  if (s_pos.size() > 256) s_pos.clear();
  long long key = (long long)(x * 2.0f) * 1000003LL + (long long)(y * 2.0f);
  auto it = s_pos.find(key);
  if (it == s_pos.end())
    it = s_pos.emplace(key, (float)selected).first;
  animTo(it->second, (float)selected, 18.0f);
  float selX = x + 2.0f + it->second * segW;
  if (glass) {
    Render::LiquidGlass::drawRect(selX, y + 2.0f, segW - 4.0f, h - 4.0f,
                                  std::max(3.0f, r - 2.0f), alpha, cardHover());
  } else {
    DWORD sf = surface2();
    RenderUtils::drawRoundedRect(selX, y + 2.0f, segW - 4.0f, h - 4.0f,
                                 std::max(3.0f, r - 2.0f), sf,
                                 colorA(sf) * 1.6f * alpha);
    RenderUtils::drawRoundedOutline(selX, y + 2.0f, segW - 4.0f, h - 4.0f,
                                    std::max(3.0f, r - 2.0f), 1.0f,
                                    hairlineStrong(),
                                    colorA(hairlineStrong()) * alpha);
  }
  glEnable(GL_TEXTURE_2D);

  int clicked = -1;
  for (int i = 0; i < count; ++i) {
    float sx = x + i * segW;
    bool hov = isHovered(mx, my, sx, y, segW, h);
    uint32_t tc = (i == selected) ? textPrimary()
                                  : (hov ? 0xFFD0D3D9 : textMuted());
    drawTextC(sx, y, segW, h, labels[i], applyAlpha(tc, alpha), 0.36f);
    if (clickEvent && hov && i != selected)
      clicked = i;
  }
  return clicked;
}

void drawChevron(float ccx, float ccy, float s, bool open, uint32_t col,
                 float alpha) {
  float r = ((col >> 16) & 0xFF) / 255.0f;
  float g = ((col >> 8) & 0xFF) / 255.0f;
  float b = (col & 0xFF) / 255.0f;
  float a = (((col >> 24) & 0xFF) / 255.0f) * alpha;
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_LINE_SMOOTH);
  glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
  glLineWidth(1.6f);
  glColor4f(r, g, b, a);
  glBegin(GL_LINE_STRIP);
  if (open) {  // pointing up
    glVertex2f(ccx - s, ccy + s * 0.5f);
    glVertex2f(ccx, ccy - s * 0.5f);
    glVertex2f(ccx + s, ccy + s * 0.5f);
  } else {     // pointing down
    glVertex2f(ccx - s, ccy - s * 0.5f);
    glVertex2f(ccx, ccy + s * 0.5f);
    glVertex2f(ccx + s, ccy - s * 0.5f);
  }
  glEnd();
  glLineWidth(1.0f);
  glEnable(GL_TEXTURE_2D);
}

void drawTextInput(float x, float y, float w, float h, bool focused,
                   bool hovered, float alpha) {
  using namespace ClickGUITheme;
  DWORD ins = inset();
  RenderUtils::drawRoundedRect(x, y, w, h, controlRadius(), ins,
                               colorA(ins) * alpha);
  if (focused && ClickGUIState::s_inputSelected)
    RenderUtils::drawRoundedRect(x + 4.0f, y + 4.0f, w - 8.0f, h - 8.0f, 3.0f,
                                 accent(), 0.45f * alpha);
  DWORD bd = focused ? ((accent() & 0x00FFFFFF) | 0x80000000)
                     : (hovered ? hairlineStrong() : hairline());
  RenderUtils::drawRoundedOutline(x, y, w, h, controlRadius(), 1.0f, bd,
                                  colorA(bd) * alpha);
}

void drawThemeTabIndicator(float x, float y, float w, float h, float alpha) {
  using namespace ClickGUITheme;
  if (style() == Style::LiquidGlass) {
    RenderUtils::drawRoundedRect(x - 3, y - 3, w + 6, h + 6, h / 2.0f + 3.0f,
                                  accent(), 0.18f * alpha);
    Render::LiquidGlass::drawRect(x, y, w, h, h / 2.0f, 0.85f * alpha, cardHover());
    RenderUtils::drawRoundedRect(x + 6, y + 8, 3, h - 16, 1.5f,
                                  accent(), alpha);
    return;
  }
  const float pr = pillRadius();
  RenderUtils::drawGlow(x, y, w, h, pr, accent(), 0.16f * alpha);
  DWORD soft = accentSoft();
  RenderUtils::drawRoundedRect(x, y, w, h, pr, soft, colorA(soft) * alpha);
  DWORD bdc = accentBorder();
  RenderUtils::drawRoundedOutline(x, y, w, h, pr, 1.0f, bdc, colorA(bdc) * alpha);
  RenderUtils::drawRoundedRect(x + 6.0f, y + 8.0f, 3.0f, h - 16.0f, 1.5f,
                               accent(), alpha);
}

void drawThemeBackground(float screenW, float screenH, float alpha) {
  drawThemeBackground(screenW, screenH, -1.0f, -1.0f, alpha);
}

namespace {
typedef void(WINAPI *PFN_BlendFuncSeparateLocal)(GLenum, GLenum, GLenum, GLenum);

PFN_BlendFuncSeparateLocal bgBlendFuncSeparate() {
  static bool s_tried = false;
  static PFN_BlendFuncSeparateLocal s_fn = nullptr;
  if (!s_tried) {
    s_tried = true;
    s_fn = (PFN_BlendFuncSeparateLocal)wglGetProcAddress("glBlendFuncSeparate");
    if (!s_fn)
      s_fn = (PFN_BlendFuncSeparateLocal)wglGetProcAddress("glBlendFuncSeparateEXT");
  }
  return s_fn;
}

struct BgFan {
  float cx, cy, r;
  DWORD color;
  float a;
  bool additive;
};

void bgFanGeometry(const BgFan &f) {
  const float r = ((f.color >> 16) & 0xFF) / 255.0f;
  const float g = ((f.color >> 8) & 0xFF) / 255.0f;
  const float b = (f.color & 0xFF) / 255.0f;
  glBegin(GL_TRIANGLE_FAN);
  glColor4f(r, g, b, f.a);
  glVertex2f(f.cx, f.cy);
  glColor4f(r, g, b, 0.0f);
  for (int i = 0; i <= 48; ++i) {
    const float an = (float)i * 6.2831853f / 48.0f;
    glVertex2f(f.cx + cosf(an) * f.r, f.cy + sinf(an) * f.r);
  }
  glEnd();
}
} // namespace

namespace {
void bgRoundedQuad(float screenW, float screenH, float x, float y, float w,
                   float h, float r) {
  const float PI = 3.1415926535f;
  if (r < 0.0f) r = 0.0f;
  if (r > w * 0.5f) r = w * 0.5f;
  if (r > h * 0.5f) r = h * 0.5f;
  const float cxs[4] = {x + r, x + w - r, x + w - r, x + r};
  const float cys[4] = {y + r, y + r, y + h - r, y + h - r};
  const float start[4] = {PI, PI * 1.5f, 0.0f, PI * 0.5f};
  auto vtx = [&](float px, float py) {
    glTexCoord2f(px / screenW, 1.0f - py / screenH);
    glVertex2f(px, py);
  };
  glBegin(GL_TRIANGLE_FAN);
  vtx(x + w * 0.5f, y + h * 0.5f);
  for (int c = 0; c < 4; ++c)
    for (int s = 0; s <= 8; ++s) {
      const float a = start[c] + (PI * 0.5f) * (float)s / 8.0f;
      vtx(cxs[c] + cosf(a) * r, cys[c] + sinf(a) * r);
    }
  vtx(cxs[0] + cosf(start[0]) * r, cys[0] + sinf(start[0]) * r);
  glEnd();
}

struct BgClip {
  bool on = false;
  float x = 0, y = 0, w = 0, h = 0, r = 0;
};
BgClip s_bgClip;
} // namespace

void drawThemeBackgroundClipped(float screenW, float screenH, float mx, float my,
                                float alpha, float cx, float cy, float cw,
                                float ch, float cr) {
  if (cw <= 0.0f || ch <= 0.0f) return;
  s_bgClip = {true, cx, cy, cw, ch, cr};
  drawThemeBackground(screenW, screenH, mx, my, alpha);
  s_bgClip.on = false;
}

namespace {
struct SmoothShadeScope {
  GLint prev = GL_SMOOTH;
  SmoothShadeScope() { glGetIntegerv(GL_SHADE_MODEL, &prev); glShadeModel(GL_SMOOTH); }
  ~SmoothShadeScope() { glShadeModel((GLenum)prev); }
};
} // namespace

void drawThemeBackground(float screenW, float screenH, float mx, float my, float alpha) {
  using namespace ClickGUITheme;
  SmoothShadeScope _smooth;
  const float themeMult = (style() == Style::LiquidGlass) ? 0.75f : 1.0f;

  float t = (float)GetTickCount64() / 1000.0f;
  float ph1 = (sinf(t / 3.0f) + 1.0f) * 0.5f;
  float ph2 = (sinf(t / 3.8f + 2.0f) + 1.0f) * 0.5f;
  float ph3 = (sinf(t / 4.6f + 4.0f) + 1.0f) * 0.5f;

  DWORD purple1 = RenderUtils::lerpColor(bgCol(0xFF8A5BE8, 0.0f), bgCol(0xFFB44DE0, 0.18f), ph1);
  DWORD blue1   = RenderUtils::lerpColor(bgCol(0xFF4D6FE0, -0.20f), bgCol(0xFF5B8AF0, -0.05f), ph2);
  DWORD pink1   = RenderUtils::lerpColor(bgCol(0xFFD8559E, 0.10f), bgCol(0xFF8A5BE8, 0.0f), ph3);
  DWORD purple2 = RenderUtils::lerpColor(bgCol(0xFFB44DE0, 0.18f), bgCol(0xFF8A5BE8, 0.0f), ph1);

  const float k = alpha * themeMult;
  BgFan fans[10];
  int n = 0;
  fans[n++] = {screenW * 0.92f, screenH * 0.46f, screenH * 1.35f, purple1, 0.40f * k, false};
  fans[n++] = {screenW * 0.05f, screenH * 0.30f, screenH * 1.15f, blue1,   0.32f * k, false};
  fans[n++] = {screenW * 0.78f, screenH * 1.05f, screenH * 1.05f, pink1,   0.28f * k, false};
  fans[n++] = {screenW * 1.02f, screenH * 0.12f, screenH * 0.85f, purple2, 0.25f * k, false};
  fans[n++] = {screenW * 0.92f, screenH * 0.46f, screenH * 1.10f, purple1, 0.25f * k, true};
  fans[n++] = {screenW * 0.05f, screenH * 0.30f, screenH * 0.90f, blue1,   0.18f * k, true};

  if (mx >= 0.0f && my >= 0.0f) {
    static float s_smoothMx = mx;
    static float s_smoothMy = my;
    animTo(s_smoothMx, mx, 9.0f);
    animTo(s_smoothMy, my, 9.0f);
    fans[n++] = {s_smoothMx, s_smoothMy, screenH * 0.70f,
                 RenderUtils::lerpColor(bgCol(0xFF9A55F5, 0.05f), bgCol(0xFFB44DE0, 0.18f), ph1),
                 0.42f * k, false};
    fans[n++] = {mx, my, screenH * 0.42f, bgCol(0xFF9E68FF, 0.10f), 0.36f * k, false};
    fans[n++] = {mx, my, screenH * 0.30f, bgCol(0xFFB785FF, 0.30f), 0.32f * k, true};
    fans[n++] = {mx, my, screenH * 0.14f, bgCol(0xFFE0C4FF, 0.65f), 0.28f * k, true};
  }

  static Framebuffer s_bgFbo;
  static bool s_fboFailed = false;
  PFN_BlendFuncSeparateLocal blendSep = bgBlendFuncSeparate();
  const int fw = std::max(16, (int)(screenW * s_guiScale / 4.0f));
  const int fh = std::max(16, (int)(screenH * s_guiScale / 4.0f));
  GLint lastFbo = 0;
  if (blendSep && glBindFramebuffer)
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &lastFbo);
  if (!s_fboFailed && blendSep && glBindFramebuffer) {
    s_bgFbo.resize(fw, fh);
    if (!s_bgFbo.isInitialized()) s_fboFailed = true;
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)lastFbo);
  }

  if (!s_fboFailed && blendSep && s_bgFbo.isInitialized()) {
    GLint vp[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, vp);
    GLfloat clearCol[4] = {0, 0, 0, 0};
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearCol);
    const GLboolean hadScissor = glIsEnabled(GL_SCISSOR_TEST);

    s_bgFbo.bind();
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, fw, fh);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    for (int i = 0; i < n; ++i) {
      if (fans[i].a <= 0.0f || fans[i].r <= 0.0f) continue;
      if (fans[i].additive)
        blendSep(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
      else
        blendSep(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                 GL_ONE_MINUS_SRC_ALPHA);
      bgFanGeometry(fans[i]);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)lastFbo);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glClearColor(clearCol[0], clearCol[1], clearCol[2], clearCol[3]);
    if (hadScissor) glEnable(GL_SCISSOR_TEST);

    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, s_bgFbo.getTexture());
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    if (s_bgClip.on) {
      bgRoundedQuad(screenW, screenH, s_bgClip.x, s_bgClip.y, s_bgClip.w,
                    s_bgClip.h, s_bgClip.r);
    } else {
      glBegin(GL_QUADS);
      glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, 0.0f);
      glTexCoord2f(1.0f, 1.0f); glVertex2f(screenW, 0.0f);
      glTexCoord2f(1.0f, 0.0f); glVertex2f(screenW, screenH);
      glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, screenH);
      glEnd();
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return;
  }

  const GLboolean hadSc = glIsEnabled(GL_SCISSOR_TEST);
  GLint prevSc[4] = {0, 0, 0, 0};
  if (s_bgClip.on) {
    glGetIntegerv(GL_SCISSOR_BOX, prevSc);
    GLint vp[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, vp);
    const float gs = s_guiScale;
    const int sx = (int)std::floor(s_bgClip.x * gs);
    const int sy = (int)std::floor(s_bgClip.y * gs);
    const int sw = (int)std::ceil(s_bgClip.w * gs);
    const int sh = (int)std::ceil(s_bgClip.h * gs);
    glEnable(GL_SCISSOR_TEST);
    glScissor(sx, vp[3] - (sy + sh), sw, sh);
  }
  for (int i = 0; i < n; ++i)
    RenderUtils::drawRadialGlow(fans[i].cx, fans[i].cy, fans[i].r,
                                fans[i].color, fans[i].a, fans[i].additive);
  if (s_bgClip.on) {
    glScissor(prevSc[0], prevSc[1], prevSc[2], prevSc[3]);
    if (!hadSc) glDisable(GL_SCISSOR_TEST);
  }
}

bool shouldShowInSearch(const char* title, const char* desc) {
    using namespace ClickGUIState;
    if (s_moduleSearch.empty()) return true;
    if (!title) return false;
    std::string t = title;
    std::string d = desc ? desc : "";
    std::string ql = s_moduleSearch;
    for (auto &c : t) c = (char)::tolower((unsigned char)c);
    for (auto &c : d) c = (char)::tolower((unsigned char)c);
    for (auto &c : ql) c = (char)::tolower((unsigned char)c);

    if (t.find(ql) != std::string::npos) return true;
    if (!d.empty() && d.find(ql) != std::string::npos) return true;

    if (t.find("hitbox") != std::string::npos) {
      if (ql.find("hitbox") != std::string::npos ||
          ql.find("hitboxes") != std::string::npos ||
          ql.find("color") != std::string::npos ||
          ql.find("team") != std::string::npos) {
        return true;
      }
    }

    std::string combined = t + " " + d;
    std::istringstream iss(ql);
    std::string token;
    bool allTokensMatch = true;
    int tokenCount = 0;
    while (iss >> token) {
      tokenCount++;
      std::string rootToken = token;
      if (rootToken.size() > 4 && rootToken.ends_with("es")) rootToken.resize(rootToken.size() - 2);
      else if (rootToken.size() > 3 && rootToken.ends_with("s")) rootToken.resize(rootToken.size() - 1);

      if (combined.find(token) == std::string::npos && combined.find(rootToken) == std::string::npos) {
        allTokensMatch = false;
        break;
      }
    }
    if (tokenCount > 0 && allTokensMatch) return true;

    return false;
}

} // namespace ClickGUIHelpers
} // namespace Render
