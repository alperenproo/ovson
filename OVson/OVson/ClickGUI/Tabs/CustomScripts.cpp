#include "Tabs.h"
#include "../State.h"
#include "../Theme.h"
#include "../Helpers.h"
#include "../ClickGUI_Bridge.h"
#include "../../Java.h"
#include "../../Render/RenderUtils.h"
#include <gl/GL.h>
#include <cstdio>
#include <cstdint>

namespace Render {
namespace Tabs {

static bool doesModuleMatchCategory(const ClickGUIBridge::CustomJavaModule &mod, const char* targetCategory) {
  if (!targetCategory) return true;
  const std::string &cat = mod.category;
  if (_stricmp(targetCategory, "Plugins") == 0) {
    return (_stricmp(cat.c_str(), "plugins") == 0 ||
            _stricmp(cat.c_str(), "scripts") == 0 ||
            cat.empty());
  }
  if (_stricmp(targetCategory, "Utils") == 0) {
    return (_stricmp(cat.c_str(), "utils") == 0 || _stricmp(cat.c_str(), "util") == 0);
  }
  return (_stricmp(cat.c_str(), targetCategory) == 0);
}

void renderCustomScripts(TabCtx &ctx, const char* targetCategory) {
  using namespace ClickGUIState;
  using namespace ClickGUIHelpers;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  auto& customModules = ClickGUIBridge::getCachedModules();
  if (customModules.empty()) return;

  const bool isSearching = !s_moduleSearch.empty();

  int matchingCount = 0;
  for (const auto& mod : customModules) {
    if (!isSearching && !doesModuleMatchCategory(mod, targetCategory)) {
      continue;
    }
    if (isSearching && !shouldShowInSearch(mod.name.c_str(), mod.description.c_str())) {
      continue;
    }
    matchingCount++;
  }
  if (matchingCount == 0) return;

  drawSectionLabel(cx, cy, "Scripts", alpha);
  cy += 28;

  for (size_t mi = 0; mi < customModules.size(); mi++) {
    const auto& mod = customModules[mi];
    if (!isSearching && !doesModuleMatchCategory(mod, targetCategory)) {
      continue;
    }
    if (isSearching && !shouldShowInSearch(mod.name.c_str(), mod.description.c_str())) {
      continue;
    }
    
    float settingsH = 0;
    for (size_t si = 0; si < mod.settings.size(); si++) {
      if (mod.settings[si].kind == "toggle") settingsH += 32;
      else if (mod.settings[si].kind == "description") settingsH += 22;
      else if (mod.settings[si].kind == "group") settingsH += 26;
      else if (mod.settings[si].kind == "color") {
        settingsH += 32;
        JNIEnv *cenv = lc ? lc->getEnv() : nullptr;
        if (cenv && s_openPluginColor &&
            cenv->IsSameObject((jobject)s_openPluginColor, mod.settings[si].settingObj))
          settingsH += colorPickerHeight(false) + 10;
      }
      else if (mod.settings[si].kind == "button") settingsH += 36;
      else settingsH += 32;
    }
    // shared card layout: 62px title row, settings rows below, 8px bottom pad
    float cardH = kCardTopH + settingsH + 8.0f;
    float cardX = mainX + 190;
    float cardW = g_w - 210;
    bool hCard = isHovered(mx, my, cardX, cy - 5, cardW, cardH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy - 5, cardW, cardH, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy - 5), mod.name, applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);

    if (!mod.description.empty()) {
      drawSearchText(cx, cardDescY(cy - 5), mod.description.c_str(),
                           applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);
    }

    float swX = mainX + g_w - 65;
    // right edge of every control: the switch's, inside the card
    const float controlRight = swX + 34.0f;
    glDisable(GL_TEXTURE_2D);
    drawSwitch(500 + (int)mi, swX, cardSwitchY(cy - 5), mod.enabled, hCard, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && hCard && isHovered(mx, my, swX - 5, cardSwitchY(cy - 5) - 6, 55, 30)) {
      bool newEn = !mod.enabled;
      const_cast<ClickGUIBridge::CustomJavaModule&>(mod).enabled = newEn;
      ClickGUIBridge::setModuleEnabled(mod.moduleObj, newEn);
    }

    float setY = cy - 5 + kCardTopH;
    for (size_t si = 0; si < mod.settings.size(); si++) {
      const auto& set = mod.settings[si];
      const float indent = 14.0f * (float)set.depth;  // CustomGroup children
      const float cx = ctx.cx + indent;
      if (set.kind == "group") {
        drawSearchText(cx + 10, setY + 6, set.name.c_str(),
                       applyAlpha(ClickGUITheme::accent(), alpha), 0.38f);
        setY += 26;
        continue;
      }
      if (set.kind == "color") {
        drawSearchText(cx + 10, setY + 4, set.name.c_str(), applyAlpha(0xFFFFFFFF, alpha), 0.40f);
        JNIEnv *cenv = lc ? lc->getEnv() : nullptr;
        const bool open = cenv && s_openPluginColor &&
                          cenv->IsSameObject((jobject)s_openPluginColor, set.settingObj);
        const unsigned int argb = ClickGUIBridge::getColorValue(set.settingObj);
        const float bw = 64.0f, bh = 22.0f;
        const float bx = controlRight - bw, by = setY + 4.0f;
        const bool hb = hCard && isHovered(mx, my, bx, by, bw, bh);
        glDisable(GL_TEXTURE_2D);
        drawThemeButton(bx, by, bw, bh, hb, open, alpha);
        RenderUtils::drawRoundedRect(bx + 4.0f, by + 4.0f, bw - 8.0f, bh - 8.0f, 3.0f,
                                     (DWORD)(argb | 0xFF000000u), alpha);
        glEnable(GL_TEXTURE_2D);
        if (clickEvent && hb && cenv) {
          if (s_openPluginColor) cenv->DeleteGlobalRef((jobject)s_openPluginColor);
          s_openPluginColor = open ? nullptr : cenv->NewGlobalRef(set.settingObj);
        }
        setY += 32;
        if (open) {
          std::uint32_t c = argb;
          const float pw = (controlRight) - (cx + 10.0f);
          if (drawColorPicker(17000 + (int)(mi * 50 + si), cx + 10.0f, setY, pw, c, mx, my,
                              ctx.lClick, clickEvent, alpha)) {
            ClickGUIBridge::setColorValue(set.settingObj, (unsigned int)c);
          }
          setY += colorPickerHeight(false) + 10;
        }
        continue;
      }
      if (set.kind == "description") {
        drawSearchText(cx + 10, setY + 2, set.name.c_str(),
                             applyAlpha(0xFF909095, alpha), 0.36f);
        setY += 22;
      } else if (set.kind == "toggle") {
        bool togVal = ClickGUIBridge::getToggleValue(set.settingObj);
        bool hTog = hCard && my >= setY - 2 && my < setY + 28;
        drawSearchText(cx + 10, setY + 4, set.name.c_str(),
                             applyAlpha(0xFFFFFFFF, alpha), 0.42f);
        glDisable(GL_TEXTURE_2D);
        drawSwitch(600 + (int)(mi * 20 + si), swX, setY + 5, togVal, hTog, alpha);
        glEnable(GL_TEXTURE_2D);
        if (clickEvent && hTog) {
          ClickGUIBridge::setToggleValue(set.settingObj, !togVal);
        }
        setY += 32;
      } else if (set.kind == "button") {
        float btnW = 140.0f, btnH = 28.0f;
        float btnX = cx + 10;
        bool hBtn = hCard && isHovered(mx, my, btnX, setY, btnW, btnH);
        glDisable(GL_TEXTURE_2D);
        drawThemeButton(btnX, setY, btnW, btnH, hBtn, false, alpha);
        glEnable(GL_TEXTURE_2D);
        drawTextC(btnX, setY, btnW, btnH, set.name,
                  applyAlpha(hBtn ? 0xFFFFFFFF : 0xFFC0C0C5, alpha), 0.42f);
        if (clickEvent && hBtn) {
          ClickGUIBridge::clickButton(set.settingObj);
        }
        setY += 36;
      } else if (set.kind == "slider") {
        float slVal = ClickGUIBridge::getSliderValue(set.settingObj);
        float workingVal = slVal;
        drawSearchText(cx + 10, setY + 4, set.name.c_str(),
                             applyAlpha(0xFFFFFFFF, alpha), 0.40f);
        float valRight = controlRight;
        float numBoxW = 46.0f;
        float slW = 120.0f;
        float slX = valRight - numBoxW - 10.0f - slW;
        int sliderId = 15000 + (int)(mi * 50 + si);
        bool changed = drawSlider(sliderId, slX, setY + 11.0f, slW, 8.0f,
                                  workingVal, set.minVal, set.maxVal, mx, my, ctx.lClick, alpha);
        changed = drawNumericInput(sliderId, valRight - numBoxW, setY + 3.0f, numBoxW,
                                   24.0f, workingVal, set.minVal, set.maxVal, 1, "",
                                   mx, my, clickEvent, alpha) || changed;
        if (changed) {
          ClickGUIBridge::setSliderValue(set.settingObj, workingVal);
        }
        setY += 32;
      } else if (set.kind == "choice") {
        drawSearchText(cx + 10, setY + 4, set.name.c_str(),
                             applyAlpha(0xFFFFFFFF, alpha), 0.40f);
        std::string curChoice = ClickGUIBridge::getChoiceValue(set.settingObj);
        float rightX = controlRight;
        float curBtnX = rightX;
        float chipH = 24.0f;
        if (set.choices.size() > 6) {
          int cur = 0;
          for (size_t k = 0; k < set.choices.size(); ++k)
            if (set.choices[k] == curChoice) { cur = (int)k; break; }
          const int n = (int)set.choices.size();
          const float arrowW = 26.0f, valW = 170.0f;
          const float nextX = rightX - arrowW;
          const float valX = nextX - 4.0f - valW;
          const float prevX = valX - 4.0f - arrowW;
          const float by = setY + 3.0f;
          const bool hPrev = hCard && isHovered(mx, my, prevX, by, arrowW, chipH);
          const bool hNext = hCard && isHovered(mx, my, nextX, by, arrowW, chipH);
          glDisable(GL_TEXTURE_2D);
          drawThemeButton(prevX, by, arrowW, chipH, hPrev, false, alpha);
          drawThemeButton(valX, by, valW, chipH, false, true, alpha);
          drawThemeButton(nextX, by, arrowW, chipH, hNext, false, alpha);
          glEnable(GL_TEXTURE_2D);
          drawTextC(prevX, by, arrowW, chipH, "<", applyAlpha(hPrev ? 0xFFFFFFFF : 0xFFB0B0B8, alpha), 0.42f);
          drawTextC(nextX, by, arrowW, chipH, ">", applyAlpha(hNext ? 0xFFFFFFFF : 0xFFB0B0B8, alpha), 0.42f);
          std::string shown = curChoice;
          while (shown.size() > 3 && g_guiFont.getStringWidth(shown) * (0.38f / 0.5f) > valW - 14.0f)
            shown = shown.substr(0, shown.size() - 4) + "..";
          drawTextC(valX, by, valW, chipH, shown.c_str(), applyAlpha(0xFFFFFFFF, alpha), 0.38f);
          char counter[24];
          snprintf(counter, sizeof(counter), "%d/%d", cur + 1, n);
          float cw = g_guiFont.getStringWidth(counter) * (0.34f / 0.5f);
          drawSearchText(prevX - 8.0f - cw, textY(by, chipH, 0.34f), counter,
                         applyAlpha(0xFF6E6E78, alpha), 0.34f);
          if (clickEvent && (hPrev || hNext)) {
            const int next = hNext ? (cur + 1) % n : (cur - 1 + n) % n;
            ClickGUIBridge::setChoiceValue(set.settingObj, set.choices[next]);
          }
          setY += 32;
          continue;
        }
        for (int k = (int)set.choices.size() - 1; k >= 0; --k) {
          const std::string& ch = set.choices[k];
          float tw = g_guiFont.getStringWidth(ch.c_str()) * (0.38f / 0.5f);
          float bw = tw + 18.0f;
          if (bw < 45.0f) bw = 45.0f;
          curBtnX -= (bw + 6.0f);
          float btnX = curBtnX + 6.0f;
          float btnY = setY + 3.0f;
          bool hov = hCard && isHovered(mx, my, btnX, btnY, bw, chipH);
          bool sel = (curChoice == ch);
          glDisable(GL_TEXTURE_2D);
          drawThemeButton(btnX, btnY, bw, chipH, hov, sel, alpha);
          glEnable(GL_TEXTURE_2D);
          drawSearchText(btnX + (bw - tw) * 0.5f, textY(btnY, chipH, 0.38f), ch.c_str(),
                               applyAlpha(sel ? 0xFFFFFFFF : 0xFF808085, alpha), 0.38f);
          if (clickEvent && hov) {
            ClickGUIBridge::setChoiceValue(set.settingObj, ch);
          }
        }
        setY += 32;
      } else if (set.kind == "input") {
        drawSearchText(cx + 10, setY + 4, set.name.c_str(),
                             applyAlpha(0xFFFFFFFF, alpha), 0.40f);
        auto &edit = const_cast<ClickGUIBridge::CustomJavaSetting &>(set);
        // the box takes the room right of the name
        const float labelW = g_guiFont.getStringWidth(set.name) * (0.40f / 0.5f);
        const float inpH = 24.0f, inpY = setY + 3.0f;
        const float room = controlRight - (cx + 10.0f + labelW + 14.0f);
        const float inpW = room < 120.0f ? 120.0f : (room > 360.0f ? 360.0f : room);
        const float inpX = controlRight - inpW;
        const bool hInp = hCard && isHovered(mx, my, inpX, inpY, inpW, inpH);
        if (clickEvent && hInp && !edit.typingState) {
          ClickGUIBridge::commitInput();
          s_typingModuleSearch = false;
          edit.inputBuf = ClickGUIBridge::getInputValue(set.settingObj);
          edit.typingState = true;
        } else if (clickEvent && !hInp && edit.typingState) {
          ClickGUIBridge::commitInput();
        }
        const bool typing = edit.typingState;
        glDisable(GL_TEXTURE_2D);
        drawTextInput(inpX, inpY, inpW, inpH, typing, hInp, alpha);
        glEnable(GL_TEXTURE_2D);
        auto widthOf = [](const std::string &s) {
          return g_guiFont.getStringWidth(s) * (0.38f / 0.5f);
        };
        const float textW = inpW - 14.0f;
        std::string shown = typing ? edit.inputBuf : ClickGUIBridge::getInputValue(set.settingObj);
        // one UTF-8 character less at the end / at the start
        auto dropLast = [](std::string &s) {
          while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
          if (!s.empty()) s.pop_back();
        };
        auto dropFirst = [](std::string &s) {
          if (!s.empty()) s.erase(0, 1);
          while (!s.empty() && ((unsigned char)s[0] & 0xC0) == 0x80) s.erase(0, 1);
        };
        if (typing) {  // the end of the text, where the caret is
          while (!shown.empty() && widthOf(shown + "|") > textW) dropFirst(shown);
          if ((GetTickCount64() / 500) % 2 == 0) shown += "|";
        } else if (widthOf(shown) > textW) {
          while (!shown.empty() && widthOf(shown + "..") > textW) dropLast(shown);
          shown += "..";
        }
        g_guiFont.drawString(inpX + 7.0f, textY(inpY, inpH, 0.38f), shown,
                             applyAlpha(0xFFFFFFFF, alpha), 0.38f);
        setY += 32;
      } else if (set.kind == "keybind") {
        drawSearchText(cx + 10, setY + 4, set.name.c_str(),
                             applyAlpha(0xFFFFFFFF, alpha), 0.40f);
        JNIEnv *kenv = lc ? lc->getEnv() : nullptr;
        const bool capturing = kenv && s_waitingPluginKeybind &&
                               kenv->IsSameObject((jobject)s_waitingPluginKeybind, set.settingObj);
        const int code = ClickGUIBridge::getKeybindValue(set.settingObj);
        const std::string label = capturing ? std::string("Press a key...")
                                            : ClickGUIBridge::lwjglKeyName(code);
        float rightX = controlRight;
        float bw = 120.0f, bh = 24.0f;
        float bx = rightX - bw, by = setY + 3.0f;
        bool hb = hCard && isHovered(mx, my, bx, by, bw, bh);
        glDisable(GL_TEXTURE_2D);
        drawThemeButton(bx, by, bw, bh, hb, capturing, alpha);
        glEnable(GL_TEXTURE_2D);
        float tw = g_guiFont.getStringWidth(label) * (0.38f / 0.5f);
        drawSearchText(bx + (bw - tw) * 0.5f, textY(by, bh, 0.38f), label.c_str(),
                       applyAlpha(capturing ? ClickGUITheme::accent() : 0xFFE0E0E6, alpha), 0.38f);
        if (clickEvent && hb && kenv) {
          if (s_waitingPluginKeybind) kenv->DeleteGlobalRef((jobject)s_waitingPluginKeybind);
          s_waitingPluginKeybind = capturing ? nullptr : kenv->NewGlobalRef(set.settingObj);
        }
        setY += 32;
      } else {
        drawSearchText(cx + 10, setY + 4, set.name.c_str(),
                             applyAlpha(0xFFCCCCCC, alpha), 0.40f);
        setY += 32;
      }
    }
    cy += (int)cardH + 15;
  }
}

} // namespace Tabs
} // namespace Render
