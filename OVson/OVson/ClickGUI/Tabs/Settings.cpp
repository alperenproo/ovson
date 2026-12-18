#include "Tabs.h"
#include "../../Utils/ThreadTracker.h"
#include "../State.h"
#include "../Theme.h"
#include "../Helpers.h"
#include "../ClickGUI.h"
#include "../../Render/RenderUtils.h"
#include "../../Render/NotificationManager.h"
#include "../../Config/Config.h"
#include <Windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#pragma comment(lib, "comdlg32.lib")
#include <cstdint>
#include <gl/GL.h>
#include <string>

namespace Render { class ClickGUI; }

namespace Render {
namespace Tabs {

// ---- cards of renderSettings ----

static void settingsCardHypixelAPIKey(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Hypixel API Key", "Hypixel API key token credentials stats player lookups")) {
    float cardH = 96.0f;
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);
    float boxX = cardX + 16.0f;
    float boxY = cy + 50.0f;
    float boxW = cardW - 32.0f;
    float boxH = 32.0f;
    bool hBox = isHovered(mx, my, boxX, boxY, boxW, boxH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Hypixel API Key", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Official token for player statistics, winstreaks & party lookups", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    glDisable(GL_TEXTURE_2D);
    drawTextInput(boxX, boxY, boxW, boxH, s_typingApiKey, hBox, alpha);
    glEnable(GL_TEXTURE_2D);

    if (!s_typingApiKey)
      s_apiKeyInput = Config::getApiKey();

    std::string dispKey;
    DWORD textCol = 0xFFFFFFFF;
    if (s_typingApiKey) {
      dispKey = s_apiKeyInput;
      if ((GetTickCount64() / 500) % 2 == 0)
        dispKey += "|";
    } else {
      if (s_apiKeyInput.empty()) {
        dispKey = "Click to enter Hypixel API Key...";
        textCol = 0xFF6C6C78;
      } else {
        dispKey = std::string(s_apiKeyInput.length(), '*');
      }
    }
    drawTextV(boxX + 12.0f, boxY, boxH, dispKey, applyAlpha(textCol, alpha), 0.42f);

    if (clickEvent && hBox) {
      s_typingApiKey = true;
      s_typingSearch = s_typingModuleSearch = s_typingAutoGG = s_typingUrchinKey =
          s_typingSeraphKey = s_typingAuroraApiKey = s_typingPrefix = false;
      NotificationManager::getInstance()->add("Input", "Hypixel API Key focused",
                                              NotificationType::Info);
    } else if (clickEvent && s_typingApiKey) {
      Config::setApiKey(s_apiKeyInput);
      Config::save();
      NotificationManager::getInstance()->add("Settings", "Hypixel API Key Saved",
                                              NotificationType::Success);
      s_typingApiKey = false;
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardAuroraAPIKey(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Aurora API Key", "Aurora API key token credentials tags history lookups")) {
    float cardH = 96.0f;
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);
    float boxX = cardX + 16.0f;
    float boxY = cy + 50.0f;
    float boxW = cardW - 32.0f;
    float boxH = 32.0f;
    bool hBox = isHovered(mx, my, boxX, boxY, boxW, boxH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Aurora API Key", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Aurora database token for UUID caching, player tags & history", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    glDisable(GL_TEXTURE_2D);
    drawTextInput(boxX, boxY, boxW, boxH, s_typingAuroraApiKey, hBox, alpha);
    glEnable(GL_TEXTURE_2D);

    if (!s_typingAuroraApiKey)
      s_auroraApiKeyInput = Config::getAuroraApiKey();

    std::string dispAurora;
    DWORD textCol = 0xFFFFFFFF;
    if (s_typingAuroraApiKey) {
      dispAurora = s_auroraApiKeyInput;
      if ((GetTickCount64() / 500) % 2 == 0)
        dispAurora += "|";
    } else {
      if (s_auroraApiKeyInput.empty()) {
        dispAurora = "Click to enter Aurora API Key...";
        textCol = 0xFF6C6C78;
      } else {
        dispAurora = std::string(s_auroraApiKeyInput.length(), '*');
      }
    }
    drawTextV(boxX + 12.0f, boxY, boxH, dispAurora, applyAlpha(textCol, alpha), 0.42f);

    if (clickEvent && hBox) {
      s_typingAuroraApiKey = true;
      s_typingApiKey = s_typingSearch = s_typingModuleSearch = s_typingAutoGG =
          s_typingUrchinKey = s_typingSeraphKey = s_typingPrefix = false;
      NotificationManager::getInstance()->add("Input", "Aurora Key focused",
                                              NotificationType::Info);
    } else if (clickEvent && s_typingAuroraApiKey) {
      Config::setAuroraApiKey(s_auroraApiKeyInput);
      Config::save();
      NotificationManager::getInstance()->add("Settings", "Aurora Key Saved",
                                              NotificationType::Success);
      s_typingAuroraApiKey = false;
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardUrchinAPIKey(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Urchin API Key", "Urchin API key token tagging service")) {
    float cardH = 96.0f;
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);
    float boxX = cardX + 16.0f;
    float boxY = cy + 50.0f;
    float boxW = cardW - 32.0f;
    float boxH = 32.0f;
    bool hBox = isHovered(mx, my, boxX, boxY, boxW, boxH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Urchin API Key", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Urchin tagging service token for player tag lookups", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    glDisable(GL_TEXTURE_2D);
    drawTextInput(boxX, boxY, boxW, boxH, s_typingUrchinKey, hBox, alpha);
    glEnable(GL_TEXTURE_2D);

    if (!s_typingUrchinKey)
      s_urchinKeyInput = Config::getUrchinApiKey();

    std::string dispUrchin;
    DWORD textCol = 0xFFFFFFFF;
    if (s_typingUrchinKey) {
      dispUrchin = s_urchinKeyInput;
      if ((GetTickCount64() / 500) % 2 == 0)
        dispUrchin += "|";
    } else {
      if (s_urchinKeyInput.empty()) {
        dispUrchin = "Click to enter Urchin API Key...";
        textCol = 0xFF6C6C78;
      } else {
        dispUrchin = std::string(s_urchinKeyInput.length(), '*');
      }
    }
    drawTextV(boxX + 12.0f, boxY, boxH, dispUrchin, applyAlpha(textCol, alpha), 0.42f);

    if (clickEvent && hBox) {
      s_typingUrchinKey = true;
      s_typingApiKey = s_typingSearch = s_typingModuleSearch = s_typingAutoGG =
          s_typingSeraphKey = s_typingAuroraApiKey = s_typingPrefix = false;
      s_urchinKeyInput = Config::getUrchinApiKey();
    } else if (clickEvent && s_typingUrchinKey) {
      Config::setUrchinApiKey(s_urchinKeyInput);
      Config::save();
      NotificationManager::getInstance()->add("Settings", "Urchin API Key Saved",
                                              NotificationType::Success);
      s_typingUrchinKey = false;
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardSeraphAPIKey(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Seraph API Key", "Seraph API key token tagging service")) {
    float cardH = 96.0f;
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);
    float boxX = cardX + 16.0f;
    float boxY = cy + 50.0f;
    float boxW = cardW - 32.0f;
    float boxH = 32.0f;
    bool hBox = isHovered(mx, my, boxX, boxY, boxW, boxH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Seraph API Key", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Seraph tagging service token for player tag lookups", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    glDisable(GL_TEXTURE_2D);
    drawTextInput(boxX, boxY, boxW, boxH, s_typingSeraphKey, hBox, alpha);
    glEnable(GL_TEXTURE_2D);

    if (!s_typingSeraphKey)
      s_seraphKeyInput = Config::getSeraphApiKey();

    std::string dispSeraph;
    DWORD textCol = 0xFFFFFFFF;
    if (s_typingSeraphKey) {
      dispSeraph = s_seraphKeyInput;
      if ((GetTickCount64() / 500) % 2 == 0)
        dispSeraph += "|";
    } else {
      if (s_seraphKeyInput.empty()) {
        dispSeraph = "Click to enter Seraph API Key...";
        textCol = 0xFF6C6C78;
      } else {
        dispSeraph = std::string(s_seraphKeyInput.length(), '*');
      }
    }
    drawTextV(boxX + 12.0f, boxY, boxH, dispSeraph, applyAlpha(textCol, alpha), 0.42f);

    if (clickEvent && hBox) {
      s_typingSeraphKey = true;
      s_typingApiKey = s_typingSearch = s_typingModuleSearch = s_typingAutoGG =
          s_typingUrchinKey = s_typingAuroraApiKey = s_typingPrefix = false;
      NotificationManager::getInstance()->add("Input", "Seraph Key focused",
                                              NotificationType::Info);
    } else if (clickEvent && s_typingSeraphKey) {
      Config::setSeraphApiKey(s_seraphKeyInput);
      Config::save();
      NotificationManager::getInstance()->add("Settings", "Seraph API Key Saved",
                                              NotificationType::Success);
      s_typingSeraphKey = false;
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardAPIKeylessMode(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("API Keyless Mode", "Fetch stats without an API key")) {
    float cardH = kCardTopH;
    bool keylessEnabled = Config::isKeylessModeEnabled();
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    drawSwitch(11, swX, cardSwitchY(cy), keylessEnabled, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "API Keyless Mode", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Fetch stats without an API key", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    if (clickEvent && hCard) {
      Config::setKeylessModeEnabled(!keylessEnabled);
      NotificationManager::getInstance()->add(
          "Settings",
          keylessEnabled ? "Keyless Mode Disabled" : "Keyless Mode Enabled",
          !keylessEnabled ? NotificationType::Success : NotificationType::Warning);
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardPingHistoryMode(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Ping History Mode", "Current Live Aurora Latest Average ping latency")) {
    const char *pingModes[] = {"Current (Live)", "Aurora Latest", "Aurora Average"};
    int currentPingMode = Config::getPingDisplayMode();

    float pDropW = 180.0f;
    float pDropH = 32.0f;
    float pDropX = cardX + cardW - pDropW - 16.0f;

    float dropdownContentH = 0.0f;
    animTo(s_pingModeDropdownAnim, s_isPingModeDropdownOpen ? 1.0f : 0.0f, 18.0f);
    if (s_pingModeDropdownAnim > 0.01f)
      dropdownContentH = (8.0f + 26.0f * 3 + 12.0f) * s_pingModeDropdownAnim;

    float cardH = kCardTopH + dropdownContentH;
    float pDropY = cy + 16.0f;
    bool hovPDrop = isHovered(mx, my, pDropX, pDropY, pDropW, pDropH);
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Ping History Mode (Aurora)", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Source used for calculating player ping in tab list & tags", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    drawDropdownButton(pDropX, pDropY, pDropW, pDropH,
                       pingModes[currentPingMode % 3], hovPDrop,
                       s_isPingModeDropdownOpen, alpha);

    if (clickEvent && hovPDrop)
      s_isPingModeDropdownOpen = !s_isPingModeDropdownOpen;

    int hit = drawDropdownMenu(pDropX, pDropY + pDropH, pDropW, pingModes, 3,
                               currentPingMode % 3, mx, my, clickEvent,
                               s_pingModeDropdownAnim, alpha);
    if (hit >= 0) {
      Config::setPingDisplayMode(hit);
      s_isPingModeDropdownOpen = false;
      NotificationManager::getInstance()->add(
          "Settings", "Ping Mode: " + std::string(pingModes[hit]),
          NotificationType::Info);
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardAutoGG(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("AutoGG", "Automatically send a message when game ends custom message gg")) {
    bool aggEnabled = Config::isAutoGGEnabled();
    const float cardTarget = aggEnabled ? 116.0f : kCardTopH;
    const float cardH = cardExpandHeight("set.autogg", cardTarget);
    const bool cardBody = cardH > kCardTopH + 0.5f;  // drawn while collapsing too
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);
    bool hTopRow = isHovered(mx, my, cardX, cy, cardW, 50.0f);

    float boxX = cardX + 16.0f;
    float boxY = cy + 68.0f;
    float boxW = cardW - 32.0f;
    float boxH = 32.0f;
    bool hGG = isHovered(mx, my, boxX, boxY, boxW, boxH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    drawSwitch(3, swX, cardSwitchY(cy), aggEnabled, hTopRow, alpha);
    CardClip _clip(cardX, cy, cardW, cardH, cardH != cardTarget);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "AutoGG Module", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Automatically send a custom victory message when a game finishes", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    if (cardBody) {
      drawSearchText(cx, cy + 50.0f, "Custom GG Message", applyAlpha(0xFFA0A0A5, alpha), 0.36f);

      glDisable(GL_TEXTURE_2D);
      drawTextInput(boxX, boxY, boxW, boxH, s_typingAutoGG, hGG, alpha);
      glEnable(GL_TEXTURE_2D);

      if (s_autoGGInput.empty() && !s_typingAutoGG)
        s_autoGGInput = Config::getAutoGGMessage();

      std::string dispGG = s_autoGGInput;
      DWORD textCol = 0xFFFFFFFF;
      if (s_typingAutoGG) {
        if ((GetTickCount64() / 500) % 2 == 0)
          dispGG += "|";
      } else if (dispGG.empty()) {
        dispGG = "Enter victory message (e.g. 'gg', 'good game')...";
        textCol = 0xFF6C6C78;
      }

      drawTextV(boxX + 12.0f, boxY, boxH, dispGG, applyAlpha(textCol, alpha), 0.42f);
    }

    if (clickEvent) {
      if (aggEnabled && hGG) {
        s_typingAutoGG = true;
        s_typingApiKey = s_typingSearch = s_typingModuleSearch = s_typingUrchinKey =
            s_typingSeraphKey = s_typingAuroraApiKey = s_typingPrefix = false;
        NotificationManager::getInstance()->add("Input", "AutoGG message focused",
                                                NotificationType::Info);
      } else {
        if (s_typingAutoGG) {
          Config::setAutoGGMessage(s_autoGGInput);
          Config::save();
          NotificationManager::getInstance()->add("AutoGG", "Custom message saved",
                                                  NotificationType::Success);
          s_typingAutoGG = false;
        }
        if (hTopRow) {
          Config::setAutoGGEnabled(!aggEnabled);
          NotificationManager::getInstance()->add(
              "AutoGG", !aggEnabled ? "AutoGG Enabled" : "AutoGG Disabled",
              !aggEnabled ? NotificationType::Success : NotificationType::Warning);
        }
      }
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardCommands(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Commands", "Command Interception prefix client commands chat")) {
    bool cmdEnabled = Config::isCommandsEnabled();
    const float cardTarget = cmdEnabled ? 116.0f : kCardTopH;
    const float cardH = cardExpandHeight("set.commands", cardTarget);
    const bool cardBody = cardH > kCardTopH + 0.5f;  // drawn while collapsing too
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);
    bool hTopRow = isHovered(mx, my, cardX, cy, cardW, 50.0f);

    float boxX = cardX + 16.0f;
    float boxY = cy + 68.0f;
    float boxW = 75.0f;
    float boxH = 32.0f;
    bool hPrefix = isHovered(mx, my, boxX, boxY, boxW, boxH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    drawSwitch(4, swX, cardSwitchY(cy), cmdEnabled, hTopRow, alpha);
    CardClip _clip(cardX, cy, cardW, cardH, cardH != cardTarget);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Command Interception", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Execute client commands directly from in-game chat (.help, .stats, etc.)", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    if (cardBody) {
      drawSearchText(cx, cy + 50.0f, "Command Prefix", applyAlpha(0xFFA0A0A5, alpha), 0.36f);

      glDisable(GL_TEXTURE_2D);
      drawTextInput(boxX, boxY, boxW, boxH, s_typingPrefix, hPrefix, alpha);
      glEnable(GL_TEXTURE_2D);

      std::string dispPrefix = s_typingPrefix ? s_prefixInput : Config::getCommandPrefix();
      if (s_typingPrefix && (GetTickCount64() / 500) % 2 == 0)
        dispPrefix += "|";

      float pfxW = g_guiFont.getStringWidth(dispPrefix) * 0.44f;
      drawSearchText(boxX + (boxW - pfxW) * 0.5f, textY(boxY, boxH, 0.44f), dispPrefix,
                           applyAlpha(0xFFFFFFFF, alpha), 0.44f);

      drawSearchText(boxX + boxW + 16.0f, textY(boxY, boxH, 0.38f),
                           "Trigger character for chat commands (default: '.')",
                           applyAlpha(0xFFA0A0A5, alpha), 0.38f);
    }

    if (clickEvent) {
      if (cmdEnabled && hPrefix) {
        s_typingPrefix = true;
        s_typingSeraphKey = s_typingUrchinKey = s_typingSearch = s_typingModuleSearch =
            s_typingApiKey = s_typingAutoGG = s_typingAuroraApiKey =
            s_waitingForKey = s_waitingForUninjectKey = false;
        s_prefixInput = Config::getCommandPrefix();
      } else {
        if (s_typingPrefix) {
          Config::setCommandPrefix(s_prefixInput);
          Config::save();
          NotificationManager::getInstance()->add("Commands", "Command prefix saved",
                                                  NotificationType::Success);
          s_typingPrefix = false;
        }
        if (hTopRow) {
          Config::setCommandsEnabled(!cmdEnabled);
          NotificationManager::getInstance()->add(
              "Settings", !cmdEnabled ? "Commands Enabled" : "Commands Disabled",
              !cmdEnabled ? NotificationType::Success : NotificationType::Warning);
        }
      }
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardMenuToggleKey(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Menu Toggle Key", "Keybind to open close GUI menu keyboard key")) {
    float cardH = kCardTopH;
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);

    float btnW = 160.0f;
    float btnH = 32.0f;
    float btnX = cardX + cardW - btnW - 16.0f;
    float btnY = cy + 16.0f;
    bool hBind = isHovered(mx, my, btnX, btnY, btnW, btnH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    drawThemeButton(btnX, btnY, btnW, btnH, hBind, s_waitingForKey, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Menu Toggle Key", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Keyboard key to toggle ClickGUI interface open/close", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    std::string keyText = s_waitingForKey
        ? "> Press Key <"
        : ("[ " + ClickGUI::getKeyName(Config::getClickGuiKey()) + " ]");
    float kw = g_guiFont.getStringWidth(keyText) * (0.40f / 0.5f);
    drawSearchText(btnX + (btnW - kw) * 0.5f, textY(btnY, btnH, 0.40f), keyText,
                         applyAlpha(s_waitingForKey ? 0xFFFFFFFF : 0xFFA0A0A5, alpha), 0.40f);

    if (clickEvent && hBind && !s_waitingForKey) {
      s_waitingForKey = true;
      s_waitingForUninjectKey = false;
      s_typingApiKey = s_typingSearch = s_typingModuleSearch = false;
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardUninjectKey(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Uninject Key", "Uninject overlay keyboard key unload eject")) {
    bool uninjectEnabled = Config::isUninjectKeyEnabled();
    const float cardTarget = uninjectEnabled ? 116.0f : kCardTopH;
    const float cardH = cardExpandHeight("set.uninject", cardTarget);
    const bool cardBody = cardH > kCardTopH + 0.5f;  // drawn while collapsing too
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);
    bool hTopRow = isHovered(mx, my, cardX, cy, cardW, 50.0f);

    float btnW = 160.0f;
    float btnH = 32.0f;
    float btnX = cardX + 16.0f;
    float btnY = cy + 68.0f;
    bool hUninjectBind = uninjectEnabled && isHovered(mx, my, btnX, btnY, btnW, btnH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    drawSwitch(12, swX, cardSwitchY(cy), uninjectEnabled, hTopRow, alpha);
    CardClip _clip(cardX, cy, cardW, cardH, cardH != cardTarget);
    if (cardBody) {
      drawThemeButton(btnX, btnY, btnW, btnH, hUninjectBind, s_waitingForUninjectKey, alpha);
    }
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Uninject Key", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Unhook and unload the overlay from memory", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    if (cardBody) {
      drawSearchText(cx, cy + 50.0f, "Assigned Hotkey", applyAlpha(0xFFA0A0A5, alpha), 0.36f);

      std::string uninjectKeyText = s_waitingForUninjectKey
          ? "> Press Key <"
          : ("[ " + ClickGUI::getKeyName(Config::getUninjectKey()) + " ]");
      float ukw = g_guiFont.getStringWidth(uninjectKeyText) * (0.40f / 0.5f);
      drawSearchText(btnX + (btnW - ukw) * 0.5f, textY(btnY, btnH, 0.40f), uninjectKeyText,
                           applyAlpha(s_waitingForUninjectKey ? 0xFFFFFFFF : 0xFFA0A0A5, alpha), 0.40f);
    }

    if (clickEvent) {
      if (uninjectEnabled && hUninjectBind && !s_waitingForUninjectKey) {
        s_waitingForUninjectKey = true;
        s_waitingForKey = false;
        s_typingApiKey = s_typingSearch = s_typingModuleSearch = false;
      } else if (hTopRow && !hUninjectBind) {
        Config::setUninjectKeyEnabled(!uninjectEnabled);
        NotificationManager::getInstance()->add(
            "Settings", !uninjectEnabled ? "Uninject Key Enabled" : "Uninject Key Disabled",
            !uninjectEnabled ? NotificationType::Success : NotificationType::Warning);
      }
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardAccentColor(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Accent Color", "Theme color preset Navy Ruby Emerald Gold Iris Cyan Flame")) {
    float cardH = 98.0f;
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);

    const DWORD presets[] = {0xFF0055A4, 0xFFD32F2F, 0xFF388E3C, 0xFFFFC107,
                             0xFF8E24AA, 0xFF00ACC1, 0xFFFF5722};
    const char *presetNames[] = {"Navy", "Ruby", "Emerald", "Gold",
                                 "Iris", "Cyan", "Flame"};
    int presetCount = sizeof(presets) / sizeof(presets[0]);
    DWORD currentTheme = Config::getThemeColor();

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Accent Color Theme", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Primary highlight tint for switches, sliders, and active tabs", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    const char *activeThemeName = "Custom";
    for (int i = 0; i < presetCount; ++i) {
      if (currentTheme == presets[i]) {
        activeThemeName = presetNames[i];
        break;
      }
    }
    std::string themeTag = std::string("[ ") + activeThemeName + " ]";
    float tw = g_guiFont.getStringWidth(themeTag) * 0.38f;
    drawSearchText(cardX + cardW - 16.0f - tw, cy + 12.0f, themeTag,
                         applyAlpha(ClickGUITheme::accent(), alpha), 0.38f);

    float presetBoxSize = 34.0f;
    float presetGap = 12.0f;
    float rowY = cy + 50.0f;
    float startX = cardX + 16.0f;

    for (int i = 0; i < presetCount; ++i) {
      float px = startX + i * (presetBoxSize + presetGap);
      bool selected = (currentTheme == presets[i]);
      bool hPre = isHovered(mx, my, px, rowY, presetBoxSize, presetBoxSize);

      glDisable(GL_TEXTURE_2D);
      RenderUtils::drawRoundedRect(px, rowY, presetBoxSize, presetBoxSize, 6.0f, presets[i], alpha);
      if (selected) {
        RenderUtils::drawRoundedOutline(px - 3.0f, rowY - 3.0f, presetBoxSize + 6.0f,
                                        presetBoxSize + 6.0f, 8.0f, 2.0f, 0xFFFFFFFF, alpha);
        RenderUtils::drawCircle(px + presetBoxSize * 0.5f, rowY + presetBoxSize * 0.5f,
                                3.5f, 0xFFFFFFFF, alpha);
      } else if (hPre) {
        RenderUtils::drawRoundedOutline(px - 2.0f, rowY - 2.0f, presetBoxSize + 4.0f,
                                        presetBoxSize + 4.0f, 7.0f, 1.5f, 0x88FFFFFF, alpha);
      }
      glEnable(GL_TEXTURE_2D);

      if (clickEvent && hPre) {
        Config::setThemeColor(presets[i]);
        Config::save();
        NotificationManager::getInstance()->add(
            "Theme", "Accent set to " + std::string(presetNames[i]),
            NotificationType::Info);
      }
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardInterfaceScale(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Interface Scale", "ClickGUI size scale zoom bigger smaller ui")) {
    static const char *kScaleLabels[] = {"80%", "90%", "100%", "110%", "125%", "150%"};
    static const float kScaleValues[] = {0.8f, 0.9f, 1.0f, 1.1f, 1.25f, 1.5f};
    const int kCount = 6;
    float cardH = kCardTopH;
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Interface Scale", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Size of the ClickGUI; useful on 1440p / 4K screens",
                   applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    const float cur = Config::getClickGuiScale();
    int sel = 2;
    float best = 10.0f;
    for (int i = 0; i < kCount; ++i) {
      float d = std::fabs(kScaleValues[i] - cur);
      if (d < best) { best = d; sel = i; }
    }
    const float segW = 300.0f, segH = 28.0f;
    const float segX = cardX + cardW - 16.0f - segW;
    const float segY = cy + (cardH - segH) * 0.5f;
    int hit = drawSegmented(segX, segY, segW, segH, kScaleLabels, kCount, sel,
                            mx, my, clickEvent, alpha);
    if (hit >= 0)
      Config::setClickGuiScale(kScaleValues[hit]);

    cy += cardH + kCardGap;
  }
}

static void settingsCardInterfaceFont(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Interface Font", "font typeface text Outfit Inter Geist Manrope Jakarta Segoe")) {
    static const char *kFonts[] = {"Outfit", "Inter", "Geist", "Manrope",
                                   "Plus Jakarta Sans", "Segoe UI"};
    const int kFontCount = 6;
    static bool s_fontOpen = false;
    static float s_fontAnim = 0.0f;
    animTo(s_fontAnim, s_fontOpen ? 1.0f : 0.0f, 18.0f);

    const std::string &cur = Config::getUiFont();
    int sel = 0;
    for (int i = 0; i < kFontCount; ++i)
      if (cur == kFonts[i]) sel = i;

    const float ddW = 200.0f, ddH = 32.0f;
    const float menuH = 8.0f + 26.0f * kFontCount + 12.0f;
    const float cardH = kCardTopH + menuH * s_fontAnim;
    const float ddX = cardX + cardW - ddW - 16.0f;
    const float ddY = cy + (kCardTopH - ddH) * 0.5f;
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);
    bool hDd = isHovered(mx, my, ddX, ddY, ddW, ddH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cardTitleY(cy), "Interface Font", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Typeface used across the GUI, overlays and notifications",
                   applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    drawDropdownButton(ddX, ddY, ddW, ddH, kFonts[sel], hDd, s_fontOpen, alpha);
    if (clickEvent && hDd) s_fontOpen = !s_fontOpen;
    int hit = drawDropdownMenu(ddX, ddY + ddH, ddW, kFonts, kFontCount, sel, mx, my,
                               clickEvent, s_fontAnim, alpha);
    if (hit >= 0) {
      Config::setUiFont(kFonts[hit]);
      s_fontOpen = false;
      NotificationManager::getInstance()->add(
          "Interface", std::string("Font: ") + kFonts[hit], NotificationType::Info);
    } else if (clickEvent && s_fontOpen && !hDd &&
               !isHovered(mx, my, ddX, ddY, ddW, ddH + menuH)) {
      s_fontOpen = false;
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardBackgroundGlow(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Background Glow", "purple backdrop behind the ClickGUI panel")) {
    float cardH = kCardTopH;
    bool bgGlow = Config::isClickGuiBgGlow();
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    drawSwitch(146, swX, cardSwitchY(cy), bgGlow, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Background Glow", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Purple backdrop behind the ClickGUI panel", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    if (clickEvent && hCard)
      Config::setClickGuiBgGlow(!bgGlow);

    cy += cardH + kCardGap;
  }
}

static void settingsCardDiscordRichPresence(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Discord Rich Presence", "Show your activity on Discord rpc broadcasting status")) {
    float cardH = kCardTopH;
    bool discordEnabled = Config::isDiscordRpcEnabled();
    bool hDiscordCard = isHovered(mx, my, cardX, cy, cardW, cardH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hDiscordCard, alpha);
    drawSwitch(15, swX, cardSwitchY(cy), discordEnabled, hDiscordCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Discord Rich Presence", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy), "Broadcast live gameplay status and statistics to your Discord profile", applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    if (clickEvent && hDiscordCard) {
      Config::setDiscordRpcEnabled(!discordEnabled);
      NotificationManager::getInstance()->add(
          "Discord",
          discordEnabled ? "Rich Presence Disabled" : "Rich Presence Enabled",
          !discordEnabled ? NotificationType::Success : NotificationType::Warning);
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardConfigProfiles(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Config Profiles", "profile preset save load delete config")) {
    if (s_moduleSearch.empty()) {
      cy += 6.0f;
      drawSectionLabel(cx, cy, "Config", alpha);
      cy += 30.0f;
    }

    static std::vector<std::string> s_profiles;
    static ULONGLONG s_profilesRead = 0;
    static std::string s_deleteArmed;
    static ULONGLONG s_deleteArmedAt = 0;
    const ULONGLONG now = GetTickCount64();
    if (s_profilesRead == 0 || now - s_profilesRead > 2000) {
      s_profiles = Config::listProfiles();
      s_profilesRead = now;
    }
    if (!s_deleteArmed.empty() && now - s_deleteArmedAt > 3000)
      s_deleteArmed.clear();

    const float rowH = 34.0f;
    const float listH = s_profiles.empty() ? 30.0f : (float)s_profiles.size() * rowH + 6.0f;
    const float cardH = 104.0f + listH;
    bool hCard = isHovered(mx, my, cardX, cy, cardW, cardH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(cardX, cy, cardW, cardH, hCard, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy), "Config Profiles", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy),
                   "Save the current settings as a preset and switch between them (API keys stay as they are)",
                   applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    // name input + save button
    const float inX = cardX + 16.0f, inY = cy + 54.0f, inH = 32.0f;
    const float saveW = 130.0f;
    const float inW = cardW - 32.0f - saveW - 10.0f;
    bool hIn = isHovered(mx, my, inX, inY, inW, inH);
    glDisable(GL_TEXTURE_2D);
    drawTextInput(inX, inY, inW, inH, s_typingProfileName, hIn, alpha);
    glEnable(GL_TEXTURE_2D);
    std::string disp = s_profileNameInput;
    if (s_typingProfileName && (GetTickCount64() / 500) % 2 == 0) disp += "|";
    const bool placeholder = disp.empty() && !s_typingProfileName;
    if (placeholder) disp = "Profile name...";
    drawTextV(inX + 12.0f, inY, inH, disp,
              applyAlpha(placeholder ? 0xFF6C6C78 : 0xFFFFFFFF, alpha), 0.42f);

    const float sbX = inX + inW + 10.0f;
    bool hSave = isHovered(mx, my, sbX, inY, saveW, inH);
    glDisable(GL_TEXTURE_2D);
    drawThemeButton(sbX, inY, saveW, inH, hSave, false, alpha);
    glEnable(GL_TEXTURE_2D);
    drawTextC(sbX, inY, saveW, inH, "Save as profile",
              applyAlpha(hSave ? 0xFFFFFFFF : 0xFFC8CBD2, alpha), 0.40f);

    auto doSaveProfile = [&]() {
      if (Config::saveProfile(s_profileNameInput)) {
        NotificationManager::getInstance()->add(
            "Profiles", "Saved profile: " + s_profileNameInput, NotificationType::Success);
        s_profileNameInput.clear();
        s_profilesRead = 0;
      } else {
        NotificationManager::getInstance()->add(
            "Profiles", "Enter a valid name (letters, numbers, - _)", NotificationType::Warning);
      }
      s_typingProfileName = false;
    };

    if (clickEvent) {
      if (hIn) {
        s_typingProfileName = true;
        s_typingApiKey = s_typingSearch = s_typingModuleSearch = s_typingAutoGG =
            s_typingUrchinKey = s_typingSeraphKey = s_typingAuroraApiKey =
                s_typingPrefix = false;
      } else if (hSave) {
        doSaveProfile();
      } else {
        s_typingProfileName = false;
      }
    }

    // profile list
    float ry = cy + 98.0f;
    if (s_profiles.empty()) {
      drawTextV(cx, ry, 24.0f, "No profiles yet.", applyAlpha(0xFF707078, alpha), 0.38f);
    }
    for (const std::string &name : s_profiles) {
      const float rx = cardX + 16.0f, rw = cardW - 32.0f;
      bool hRow = isHovered(mx, my, rx, ry, rw, rowH - 4.0f);
      if (hRow) {
        glDisable(GL_TEXTURE_2D);
        RenderUtils::drawRoundedRect(rx, ry, rw, rowH - 4.0f, 6.0f, 0xFFFFFFFF, 0.04f * alpha);
        glEnable(GL_TEXTURE_2D);
      }
      drawTextV(rx + 10.0f, ry, rowH - 4.0f, name, applyAlpha(0xFFE6E8EC, alpha), 0.42f);

      const float bw = 70.0f, bh = 24.0f, by = ry + (rowH - 4.0f - bh) * 0.5f;
      const float delX = rx + rw - bw - 6.0f;
      const float loadX = delX - bw - 6.0f;
      const bool armed = (s_deleteArmed == name);
      bool hLoad = isHovered(mx, my, loadX, by, bw, bh);
      bool hDel = isHovered(mx, my, delX, by, bw, bh);
      glDisable(GL_TEXTURE_2D);
      drawThemeButton(loadX, by, bw, bh, hLoad, false, alpha);
      drawThemeButton(delX, by, bw, bh, hDel, armed, alpha);
      glEnable(GL_TEXTURE_2D);
      drawTextC(loadX, by, bw, bh, "Load", applyAlpha(hLoad ? 0xFFFFFFFF : 0xFFC8CBD2, alpha), 0.38f);
      drawTextC(delX, by, bw, bh, armed ? "Confirm" : "Delete",
                applyAlpha(armed ? 0xFFF87171 : (hDel ? 0xFFFFFFFF : 0xFFC8CBD2), alpha), 0.38f);

      if (clickEvent && hLoad) {
        std::string err;
        if (Config::loadProfile(name, &err))
          NotificationManager::getInstance()->add("Profiles", "Loaded profile: " + name,
                                                  NotificationType::Success);
        else
          NotificationManager::getInstance()->add("Profiles", "Load failed: " + err,
                                                  NotificationType::Error);
      } else if (clickEvent && hDel) {
        if (armed) {
          Config::deleteProfile(name);
          NotificationManager::getInstance()->add("Profiles", "Deleted profile: " + name,
                                                  NotificationType::Warning);
          s_deleteArmed.clear();
          s_profilesRead = 0;
        } else {
          s_deleteArmed = name;
          s_deleteArmedAt = now;
        }
      }
      ry += rowH;
    }

    cy += cardH + kCardGap;
  }
}

static void settingsCardSaveConfig(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;
  if (shouldShowInSearch("Save Config", "Write settings configuration profile to disk export import file")) {
    if (s_moduleSearch.empty()) {
      cy += 6.0f;
    }

    static std::atomic<int> s_importState{0};  // 0 idle, 1 picker open, 2 path ready
    static std::mutex s_importMutex;
    static std::string s_importPath;
    if (s_importState.load() == 2) {
      std::string path;
      {
        std::lock_guard<std::mutex> lock(s_importMutex);
        path = s_importPath;
      }
      s_importState.store(0);
      std::string err;
      if (Config::importConfigFromFile(path, &err))
        NotificationManager::getInstance()->add("Config", "Config imported (API keys kept)",
                                                NotificationType::Success);
      else
        NotificationManager::getInstance()->add("Config", "Import failed: " + err,
                                                NotificationType::Error);
    }

    const float btnW = 170.0f, btnH = 38.0f, gapB = 12.0f;
    const float rowW = btnW * 3.0f + gapB * 2.0f;
    const float bx0 = cardX + (cardW - rowW) * 0.5f;
    const char *labels[3] = {"SAVE CONFIG", "EXPORT", "IMPORT"};
    for (int i = 0; i < 3; ++i) {
      const float bx = bx0 + i * (btnW + gapB);
      bool hover = isHovered(mx, my, bx, cy, btnW, btnH);
      const bool busy = (i == 2 && s_importState.load() != 0);
      glDisable(GL_TEXTURE_2D);
      drawThemeButton(bx, cy, btnW, btnH, hover, busy, alpha);
      glEnable(GL_TEXTURE_2D);
      drawTextC(bx, cy, btnW, btnH, busy ? "CHOOSING..." : labels[i],
                applyAlpha(hover ? 0xFFFFFFFF : 0xFFD8DAE0, alpha), 0.42f);
      if (!(clickEvent && hover)) continue;

      if (i == 0) {
        const bool ok = Config::saveNow();
        NotificationManager::getInstance()->add(
            "Config", ok ? "Settings saved" : "Could not write the config file",
            ok ? NotificationType::Success : NotificationType::Error);
      } else if (i == 1) {
        const std::string path = Config::exportConfigToFile();
        if (path.empty()) {
          NotificationManager::getInstance()->add("Config", "Export failed",
                                                  NotificationType::Error);
        } else {
          NotificationManager::getInstance()->add(
              "Config", "Exported (without API keys)", NotificationType::Success);
          const std::string args = "/select,\"" + path + "\"";
          ShellExecuteA(nullptr, "open", "explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
        }
      } else if (s_importState.load() == 0) {
        s_importState.store(1);
        HWND owner = ctx.hwnd;
        std::string startDir = Config::getDataDirectory() + "\\exports";
        ThreadTracker::spawn("Settings.cpp:1206", [owner, startDir]() {
          char file[MAX_PATH] = {0};
          OPENFILENAMEA ofn{};
          ofn.lStructSize = sizeof(ofn);
          ofn.hwndOwner = owner;
          ofn.lpstrFilter = "OVson config (*.json)\0*.json\0All files\0*.*\0";
          ofn.lpstrFile = file;
          ofn.nMaxFile = MAX_PATH;
          ofn.lpstrInitialDir = startDir.c_str();
          ofn.lpstrTitle = "Import OVson config";
          ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
          if (GetOpenFileNameA(&ofn)) {
            std::lock_guard<std::mutex> lock(s_importMutex);
            s_importPath = file;
            s_importState.store(2);
          } else {
            s_importState.store(0);
          }
        });
      }
    }

    cy += btnH + 20.0f;
  }
}

void renderSettings(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float cardX = mainX + 190.0f;
  const float cardW = g_w - 210.0f;
  const float swX   = mainX + g_w - 65.0f;

  if (s_moduleSearch.empty()) {
    drawSectionLabel(cx, cy, "API Credentials & Network", alpha);
    cy += 30.0f;
  }

  settingsCardHypixelAPIKey(ctx);

  settingsCardAuroraAPIKey(ctx);

  settingsCardUrchinAPIKey(ctx);

  settingsCardSeraphAPIKey(ctx);

  settingsCardAPIKeylessMode(ctx);

  settingsCardPingHistoryMode(ctx);

  if (s_moduleSearch.empty()) {
    cy += 6.0f;
    drawSectionLabel(cx, cy, "Automation & Commands", alpha);
    cy += 30.0f;
  }

  settingsCardAutoGG(ctx);

  settingsCardCommands(ctx);

  if (s_moduleSearch.empty()) {
    cy += 6.0f;
    drawSectionLabel(cx, cy, "Keybinds & Controls", alpha);
    cy += 30.0f;
  }

  settingsCardMenuToggleKey(ctx);

  settingsCardUninjectKey(ctx);

  if (s_moduleSearch.empty()) {
    cy += 6.0f;
    drawSectionLabel(cx, cy, "Theme & Appearance", alpha);
    cy += 30.0f;
  }

  /*
  settingsCardAccentColor(ctx);
  */

  settingsCardInterfaceScale(ctx);

  settingsCardInterfaceFont(ctx);

  settingsCardBackgroundGlow(ctx);

  if (Config::getClickGuiTheme() == "LiquidGlass") {
    if (s_moduleSearch.empty()) {
      cy += 6.0f;
      drawSectionLabel(cx, cy, "LiquidGlass Shader Settings", alpha);
      cy += 30.0f;
    }

    if (shouldShowInSearch("LiquidGlass: Underwater Wiggle", "Underwater Wiggle Edge Reflections Refraction")) {
      float cardH = kCardTopH;
      bool wiggleEnabled = Config::isLiquidGlassWiggleEnabled();
      bool hWiggleCard = isHovered(mx, my, cardX, cy, cardW, cardH);
      glDisable(GL_TEXTURE_2D);
      drawThemeCard(cardX, cy, cardW, cardH, hWiggleCard, alpha);
      drawSwitch(1234, swX, cardSwitchY(cy), wiggleEnabled, hWiggleCard, alpha);
      glEnable(GL_TEXTURE_2D);
      drawSearchText(cx, cardTitleY(cy), "LiquidGlass: Underwater Wiggle",
                           applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
      drawSearchText(cx, cardDescY(cy), "Enable animated wave distortion on glass surfaces",
                           applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);
      if (clickEvent && hWiggleCard) {
        Config::setLiquidGlassWiggleEnabled(!wiggleEnabled);
        NotificationManager::getInstance()->add(
            "Settings",
            wiggleEnabled ? "Wiggle Disabled" : "Wiggle Enabled",
            !wiggleEnabled ? NotificationType::Success : NotificationType::Warning);
      }
      cy += cardH + kCardGap;
    }

    if (shouldShowInSearch("LiquidGlass: Edge Reflections", "Edge Reflections glass rim lighting")) {
      float cardH = kCardTopH;
      bool glowEnabled = Config::isLiquidGlassGlowEnabled();
      bool hGlowCard = isHovered(mx, my, cardX, cy, cardW, cardH);
      glDisable(GL_TEXTURE_2D);
      drawThemeCard(cardX, cy, cardW, cardH, hGlowCard, alpha);
      drawSwitch(1235, swX, cardSwitchY(cy), glowEnabled, hGlowCard, alpha);
      glEnable(GL_TEXTURE_2D);
      drawSearchText(cx, cardTitleY(cy), "LiquidGlass: Edge Reflections",
                           applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
      drawSearchText(cx, cardDescY(cy), "Enable glass edge lighting rim and reflection accents",
                           applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);
      if (clickEvent && hGlowCard) {
        Config::setLiquidGlassGlowEnabled(!glowEnabled);
        NotificationManager::getInstance()->add(
            "Settings",
            glowEnabled ? "Glow Disabled" : "Glow Enabled",
            !glowEnabled ? NotificationType::Success : NotificationType::Warning);
      }
      cy += cardH + kCardGap;
    }

    if (shouldShowInSearch("LiquidGlass: Refraction Strength", "Refraction Strength bend background")) {
      float cardH = kCardTopH;
      float refStr = Config::getLiquidGlassRefractStrength();
      bool hRefStr = isHovered(mx, my, cardX, cy, cardW, cardH);
      glDisable(GL_TEXTURE_2D);
      drawThemeCard(cardX, cy, cardW, cardH, hRefStr, alpha);
      bool refChanged = drawSlider(1236, mainX + g_w - 220, cy + 27.0f, 90, 10,
                                   refStr, 0.0f, 1.0f, mx, my, lClick, alpha);
      glEnable(GL_TEXTURE_2D);
      drawSearchText(cx, cardTitleY(cy), "LiquidGlass: Refraction Strength",
                           applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
      drawSearchText(cx, cardDescY(cy), "How intensely the glass distortion bends the background",
                           applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);
      refChanged = drawNumericInput(1236, mainX + g_w - 120, cy + 18.0f, 90, 27,
                                    refStr, 0.0f, 1.0f, 2, "", mx, my,
                                    clickEvent, alpha) || refChanged;
      if (refChanged) Config::setLiquidGlassRefractStrength(refStr);
      cy += cardH + kCardGap;
    }

    if (shouldShowInSearch("LiquidGlass: Main Edge Width", "Edge bending for main panel")) {
      float cardH = kCardTopH;
      float edgeWidth = Config::getLiquidGlassEdgeWidth();
      bool hEdgeWidth = isHovered(mx, my, cardX, cy, cardW, cardH);
      glDisable(GL_TEXTURE_2D);
      drawThemeCard(cardX, cy, cardW, cardH, hEdgeWidth, alpha);
      bool edgeChanged = drawSlider(1237, mainX + g_w - 220, cy + 27.0f, 90, 10,
                                    edgeWidth, 0.0f, 1.0f, mx, my, lClick, alpha);
      glEnable(GL_TEXTURE_2D);
      drawSearchText(cx, cardTitleY(cy), "LiquidGlass: Main Edge Width",
                           applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
      drawSearchText(cx, cardDescY(cy), "Edge refraction curvature width for the main panel",
                           applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);
      edgeChanged = drawNumericInput(1237, mainX + g_w - 120, cy + 18.0f, 90, 27,
                                     edgeWidth, 0.0f, 1.0f, 2, "", mx, my,
                                     clickEvent, alpha) || edgeChanged;
      if (edgeChanged) Config::setLiquidGlassEdgeWidth(edgeWidth);
      cy += cardH + kCardGap;
    }

    if (shouldShowInSearch("LiquidGlass: Card Edge Width", "Edge bending for inner cards and buttons")) {
      float cardH = kCardTopH;
      float cardEdgeWidth = Config::getLiquidGlassCardEdgeWidth();
      bool hCardEdgeWidth = isHovered(mx, my, cardX, cy, cardW, cardH);
      glDisable(GL_TEXTURE_2D);
      drawThemeCard(cardX, cy, cardW, cardH, hCardEdgeWidth, alpha);
      bool cardEdgeChanged =
          drawSlider(1238, mainX + g_w - 220, cy + 27.0f, 90, 10, cardEdgeWidth,
                     0.0f, 1.0f, mx, my, lClick, alpha);
      glEnable(GL_TEXTURE_2D);
      drawSearchText(cx, cardTitleY(cy), "LiquidGlass: Card Edge Width",
                           applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
      drawSearchText(cx, cardDescY(cy), "Edge curvature width for inner cards and interactive controls",
                           applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);
      cardEdgeChanged =
          drawNumericInput(1238, mainX + g_w - 120, cy + 18.0f, 90, 27,
                           cardEdgeWidth, 0.0f, 1.0f, 2, "", mx, my,
                           clickEvent, alpha) || cardEdgeChanged;
      if (cardEdgeChanged) Config::setLiquidGlassCardEdgeWidth(cardEdgeWidth);
      cy += cardH + kCardGap;
    }

    if (shouldShowInSearch("LiquidGlass: Background Opacity", "Darkness tint of glass background")) {
      float cardH = kCardTopH;
      float darkness = Config::getLiquidGlassDarkness();
      bool hDarkness = isHovered(mx, my, cardX, cy, cardW, cardH);
      glDisable(GL_TEXTURE_2D);
      drawThemeCard(cardX, cy, cardW, cardH, hDarkness, alpha);
      bool darknessChanged =
          drawSlider(1239, mainX + g_w - 220, cy + 27.0f, 90, 10, darkness, 0.0f,
                     1.0f, mx, my, lClick, alpha);
      glEnable(GL_TEXTURE_2D);
      drawSearchText(cx, cardTitleY(cy), "LiquidGlass: Background Opacity",
                           applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
      drawSearchText(cx, cardDescY(cy), "Darkness tint intensity of the liquid glass background",
                           applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);
      darknessChanged =
          drawNumericInput(1239, mainX + g_w - 120, cy + 18.0f, 90, 27, darkness,
                           0.0f, 1.0f, 2, "", mx, my, clickEvent, alpha) ||
          darknessChanged;
      if (darknessChanged) Config::setLiquidGlassDarkness(darkness);
      cy += cardH + kCardGap;
    }
  }

  settingsCardDiscordRichPresence(ctx);

  settingsCardConfigProfiles(ctx);

  settingsCardSaveConfig(ctx);
}

} // namespace Tabs
} // namespace Render
