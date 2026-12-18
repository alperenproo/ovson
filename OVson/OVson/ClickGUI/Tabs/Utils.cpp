#include "Tabs.h"
#include "../State.h"
#include "../Theme.h"
#include "../ClickGUI.h"
#include "../Helpers.h"
#include "../../Render/RenderUtils.h"
#include "../../Render/NotificationManager.h"
#include "../../Config/Config.h"
#include "../../Logic/BlockHitSound.h"
#include "../../Logic/MojangCape.h"
#include "../../Utils/ReplaySpammer.h"
#include "../ClickGUI_Bridge.h"
#include "../../Services/IrcService.h"
#include <cmath>
#include <cstdio>
#include <gl/GL.h>
#include <string>

namespace Render {
namespace Tabs {

// ---- cards of renderUtils ----

static void utilsCardChatBypass(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Chat Bypass", "Allows sending messages that would normally be blocked")) {
    drawSectionLabel(cx, cy, "Chat Bypasser", alpha);

    bool hBypass = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, 85);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, 85, hBypass, alpha);

    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cardTitleY(cy + 30), "Bypass Chat Filter",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(
        cx, cardDescY(cy + 30), "Allows sending messages that would normally be blocked",
        applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    bool bypassEnabled = Config::isChatBypasserEnabled();
    glDisable(GL_TEXTURE_2D);
    float bypassSwX = mainX + g_w - 65;
    drawSwitch(14, bypassSwX, cardSwitchY(cy + 30), bypassEnabled, hBypass && (my < cy + 65),
               alpha);
    glEnable(GL_TEXTURE_2D);

    bool hSmart = hBypass && (my >= cy + 65);
    bool smartEnabled = Config::isSmartChatBypassEnabled();
    float smartAlpha = alpha * (bypassEnabled ? 1.0f : 0.4f);

    drawSearchText(cx + 10, cy + 85, "Smart Mode",
                         applyAlpha(0xFFFFFFFF, smartAlpha), 0.42f);
    glDisable(GL_TEXTURE_2D);
    drawSwitch(25, bypassSwX, cy + 86, smartEnabled, hSmart && bypassEnabled,
               smartAlpha);
    glEnable(GL_TEXTURE_2D);

    if (clickEvent && hBypass) {
      if (my < cy + 65) {
        Config::setChatBypasserEnabled(!bypassEnabled);
        NotificationManager::getInstance()->add(
            "Utils", !bypassEnabled ? "Bypasser Enabled" : "Bypasser Disabled",
            !bypassEnabled ? NotificationType::Success
                           : NotificationType::Warning);
      } else if (bypassEnabled) {
        Config::setSmartChatBypassEnabled(!smartEnabled);
      }
    }
    cy += 135;
  }
}

static void utilsCardDirectUUID(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Direct UUID", "Use direct game UUIDs for faster stats Faster Stats")) {
    drawSectionLabel(cx, cy, "Faster Stats", alpha);
    bool hNicked = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, kCardTopH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, 60, hNicked, alpha);

    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cardTitleY(cy + 30), "Direct UUID Fetching",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy + 30), "Use direct game UUIDs for faster stats",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    bool nickedBypass = Config::isNickedBypass();
    glDisable(GL_TEXTURE_2D);
    float nickSwX = mainX + g_w - 65;
    drawSwitch(20, nickSwX, cardSwitchY(cy + 30), nickedBypass, hNicked, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && hNicked) {
      Config::setNickedBypass(!nickedBypass);
      NotificationManager::getInstance()->add(
          "Utils",
          !nickedBypass ? "Direct UUID Fetching Enabled"
                        : "Direct UUID Fetching Disabled",
          !nickedBypass ? NotificationType::Success
                        : NotificationType::Warning);
    }
    cy += 110;
  }
}

static void utilsCardRawMouseFix(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Raw Mouse Fix", "Fixes choppy mouse movement in-game Raw Mouse Input")) {
    drawSectionLabel(cx, cy, "Raw Mouse Fix", alpha);
    bool hMouse = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, kCardTopH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, 60, hMouse, alpha);

    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cardTitleY(cy + 30), "Raw Mouse Input",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy + 30), "Fixes choppy mouse movement in-game",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    bool mouseFix = Config::isRawMouseFixEnabled();
    glDisable(GL_TEXTURE_2D);
    float mouseSwX = mainX + g_w - 65;
    drawSwitch(28, mouseSwX, cardSwitchY(cy + 30), mouseFix, hMouse, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && hMouse) {
      Config::setRawMouseFixEnabled(!mouseFix);
      NotificationManager::getInstance()->add(
          "Utils",
          !mouseFix ? "Raw Mouse Fix Enabled"
                    : "Raw Mouse Fix Disabled",
          !mouseFix ? NotificationType::Success
                    : NotificationType::Warning);
    }
    cy += 110;
  }
}

static void utilsCardMuteOwnFootsteps(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Mute Own Footsteps", "Silences your own footstep sounds mute own steps")) {
    drawSectionLabel(cx, cy, "Footsteps", alpha);
    bool hMute = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, kCardTopH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, 60, hMute, alpha);

    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cardTitleY(cy + 30), "Mute Own Steps",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy + 30), "Silences your own footstep sounds",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    bool muteSteps = Config::isMuteOwnStepsEnabled();
    glDisable(GL_TEXTURE_2D);
    float muteSwX = mainX + g_w - 65;
    drawSwitch(131, muteSwX, cardSwitchY(cy + 30), muteSteps, hMute, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && hMute) {
      Config::setMuteOwnStepsEnabled(!muteSteps);
      NotificationManager::getInstance()->add(
          "Utils",
          !muteSteps ? "Mute Own Steps Enabled"
                     : "Mute Own Steps Disabled",
          !muteSteps ? NotificationType::Success
                     : NotificationType::Warning);
    }
    cy += 110;
  }
}

static void utilsCardBowHitDistance(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Bow Hit Distance", "Shows shot distance in chat when an arrow hits an enemy player bow distance shot")) {
    drawSectionLabel(cx, cy, "Bow Distance", alpha);
    bool hBowDist = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, kCardTopH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, 60, hBowDist, alpha);

    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cardTitleY(cy + 30), "Bow Hit Distance",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy + 30), "Shows shot distance in chat when an arrow hits an enemy player",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    bool bowDist = Config::isBowDistanceEnabled();
    glDisable(GL_TEXTURE_2D);
    float bowSwX = mainX + g_w - 65;
    drawSwitch(132, bowSwX, cardSwitchY(cy + 30), bowDist, hBowDist, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && hBowDist) {
      Config::setBowDistanceEnabled(!bowDist);
      NotificationManager::getInstance()->add(
          "Utils",
          !bowDist ? "Bow Hit Distance Enabled"
                   : "Bow Hit Distance Disabled",
          !bowDist ? NotificationType::Success
                   : NotificationType::Warning);
    }
    cy += 110;
  }
}

static void utilsCardPreventBowDropping(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Prevent Bow Dropping", "Stops you from accidentally dropping your bow with the drop key prevent bow drop")) {
    drawSectionLabel(cx, cy, "Prevent Bow Drop", alpha);
    bool hBowDrop = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, kCardTopH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, 60, hBowDrop, alpha);

    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cardTitleY(cy + 30), "Prevent Bow Dropping",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy + 30), "Stops you from accidentally dropping your bow with the drop key",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    bool bowDrop = Config::isPreventBowDropEnabled();
    glDisable(GL_TEXTURE_2D);
    float dropSwX = mainX + g_w - 65;
    drawSwitch(133, dropSwX, cardSwitchY(cy + 30), bowDrop, hBowDrop, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && hBowDrop) {
      Config::setPreventBowDropEnabled(!bowDrop);
      NotificationManager::getInstance()->add(
          "Utils",
          !bowDrop ? "Prevent Bow Dropping Enabled"
                   : "Prevent Bow Dropping Disabled",
          !bowDrop ? NotificationType::Success
                   : NotificationType::Warning);
    }
    cy += 110;
  }
}

static void utilsCardIRC(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("IRC", "IRC chat network prefix @ encrypted cross-server chat ding sound appear offline")) {
    drawSectionLabel(cx, cy, "IRC", alpha);
    bool ircEnabled = Config::isIrcEnabled();
    const float ircTarget = ircEnabled ? 160.0f : 60.0f;
    const float ircCardH = cardExpandHeight("utl.irc", ircTarget);
    bool hIrc = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, ircCardH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, ircCardH, hIrc, alpha);
    CardClip _clip(mainX + 190, cy + 30, g_w - 210, ircCardH, ircCardH != ircTarget);

    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cardTitleY(cy + 30), "IRC Chat",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy + 30), "Encrypted cross-server chat (Prefix: @)",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    float ircSwX = mainX + g_w - 65;
    bool hIrcMaster = isHovered(mx, my, ircSwX - 5, cy + 35, 45, 25);
    bool hIrcTopRow = hIrc && my < cy + 70.0f;
    glDisable(GL_TEXTURE_2D);
    drawSwitch(135, ircSwX, cardSwitchY(cy + 30), ircEnabled, hIrcMaster, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && (hIrcMaster || hIrcTopRow)) {
      bool newState = !ircEnabled;
      Config::setIrcEnabled(newState);
      if (newState) {
        IrcService::initialize();
      } else {
        IrcService::shutdown();
      }
      NotificationManager::getInstance()->add(
          "Utils",
          newState ? "IRC Enabled (Prefix: @)"
                   : "IRC Disabled",
          newState ? NotificationType::Success
                   : NotificationType::Warning);
    }

    if (ircCardH > 60.5f) {  // drawn while collapsing too
      float subY = cy + 76.0f;
      drawSearchText(cx, subY + 2.0f, "Notification Ding",
                           applyAlpha(0xFFFFFFFF, alpha), 0.44f);
      drawSearchText(cx, subY + 18.0f, "Plays in-game ding sound when a new message arrives",
                           applyAlpha(0xFFA0A0A5, alpha), 0.38f);

      bool ircDing = Config::isIrcDingEnabled();
      bool hDingSw = isHovered(mx, my, ircSwX - 5, subY + 2.0f, 45, 25);
      bool hDingRow = hIrc && my >= cy + 70.0f && my < cy + 115.0f;
      glDisable(GL_TEXTURE_2D);
      drawSwitch(136, ircSwX, subY + 10.0f, ircDing, hDingSw, alpha);
      glEnable(GL_TEXTURE_2D);
      if (clickEvent && (hDingSw || hDingRow)) {
        Config::setIrcDingEnabled(!ircDing);
        NotificationManager::getInstance()->add(
            "Utils",
            !ircDing ? "IRC Ding Sound Enabled"
                     : "IRC Ding Sound Disabled",
            !ircDing ? NotificationType::Success
                     : NotificationType::Warning);
      }

      float subY2 = cy + 120.0f;
      drawSearchText(cx, subY2 + 2.0f, "Appear Offline",
                           applyAlpha(0xFFFFFFFF, alpha), 0.44f);
      drawSearchText(cx, subY2 + 18.0f, "Hides you from the IRC user list (.irc list)",
                           applyAlpha(0xFFA0A0A5, alpha), 0.38f);

      bool ircOffline = IrcService::isAppearOffline();
      bool hOfflineSw = isHovered(mx, my, ircSwX - 5, subY2 + 2.0f, 45, 25);
      bool hOfflineRow = hIrc && my >= cy + 115.0f;
      glDisable(GL_TEXTURE_2D);
      drawSwitch(137, ircSwX, subY2 + 10.0f, ircOffline, hOfflineSw, alpha);
      glEnable(GL_TEXTURE_2D);
      if (clickEvent && (hOfflineSw || hOfflineRow)) {
        bool nextOffline = !ircOffline;
        IrcService::setAppearOffline(nextOffline);
        NotificationManager::getInstance()->add(
            "Utils",
            nextOffline ? "IRC: Appear Offline Enabled"
                        : "IRC: Appear Offline Disabled",
            nextOffline ? NotificationType::Warning
                        : NotificationType::Success);
      }
    }
    cy += ircCardH + 50.0f;
  }
}

static void utilsCardCapeFixer(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Cape Fixer", "Restores your mojang cape when nicked")) {
    drawSectionLabel(cx, cy, "Original Capes", alpha);
    const bool capeEnabled = Config::isMojangCapeEnabled();
    const float capeTarget = capeEnabled ? 105.0f : 60.0f;
    const float capeCardH = cardExpandHeight("utl.cape", capeTarget);
    bool hCape = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, capeCardH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, capeCardH, hCape, alpha, capeEnabled);
    CardClip _clip(mainX + 190, cy + 30, g_w - 210, capeCardH, capeCardH != capeTarget);

    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cardTitleY(cy + 30), "Cape Fixer",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy + 30), "Restores your mojang cape when nicked",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    glDisable(GL_TEXTURE_2D);
    float capeSwX = mainX + g_w - 65;
    drawSwitch(134, capeSwX, cardSwitchY(cy + 30), capeEnabled, hCape, alpha);
    glEnable(GL_TEXTURE_2D);

    if (clickEvent && isHovered(mx, my, capeSwX - 5, cy + 35, 45, 25)) {
      Config::setMojangCapeEnabled(!capeEnabled);
      NotificationManager::getInstance()->add(
          "Utils",
          !capeEnabled ? "Mojang Cape Enabled"
                       : "Mojang Cape Disabled",
          !capeEnabled ? NotificationType::Success
                       : NotificationType::Warning);
    } else if (clickEvent && hCape && my < cy + 70) {
      Config::setMojangCapeEnabled(!capeEnabled);
      NotificationManager::getInstance()->add(
          "Utils",
          !capeEnabled ? "Mojang Cape Enabled"
                       : "Mojang Cape Disabled",
          !capeEnabled ? NotificationType::Success
                       : NotificationType::Warning);
    }

    if (capeCardH > 60.5f) {
      std::string statusText = MojangCape::hasAccountCape() ? "Account Cape: Active" : "Account Cape: Detecting...";
      float statusX = cx + 10.0f;
      float statusY = cy + 90.0f;
      drawSearchText(statusX, textY(statusY + 2.0f, 18.0f, 0.42f), statusText.c_str(),
                           applyAlpha(MojangCape::hasAccountCape() ? 0xFF10B981 : 0xFFF59E0B, alpha), 0.42f);

      float nickedX = statusX + g_guiFont.getStringWidth(statusText) * (0.42f / 0.5f) + 32.0f;
      drawSearchText(nickedX, textY(statusY + 2.0f, 18.0f, 0.42f), "Only When Nicked",
                           applyAlpha(0xFFFFFFFF, alpha), 0.42f);
      bool onlyNicked = Config::isMojangCapeOnlyNicked();
      float nickedSwX = nickedX + g_guiFont.getStringWidth("Only When Nicked") * (0.42f / 0.5f) + 16.0f;
      bool hNickedSw = isHovered(mx, my, nickedSwX - 4, statusY - 2, 45, 26);

      glDisable(GL_TEXTURE_2D);
      drawSwitch(135, nickedSwX, statusY + 2.0f, onlyNicked, hNickedSw, alpha);
      glEnable(GL_TEXTURE_2D);

      if (clickEvent && hNickedSw) {
        Config::setMojangCapeOnlyNicked(!onlyNicked);
      }
    }

    cy += capeCardH + 50.0f;
  }
}

static void utilsCardNickHelper(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const bool nickRollEnabled = Config::isNickRollEnabled();
  const float nickScoreTarget = nickRollEnabled ? 475.0f : 60.0f;
  const float nickScoreCardH = cardExpandHeight("utl.nick", nickScoreTarget);
  if (shouldShowInSearch("Nick Helper", "Score generated /nick names auto-rerolls allow logging nickreroll limbo lobby")) {
    drawSectionLabel(cx, cy, "Nick Helper", alpha);
    const bool hNickScore =
        isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, nickScoreCardH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, nickScoreCardH,
                  hNickScore, alpha);
    CardClip _clip(mainX + 190, cy + 30, g_w - 210, nickScoreCardH,
                   nickScoreCardH != nickScoreTarget);
    glEnable(GL_TEXTURE_2D);

  drawSearchText(cx, cardTitleY(cy + 30), "Score generated /nick names",
                       applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
  drawSearchText(
      cx, cardDescY(cy + 30),
      "Stops on the target word, or score when the target is empty",
      applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

  const float nickScoreSwX = mainX + g_w - 65;
  const bool hNickMaster =
      hNickScore && my >= cy + 34.0f && my < cy + 76.0f;
  glDisable(GL_TEXTURE_2D);
  drawSwitch(69, nickScoreSwX, cardSwitchY(cy + 30), nickRollEnabled, hNickMaster, alpha);
  glEnable(GL_TEXTURE_2D);
  if (clickEvent && hNickMaster) {
    if (nickRollEnabled && s_typingNickRollTarget) {
      Config::setNickRollTargetWord(s_nickRollTargetInput);
      s_nickRollTargetInput = Config::getNickRollTargetWord();
      s_typingNickRollTarget = false;
    }
    Config::setNickRollEnabled(!nickRollEnabled);
    NotificationManager::getInstance()->add(
        "Nick Score",
        !nickRollEnabled ? "Nick scoring enabled" : "Nick scoring disabled",
        !nickRollEnabled ? NotificationType::Success
                         : NotificationType::Warning);
  }

  if (nickScoreCardH > 60.5f) {

  const float nickValueRight = mainX + g_w - 38.0f;
  const float nickSliderX = cx + 100.0f;
  const float nickSliderRight = mainX + g_w - 92.0f;
  const float nickSliderW = nickSliderRight - nickSliderX;

  float nickThreshold =
      static_cast<float>(Config::getNickScoreThreshold());
  drawSearchText(cx + 10, cy + 88, "Stop score",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  bool thresholdChanged =
      drawSlider(3070, nickSliderX, cy + 96.0f, nickSliderW, 8.0f,
                 nickThreshold, 0.0f, 101.0f, mx, my, lClick, alpha);
  thresholdChanged =
      drawNumericInput(3070, nickValueRight - 50.0f, cy + 82.0f, 50.0f,
                       25.0f, nickThreshold, 0.0f, 101.0f, 0, "", mx, my,
                       clickEvent, alpha) || thresholdChanged;
  if (thresholdChanged) {
    Config::setNickScoreThreshold(
        static_cast<int>(std::lround(nickThreshold)));
  }

  const bool nickPing = Config::isNickScorePingEnabled();
  const bool hNickPing =
      hNickScore && my >= cy + 112.0f && my < cy + 148.0f;
  drawSearchText(cx + 10, cy + 124, "Ping when target/pass is found",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  glDisable(GL_TEXTURE_2D);
  drawSwitch(70, nickScoreSwX, cy + 125, nickPing, hNickPing, alpha);
  glEnable(GL_TEXTURE_2D);

  const bool alertEvery = Config::isNickScoreAlertEveryEnabled();
  const bool hAlertEvery =
      hNickScore && my >= cy + 148.0f && my < cy + 184.0f;
  drawSearchText(cx + 10, cy + 160,
                       alertEvery ? "Alert every nick" : "Alert only found",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  glDisable(GL_TEXTURE_2D);
  drawSwitch(71, nickScoreSwX, cy + 161, alertEvery, hAlertEvery, alpha);
  glEnable(GL_TEXTURE_2D);

  const bool autoReroll = Config::isNickRollAutoRerollEnabled();
  const bool hAutoReroll =
      hNickScore && my >= cy + 184.0f && my < cy + 220.0f;
  drawSearchText(cx + 10, cy + 196, "Auto TRY AGAIN until target/pass",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  glDisable(GL_TEXTURE_2D);
  drawSwitch(72, nickScoreSwX, cy + 197, autoReroll, hAutoReroll, alpha);
  glEnable(GL_TEXTURE_2D);

  const float targetBoxX = cx + 100.0f;
  const float targetBoxY = cy + 220.0f;
  const float targetBoxW = nickValueRight - targetBoxX;
  const float targetBoxH = 30.0f;
  const bool hTargetWord = isHovered(mx, my, targetBoxX, targetBoxY,
                                     targetBoxW, targetBoxH);
  drawSearchText(cx + 10, cy + 229, "Target word",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  glDisable(GL_TEXTURE_2D);
  drawTextInput(targetBoxX, targetBoxY, targetBoxW, targetBoxH,
                s_typingNickRollTarget, hTargetWord, alpha);
  glEnable(GL_TEXTURE_2D);
  std::string targetDisplay = s_nickRollTargetInput;
  if (targetDisplay.empty() && !s_typingNickRollTarget)
    targetDisplay = "empty = score mode";
  if (s_typingNickRollTarget && (GetTickCount64() / 500) % 2 == 0)
    targetDisplay += "|";
  drawSearchText(targetBoxX + 9.0f, textY(targetBoxY, targetBoxH, 0.40f),
                       targetDisplay.c_str(),
                       applyAlpha(s_nickRollTargetInput.empty() &&
                                          !s_typingNickRollTarget
                                      ? textSecondary()
                                      : textPrimary(),
                                  alpha),
                       0.40f);

  if (clickEvent && hTargetWord) {
    s_typingNickRollTarget = true;
    s_typingSearch = s_typingApiKey = s_typingAutoGG = false;
    s_typingUrchinKey = s_typingSeraphKey = false;
    s_typingAuroraApiKey = s_typingPrefix = false;
    s_typingMuteTagPlayer = false;
  } else if (clickEvent && s_typingNickRollTarget) {
    Config::setNickRollTargetWord(s_nickRollTargetInput);
    s_nickRollTargetInput = Config::getNickRollTargetWord();
    s_typingNickRollTarget = false;
  }

  float rerollDelay =
      static_cast<float>(Config::getNickRollRerollDelayMs());
  drawSearchText(cx + 10, cy + 268, "Delay",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  bool delayChanged =
      drawSlider(3071, nickSliderX, cy + 276.0f, nickSliderW, 8.0f,
                 rerollDelay, 250.0f, 5000.0f, mx, my, lClick, alpha);
  delayChanged =
      drawNumericInput(3071, nickValueRight - 62.0f, cy + 262.0f, 62.0f,
                       25.0f, rerollDelay, 250.0f, 5000.0f, 0, "ms", mx, my,
                       clickEvent, alpha) || delayChanged;
  if (delayChanged) {
    Config::setNickRollRerollDelayMs(
        static_cast<int>(std::lround(rerollDelay)));
  }

  float rerollCap = static_cast<float>(Config::getNickRollRerollCap());
  drawSearchText(cx + 10, cy + 302, "Max rerolls",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  bool capChanged =
      drawSlider(3072, nickSliderX, cy + 310.0f, nickSliderW, 8.0f, rerollCap,
                 10.0f, 10000.0f, mx, my, lClick, alpha);
  capChanged =
      drawNumericInput(3072, nickValueRight - 54.0f, cy + 296.0f, 54.0f,
                       25.0f, rerollCap, 10.0f, 10000.0f, 0, "", mx, my,
                       clickEvent, alpha) || capChanged;
  if (capChanged) {
    Config::setNickRollRerollCap(static_cast<int>(std::lround(rerollCap)));
  }

  if (clickEvent && hNickPing)
    Config::setNickScorePingEnabled(!nickPing);
  else if (clickEvent && hAlertEvery)
    Config::setNickScoreAlertEveryEnabled(!alertEvery);
  else if (clickEvent && hAutoReroll)
    Config::setNickRollAutoRerollEnabled(!autoReroll);

  const bool nickLogAll = Config::isNickRollLogAllEnabled();
  const float logRowY = cy + 338.0f;
  const bool hNickLog = hNickScore && my >= logRowY - 2.0f && my < logRowY + 44.0f;
  drawSearchText(cx + 10, logRowY + 2, "Allow logging",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  drawSearchText(cx + 10, logRowY + 18, "Log failed attempts in a folder",
                       applyAlpha(0xFFA0A0A5, alpha), 0.35f);
  drawSearchText(cx + 10, logRowY + 31, "located in %localappdata%\\OVson\\nickreroll",
                       applyAlpha(0xFF75757A, alpha), 0.30f);
  glDisable(GL_TEXTURE_2D);
  drawSwitch(73, nickScoreSwX, logRowY + 14, nickLogAll, hNickLog, alpha);
  glEnable(GL_TEXTURE_2D);
  if (clickEvent && hNickLog) {
    Config::setNickRollLogAllEnabled(!nickLogAll);
    NotificationManager::getInstance()->add(
        "Nick Score",
        !nickLogAll ? "Logging enabled (%localappdata%\\OVson\\nickreroll)"
                    : "Logging disabled",
        !nickLogAll ? NotificationType::Success : NotificationType::Warning);
  }


  const bool limboRecovery = Config::isNickRollLimboRecoveryEnabled();
  const float limboRowY = cy + 382.0f;
  const bool hNickLimbo = hNickScore && my >= limboRowY - 2.0f && my < limboRowY + 36.0f;
  drawSearchText(cx + 10, limboRowY + 2, "Auto Limbo recovery",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  drawSearchText(cx + 10, limboRowY + 18, "Escapes Hypixel Limbo to lobby automatically",
                       applyAlpha(0xFFA0A0A5, alpha), 0.35f);
  glDisable(GL_TEXTURE_2D);
  drawSwitch(74, nickScoreSwX, limboRowY + 10, limboRecovery, hNickLimbo, alpha);
  glEnable(GL_TEXTURE_2D);
  if (clickEvent && hNickLimbo) {
    Config::setNickRollLimboRecoveryEnabled(!limboRecovery);
    NotificationManager::getInstance()->add(
        "Nick Helper",
        !limboRecovery ? "Limbo recovery enabled" : "Limbo recovery disabled",
        !limboRecovery ? NotificationType::Success : NotificationType::Warning);
  }

  float lobbySwap = static_cast<float>(Config::getNickRollLobbySwapInterval());
  const float swapRowY = cy + 424.0f;
  drawSearchText(cx + 10, swapRowY + 4, "Lobby swap",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  drawSearchText(cx + 10, swapRowY + 19, "Rotate lobby every N rolls (0 = off)",
                       applyAlpha(0xFFA0A0A5, alpha), 0.35f);
  bool swapChanged =
      drawSlider(3073, nickSliderX, swapRowY + 14.0f, nickSliderW, 8.0f, lobbySwap,
                 0.0f, 100.0f, mx, my, lClick, alpha);
  swapChanged =
      drawNumericInput(3073, nickValueRight - 65.0f, swapRowY + 4.0f, 65.0f,
                       25.0f, lobbySwap, 0.0f, 100.0f, 0, " rolls", mx, my,
                       clickEvent, alpha) || swapChanged;
  if (swapChanged) {
    Config::setNickRollLobbySwapInterval(static_cast<int>(std::lround(lobbySwap)));
  }
  }
  cy += nickScoreCardH + 50.0f;
  }
}

static void utilsCardBlockHitSound(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const bool blockSoundEnabled = Config::isBlockHitSoundEnabled();
  const float blockSoundTarget = blockSoundEnabled ? 318.0f : 60.0f;
  const float blockSoundCardH = cardExpandHeight("utl.blocksound", blockSoundTarget);
  if (shouldShowInSearch("Block Hit Sound", "Plays a sound when you block a hit audio")) {
    drawSectionLabel(cx, cy, "Block Hit Sound", alpha);
    bool hBlockSound =
        isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, blockSoundCardH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, blockSoundCardH,
                  hBlockSound, alpha);
    CardClip _clip(mainX + 190, cy + 30, g_w - 210, blockSoundCardH,
                   blockSoundCardH != blockSoundTarget);
    glEnable(GL_TEXTURE_2D);

  drawSearchText(cx, cardTitleY(cy + 30), "Block Hit Sound",
                       applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
  drawSearchText(
      cx, cardDescY(cy + 30),
      "Plays a sound when you block a hit",
      applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

  const float blockSoundSwX = mainX + g_w - 65;
  bool hBlockSoundMaster = hBlockSound && my >= cy + 34 && my < cy + 76;
  glDisable(GL_TEXTURE_2D);
  drawSwitch(60, blockSoundSwX, cardSwitchY(cy + 30), blockSoundEnabled,
             hBlockSoundMaster, alpha);
  glEnable(GL_TEXTURE_2D);

  if (clickEvent && hBlockSoundMaster) {
    Config::setBlockHitSoundEnabled(!blockSoundEnabled);
    NotificationManager::getInstance()->add(
        "Utils",
        !blockSoundEnabled ? "Block Hit Sound Enabled"
                           : "Block Hit Sound Disabled",
        !blockSoundEnabled ? NotificationType::Success
                           : NotificationType::Warning);
  }

  if (blockSoundCardH > 60.5f) {

  const std::string &source = Config::getBlockHitSoundSource();
  drawSearchText(cx + 10, cy + 88, "Sound source",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  const float sourceX = mainX + g_w - 190.0f;
  const float sourceY = cy + 80.0f;
  const float sourceW = 61.0f;
  const float sourceH = 25.0f;
  const bool hDefault =
      isHovered(mx, my, sourceX, sourceY, sourceW, sourceH);
  const bool hCustom =
      isHovered(mx, my, sourceX + sourceW + 6.0f, sourceY, sourceW, sourceH);
  glDisable(GL_TEXTURE_2D);
  drawThemeButton(sourceX, sourceY, sourceW, sourceH, hDefault,
                  source == "Default", alpha);
  drawThemeButton(sourceX + sourceW + 6.0f, sourceY, sourceW, sourceH, hCustom,
                  source == "Custom", alpha);
  glEnable(GL_TEXTURE_2D);
  drawSearchText(sourceX + 8.0f, textY(sourceY, sourceH, 0.38f), "Default",
                       applyAlpha(source == "Default" ? accent()
                                                       : textSecondary(),
                                  alpha),
                       0.38f);
  drawSearchText(sourceX + sourceW + 14.0f, textY(sourceY, sourceH, 0.38f), "Custom",
                       applyAlpha(source == "Custom" ? accent()
                                                      : textSecondary(),
                                  alpha),
                       0.38f);
  if (clickEvent && hDefault) Config::setBlockHitSoundSource("Default");
  if (clickEvent && hCustom) Config::setBlockHitSoundSource("Custom");

  float blockSoundVolume = Config::getBlockHitSoundVolume();
  drawSearchText(cx + 10, cy + 125, "Volume",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  const float blockValueRight = mainX + g_w - 38.0f;
  const float blockSliderX = cx + 100.0f;
  const float blockSliderRight = mainX + g_w - 92.0f;
  bool volumeChanged = drawSlider(3060, blockSliderX, cy + 132.0f,
                 blockSliderRight - blockSliderX, 8.0f,
                 blockSoundVolume, 0.0f, 100.0f, mx, my,
                 lClick, alpha);
  volumeChanged =
      drawNumericInput(3060, blockValueRight - 54.0f, cy + 118.0f, 54.0f,
                       25.0f, blockSoundVolume, 0.0f, 100.0f, 0, "%", mx, my,
                       clickEvent, alpha) || volumeChanged;
  if (volumeChanged) {
    Config::setBlockHitSoundVolume(blockSoundVolume);
  }

  std::string filename = Config::getBlockHitSoundFilename();
  if (filename.size() > 34U) filename = filename.substr(0U, 31U) + "...";
  drawSearchText(cx + 10, cy + 162, "Selected WAV",
                       applyAlpha(0xFFFFFFFF, alpha), 0.42f);
  drawSearchText(cx + 104, cy + 162, filename.c_str(),
                       applyAlpha(textSecondary(), alpha), 0.40f);

  const char *actionLabels[] = {"Next", "Reload", "Preview", "Folder"};
  const float actionX = cx + 10.0f;
  const float actionY = cy + 185.0f;
  const float actionGap = 7.0f;
  const float actionAreaW = g_w - 260.0f;
  const float actionW = (actionAreaW - actionGap * 3.0f) / 4.0f;
  for (int index = 0; index < 4; ++index) {
    const float buttonX = actionX + index * (actionW + actionGap);
    const bool hovered =
        isHovered(mx, my, buttonX, actionY, actionW, 27.0f);
    glDisable(GL_TEXTURE_2D);
    drawThemeButton(buttonX, actionY, actionW, 27.0f, hovered, false, alpha);
    glEnable(GL_TEXTURE_2D);
    const float labelW = g_guiFont.getStringWidth(actionLabels[index]) *
                         (0.38f / 0.5f);
    drawSearchText(buttonX + actionW * 0.5f - labelW * 0.5f,
                         textY(actionY, 27.0f, 0.38f), actionLabels[index],
                         applyAlpha(hovered ? textPrimary() : textSecondary(),
                                    alpha),
                         0.38f);
    if (clickEvent && hovered) {
      if (index == 0)
        BlockHitSound::requestSelectNextCustomSound();
      else if (index == 1)
        BlockHitSound::requestCustomSoundReload();
      else if (index == 2)
        BlockHitSound::requestPreview();
      else if (!BlockHitSound::openSoundsDirectory())
        NotificationManager::getInstance()->add(
            "Block-Hit Sound", "Could not open the sounds folder",
            NotificationType::Warning);
    }
  }

  const bool waitForServer = Config::isBlockHitWaitForServerEnabled();
  const bool hWaitForServer =
      hBlockSound && my >= cy + 224.0f && my < cy + 266.0f;
  const float waitAlpha = alpha * (blockSoundEnabled ? 1.0f : 0.4f);
  drawSearchText(cx + 10, cy + 233, "Wait for server registration",
                       applyAlpha(0xFFFFFFFF, waitAlpha), 0.42f);
  drawSearchText(
      cx + 10, cy + 248,
      waitForServer ? "Confirm the hit landed before playing the sound"
                    : "Play as soon as you are blocking and taking damage",
      applyAlpha(0xFFA0A0A5, waitAlpha), 0.36f);
  glDisable(GL_TEXTURE_2D);
  drawSwitch(62, blockSoundSwX, cy + 236, waitForServer,
             hWaitForServer && blockSoundEnabled, waitAlpha);
  glEnable(GL_TEXTURE_2D);
  if (clickEvent && hWaitForServer && blockSoundEnabled) {
    Config::setBlockHitWaitForServerEnabled(!waitForServer);
  }

  bool blockSoundDebug = Config::isBlockHitSoundDebugEnabled();
  bool hBlockSoundDebug =
      hBlockSound && my >= cy + 266.0f && my < cy + 308.0f;
  const float blockSoundDebugAlpha =
      alpha * (blockSoundEnabled ? 1.0f : 0.4f);
  drawSearchText(cx + 10, cy + 281, "Debug trigger/rejection reasons",
                       applyAlpha(0xFFFFFFFF, blockSoundDebugAlpha), 0.42f);
  glDisable(GL_TEXTURE_2D);
  drawSwitch(61, blockSoundSwX, cy + 282, blockSoundDebug,
             hBlockSoundDebug && blockSoundEnabled, blockSoundDebugAlpha);
  glEnable(GL_TEXTURE_2D);

  if (clickEvent && hBlockSoundDebug) {
    Config::setBlockHitSoundDebugEnabled(!blockSoundDebug);
  }
  }
  cy += blockSoundCardH + 50.0f;
  }
}

static void utilsCardReplaySpammer(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Replay Spammer", "Replay report spammer")) {
    drawSectionLabel(cx, cy, "Replay Automations", alpha);
    bool hReplay = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, kCardTopH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, 60, hReplay, alpha);

    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cy + 40, "Replay Report Spammer",
                         applyAlpha(0xFF808085, alpha));
    drawSearchText(cx, cardDescY(cy + 30),
                         "Disabled",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    if (Utils::ReplaySpammer::getInstance().isEnabled())
      Utils::ReplaySpammer::getInstance().toggle();
    glDisable(GL_TEXTURE_2D);
    float replaySwX = mainX + g_w - 65;
    drawSwitch(21, replaySwX, cardSwitchY(cy + 30), false, false, alpha * 0.4f);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && hReplay) {
      NotificationManager::getInstance()->add(
          "Utils", "Replay Spammer is disabled",
          NotificationType::Warning);
    }
    cy += 110;
  }
}

static void utilsCardNumberDenicker(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Number Denicker", "Reveal nicks via game statistics Aurora")) {
    drawSectionLabel(cx, cy, "Aurora Denicker", alpha);
    bool hDenick = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, kCardTopH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, 60, hDenick, alpha);

    glEnable(GL_TEXTURE_2D);
    drawSearchText(cx, cardTitleY(cy + 30), "Number Denicker",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy + 30),
                         "Reveal nicks via game statistics",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    bool denickEnabled = Config::isNumberDenickerEnabled();
    glDisable(GL_TEXTURE_2D);
    float denickSwX = mainX + g_w - 65;
    drawSwitch(22, denickSwX, cardSwitchY(cy + 30), denickEnabled, hDenick, alpha);
    glEnable(GL_TEXTURE_2D);

    if (clickEvent && hDenick) {
      Config::setNumberDenickerEnabled(!denickEnabled);
      Config::save();
      NotificationManager::getInstance()->add(
          "Utils",
          !denickEnabled ? "Number Denicker Enabled"
                         : "Number Denicker Disabled",
          !denickEnabled ? NotificationType::Success
                         : NotificationType::Warning);
    }
    cy += 110;
  }
}

static void utilsCardNowPlaying(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Now Playing", "Spotify media overlay music song player style card pill hud")) {
    const bool mediaEnabled = Config::isMediaOverlayEnabled();
    static bool mediaColorsExpanded = false;
    static int mediaPicker = -1;  // 0=background, 1=accent, 2=text

    drawSectionLabel(cx, cy, "Now Playing Overlay", alpha);
    const float panelX = mainX + 190;
    const float panelW = g_w - 210;
    const float cardY = cy + 30.0f;
    const float topH = kCardTopH;
    const float rowH = 36.0f;
    const float styleLabelH = 24.0f;
    const float tileH = 74.0f;
    const int mainRows = 5;  // size, opacity, art, album colours, advanced
    float cardH = topH;
    if (mediaEnabled) {
      cardH = topH + 10.0f + styleLabelH + tileH + 10.0f + rowH * mainRows + 8.0f;
      if (mediaColorsExpanded) {
        cardH += rowH + 3 * 40.0f + 6.0f;
        if (mediaPicker >= 0) cardH += colorPickerHeight(false) + 12.0f;
      }
    }

    const float mediaTarget = cardH;
    cardH = cardExpandHeight("utl.media", mediaTarget);
    const bool hCard = isHovered(mx, my, panelX, cardY, panelW, cardH);
    const bool hTop = isHovered(mx, my, panelX, cardY, panelW, topH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(panelX, cardY, panelW, cardH, hCard, alpha, mediaEnabled);
    glEnable(GL_TEXTURE_2D);
    CardClip _clip(panelX, cardY, panelW, cardH, cardH != mediaTarget);

    drawSearchText(cx, cardTitleY(cardY), "Now Playing",
                   applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cardY),
                   "Shows the song from Spotify, YouTube or any Windows media player",
                   applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);
    const float swX = mainX + g_w - 65;
    glDisable(GL_TEXTURE_2D);
    drawSwitch(63, swX, cardSwitchY(cardY), mediaEnabled, hTop, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && hTop)
      Config::setMediaOverlayEnabled(!mediaEnabled);

    if (cardH > topH + 0.5f) {  // drawn while collapsing too
      glDisable(GL_TEXTURE_2D);
      RenderUtils::drawRect(panelX + 16, cardY + topH, panelW - 32, 1.0f,
                            0xFFFFFFFF, 0.06f * alpha);
      glEnable(GL_TEXTURE_2D);

      const float left = cx;
      const float right = panelX + panelW - 16.0f;
      float rowY = cardY + topH + 10.0f;

      // ---- style picker: 4 tiles with a small live-looking preview ----
      drawTextV(left, rowY, styleLabelH, "Style",
                applyAlpha(kFieldLabelColor, alpha), kFieldLabelScale);
      rowY += styleLabelH;
      {
        static const char *const kNames[] = {"Card", "Compact", "Pill", "HUD"};
        const int current = Config::getMediaOverlayLayout();
        const float gap = 10.0f;
        const float tileW = (right - left - gap * 3.0f) / 4.0f;
        for (int i = 0; i < 4; ++i) {
          const float tx = left + (tileW + gap) * (float)i;
          const bool sel = current == i;
          const bool hov = isHovered(mx, my, tx, rowY, tileW, tileH);
          glDisable(GL_TEXTURE_2D);
          RenderUtils::drawRoundedRect(tx, rowY, tileW, tileH, 8.0f,
                                       sel ? accent() : 0xFF26262C,
                                       alpha * (sel ? 0.16f : (hov ? 0.55f : 0.35f)));
          RenderUtils::drawRoundedOutline(tx, rowY, tileW, tileH, 8.0f, 1.0f,
                                          sel ? accent() : 0xFFFFFFFF,
                                          alpha * (sel ? 0.75f : (hov ? 0.16f : 0.07f)));

          // preview, centred in the upper part of the tile
          const DWORD hi = sel ? accent() : (hov ? 0xFFB4B4BE : 0xFF8A8A94);
          const DWORD line = 0xFFD0D0D6;
          const float pcx = tx + tileW * 0.5f, pcy = rowY + 27.0f;
          const float pa = alpha * (sel ? 1.0f : 0.85f);
          switch (i) {
          case 0: {
            const float w = 54.0f, h = 32.0f, px = pcx - w * 0.5f, py = pcy - h * 0.5f;
            RenderUtils::drawRoundedRect(px, py, w, h, 5.0f, 0xFF111116, pa);
            RenderUtils::drawRoundedRect(px + 4, py + 4, 13, 13, 3.0f, hi, pa);
            RenderUtils::drawRect(px + 21, py + 6, 22, 2, line, pa * 0.8f);
            RenderUtils::drawRect(px + 21, py + 12, 14, 2, line, pa * 0.45f);
            RenderUtils::drawRoundedRect(px + 4, py + 21, w - 8, 2, 1.0f, line, pa * 0.25f);
            RenderUtils::drawRoundedRect(px + 4, py + 21, 16, 2, 1.0f, hi, pa);
            RenderUtils::drawCircle(pcx, py + 27.5f, 2.5f, 0xFFFFFFFF, pa);
            break;
          }
          case 1: {
            const float w = 26.0f, h = 38.0f, px = pcx - w * 0.5f, py = pcy - h * 0.5f;
            RenderUtils::drawRoundedRect(px, py, w, h, 5.0f, 0xFF111116, pa);
            RenderUtils::drawRoundedRect(px + 4, py + 4, w - 8, w - 8, 3.0f, hi, pa);
            RenderUtils::drawRect(px + 6, py + 26, w - 12, 2, line, pa * 0.8f);
            RenderUtils::drawRoundedRect(px + 4, py + 32, w - 8, 2, 1.0f, hi, pa);
            break;
          }
          case 2: {
            const float w = 58.0f, h = 16.0f, px = pcx - w * 0.5f, py = pcy - h * 0.5f;
            RenderUtils::drawRoundedRect(px, py, w, h, h * 0.5f, 0xFF111116, pa);
            RenderUtils::drawCircle(px + 8, pcy, 5.0f, hi, pa);
            RenderUtils::drawRect(px + 16, py + 5, 20, 2, line, pa * 0.8f);
            RenderUtils::drawRect(px + 16, py + 9, 12, 2, line, pa * 0.45f);
            RenderUtils::drawCircle(px + w - 9, pcy, 4.0f, 0xFFFFFFFF, pa);
            break;
          }
          default: {
            const float px = pcx - 26.0f, py = pcy - 9.0f;
            RenderUtils::drawRoundedRect(px, py, 16, 16, 3.0f, hi, pa);
            RenderUtils::drawRect(px + 21, py + 2, 30, 2.5f, 0xFFFFFFFF, pa * 0.9f);
            RenderUtils::drawRect(px + 21, py + 8, 20, 2, line, pa * 0.5f);
            RenderUtils::drawRect(px + 21, py + 14, 31, 1.5f, line, pa * 0.25f);
            RenderUtils::drawRect(px + 21, py + 14, 11, 1.5f, hi, pa);
            break;
          }
          }
          glEnable(GL_TEXTURE_2D);
          const char *name = kNames[i];
          const float nw = g_guiFont.getStringWidth(name) * (0.40f / 0.5f);
          g_guiFont.drawString(tx + (tileW - nw) * 0.5f,
                               textY(rowY + tileH - 24.0f, 18.0f, 0.40f), name,
                               applyAlpha(sel ? 0xFFFFFFFF : (hov ? 0xFFE0E0E6 : 0xFFA8A8B0), alpha),
                               0.40f);
          if (clickEvent && hov && !sel) Config::setMediaOverlayLayout(i);
        }
      }
      rowY += tileH + 10.0f;

      const float sliderX = cx + 150.0f;
      const float inputW = 58.0f;
      const float inputX = right - inputW;
      const float sliderW = inputX - 16.0f - sliderX;
      auto sliderRow = [&](int id, const char *label, float value, float low,
                           float high, float factor, void (*apply)(float)) {
        drawTextV(left, rowY, rowH, label, applyAlpha(kFieldLabelColor, alpha), 0.42f);
        float v = value;
        glDisable(GL_TEXTURE_2D);
        bool ch = drawSlider(id, sliderX, rowY + rowH * 0.5f - 3.0f, sliderW, 6.0f,
                             v, low, high, mx, my, lClick && hCard, alpha);
        glEnable(GL_TEXTURE_2D);
        float shown = v * factor;
        ch = drawNumericInput(id, inputX, rowY + (rowH - 25.0f) * 0.5f, inputW, 25.0f,
                              shown, low * factor, high * factor, 0,
                              factor == 100.0f ? "%" : "", mx, my,
                              clickEvent && hCard, alpha) || ch;
        if (shown != v * factor) v = shown / factor;
        if (ch) apply(v);
        rowY += rowH;
      };
      auto switchRow = [&](int id, const char *label, const char *hint, bool on,
                           void (*apply)(bool)) {
        drawTextV(left, rowY, rowH, label, applyAlpha(kFieldLabelColor, alpha), 0.42f);
        if (hint) {
          const float lw = g_guiFont.getStringWidth(label) * (0.42f / 0.5f);
          drawTextV(left + lw + 10.0f, rowY, rowH, hint,
                    applyAlpha(kFieldHintColor, alpha), 0.36f);
        }
        const bool hRow = isHovered(mx, my, panelX, rowY, panelW, rowH);
        glDisable(GL_TEXTURE_2D);
        drawSwitch(id, swX, rowY + (rowH - 18.0f) * 0.5f, on, hRow, alpha);
        glEnable(GL_TEXTURE_2D);
        if (clickEvent && hRow) apply(!on);
        rowY += rowH;
      };

      sliderRow(3073, "Size", Config::getMediaOverlayScale(), 0.5f, 2.5f, 100.0f,
                [](float v) { Config::setMediaOverlayScale(v); });
      sliderRow(3074, "Background opacity", Config::getMediaOverlayOpacity(), 0.0f,
                1.0f, 100.0f, [](float v) { Config::setMediaOverlayOpacity(v); });
      switchRow(64, "Album art", nullptr, Config::isMediaOverlayArtEnabled(),
                [](bool b) { Config::setMediaOverlayArtEnabled(b); });
      switchRow(65, "Colors from album art", "tints the card and accent",
                Config::isMediaOverlayAlbumColors(),
                [](bool b) { Config::setMediaOverlayAlbumColors(b); });

      // advanced
      {
        drawTextV(left, rowY, rowH, "Advanced appearance",
                  applyAlpha(kFieldLabelColor, alpha), 0.42f);
        const float bw = 86.0f, bh = 26.0f;
        const float bx = right - bw, by = rowY + (rowH - bh) * 0.5f;
        const bool hb = isHovered(mx, my, bx, by, bw, bh);
        glDisable(GL_TEXTURE_2D);
        drawThemeButton(bx, by, bw, bh, hb, mediaColorsExpanded, alpha);
        glEnable(GL_TEXTURE_2D);
        const char *bl = mediaColorsExpanded ? "Hide" : "Customize";
        const float blw = g_guiFont.getStringWidth(bl) * (0.38f / 0.5f);
        g_guiFont.drawString(bx + (bw - blw) * 0.5f, textY(by, bh, 0.38f), bl,
                             applyAlpha(mediaColorsExpanded ? accent() : 0xFFFFFFFF, alpha),
                             0.38f);
        if (clickEvent && hb) {
          mediaColorsExpanded = !mediaColorsExpanded;
          if (!mediaColorsExpanded) {
            mediaPicker = -1;
            ClickGUIHelpers::cancelInlineEditors();
          }
        }
        rowY += rowH;
      }

      if (mediaColorsExpanded) {
        sliderRow(3075, "Corner rounding", Config::getMediaOverlayCorner(), 0.0f,
                  20.0f, 1.0f, [](float v) { Config::setMediaOverlayCorner(v); });
        auto colorRow = [&](int slot, const char *label, unsigned long current,
                            const char *hint) {
          drawTextV(left, rowY, 40.0f, label, applyAlpha(kFieldLabelColor, alpha), 0.42f);
          if (hint) {
            const float lw = g_guiFont.getStringWidth(label) * (0.42f / 0.5f);
            drawTextV(left + lw + 10.0f, rowY, 40.0f, hint,
                      applyAlpha(kFieldHintColor, alpha), 0.36f);
          }
          const float bw = 120.0f, bh = 30.0f;
          const float bx = right - bw, by = rowY + 5.0f;
          const bool hov = isHovered(mx, my, bx, by, bw, bh);
          glDisable(GL_TEXTURE_2D);
          drawThemeButton(bx, by, bw, bh, hov, mediaPicker == slot, alpha);
          RenderUtils::drawRoundedRect(bx + 5.0f, by + 5.0f, 28.0f, bh - 10.0f, 4.0f,
                                       0xFF000000 | current, alpha);
          glEnable(GL_TEXTURE_2D);
          char hex[12]{};
          snprintf(hex, sizeof(hex), "#%06lX", current & 0xFFFFFFUL);
          g_guiFont.drawString(bx + 42.0f, textY(by, bh, 0.38f), hex,
                               applyAlpha(0xFFC8C8CE, alpha), 0.38f);
          if (clickEvent && hov) {
            ClickGUIHelpers::cancelInlineEditors();
            mediaPicker = mediaPicker == slot ? -1 : slot;
          }
          rowY += 40.0f;
        };
        const bool albumOn = Config::isMediaOverlayAlbumColors();
        colorRow(0, "Background", Config::getMediaOverlayBgColor(),
                 albumOn ? "mixed with the album colour" : nullptr);
        colorRow(1, "Accent", Config::getMediaOverlayAccentColor(),
                 albumOn ? "used when there is no cover" : nullptr);
        colorRow(2, "Text", Config::getMediaOverlayTextColor(), nullptr);
        rowY += 6.0f;
        if (mediaPicker >= 0) {
          const unsigned long raw =
              mediaPicker == 0 ? Config::getMediaOverlayBgColor()
                               : (mediaPicker == 1 ? Config::getMediaOverlayAccentColor()
                                                   : Config::getMediaOverlayTextColor());
          std::uint32_t selected = 0xFF000000u | static_cast<std::uint32_t>(raw & 0xFFFFFFUL);
          if (drawColorPicker(9200 + mediaPicker, left, rowY, right - left, selected,
                              mx, my, lClick && hCard, clickEvent && hCard, alpha)) {
            const unsigned long rgb = selected & 0xFFFFFFu;
            if (mediaPicker == 0) Config::setMediaOverlayBgColor(rgb);
            else if (mediaPicker == 1) Config::setMediaOverlayAccentColor(rgb);
            else Config::setMediaOverlayTextColor(rgb);
          }
        }
      }
    }
    cy += cardH + 48.0f;
  }
}

static void utilsCardFPSBoost(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("FPS Boost", "fps boost performance culling entities chests signs hidden behind walls occlusion")) {
    const bool boost = Config::isFpsBoostEnabled();
    drawSectionLabel(cx, cy, "Performance", alpha);
    const float panelX = mainX + 190;
    const float panelW = g_w - 210;
    const float cardY = cy + 30.0f;
    const float topH = kCardTopH;
    const float rowH = 36.0f;
    const int rows = 6;
    const float target = boost ? topH + 10.0f + rowH * rows + 8.0f : topH;
    const float cardH = cardExpandHeight("utl.fpsboost", target);
    const bool hCard = isHovered(mx, my, panelX, cardY, panelW, cardH);
    const bool hTop = isHovered(mx, my, panelX, cardY, panelW, topH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(panelX, cardY, panelW, cardH, hCard, alpha, boost);
    glEnable(GL_TEXTURE_2D);
    CardClip _clip(panelX, cardY, panelW, cardH, cardH != target);

    drawSearchText(cx, cardTitleY(cardY), "FPS Boost",
                   applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cardY),
                   "Skips drawing far away and hidden entities, chests, signs and heads",
                   applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);
    const float swX = mainX + g_w - 65;
    glDisable(GL_TEXTURE_2D);
    drawSwitch(170, swX, cardSwitchY(cardY), boost, hTop, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && hTop) {
      Config::setFpsBoostEnabled(!boost);
      NotificationManager::getInstance()->add(
          "Utils", !boost ? "FPS Boost Enabled" : "FPS Boost Disabled",
          !boost ? NotificationType::Success : NotificationType::Warning);
    }

    if (cardH > topH + 0.5f) {  // drawn while collapsing too
      glDisable(GL_TEXTURE_2D);
      RenderUtils::drawRect(panelX + 16, cardY + topH, panelW - 32, 1.0f,
                            0xFFFFFFFF, 0.06f * alpha);
      glEnable(GL_TEXTURE_2D);

      const float left = cx;
      const float right = panelX + panelW - 16.0f;
      float rowY = cardY + topH + 10.0f;
      const float sliderX = cx + 150.0f;
      const float inputW = 58.0f;
      const float inputX = right - inputW;
      const float sliderW = inputX - 16.0f - sliderX;
      auto sliderRow = [&](int id, const char *label, float value, float low,
                           float high, void (*apply)(float)) {
        drawTextV(left, rowY, rowH, label, applyAlpha(kFieldLabelColor, alpha), 0.42f);
        float v = value;
        glDisable(GL_TEXTURE_2D);
        bool ch = drawSlider(id, sliderX, rowY + rowH * 0.5f - 3.0f, sliderW, 6.0f,
                             v, low, high, mx, my, lClick && hCard, alpha);
        glEnable(GL_TEXTURE_2D);
        float shown = std::round(v);  // whole blocks
        const float before = shown;
        ch = drawNumericInput(id, inputX, rowY + (rowH - 25.0f) * 0.5f, inputW, 25.0f,
                              shown, low, high, 0, "m", mx, my,
                              clickEvent && hCard, alpha) || ch;
        if (shown != before) v = shown;
        if (ch) apply(std::round(v));
        rowY += rowH;
      };
      auto switchRow = [&](int id, const char *label, const char *hint, bool on,
                           void (*apply)(bool)) {
        drawTextV(left, rowY, rowH, label, applyAlpha(kFieldLabelColor, alpha), 0.42f);
        if (hint) {
          const float lw = g_guiFont.getStringWidth(label) * (0.42f / 0.5f);
          drawTextV(left + lw + 10.0f, rowY, rowH, hint,
                    applyAlpha(kFieldHintColor, alpha), 0.36f);
        }
        const bool hRow = isHovered(mx, my, panelX, rowY, panelW, rowH);
        glDisable(GL_TEXTURE_2D);
        drawSwitch(id, swX, rowY + (rowH - 18.0f) * 0.5f, on, hRow, alpha);
        glEnable(GL_TEXTURE_2D);
        if (clickEvent && hRow) apply(!on);
        rowY += rowH;
      };

      switchRow(171, "Cull far entities", "items, arrows, armor stands",
                Config::isFpsBoostEntityCull(),
                [](bool b) { Config::setFpsBoostEntityCull(b); });
      sliderRow(3180, "Entity distance", Config::getFpsBoostEntityDistance(), 16.0f,
                128.0f, [](float v) { Config::setFpsBoostEntityDistance(v); });
      switchRow(172, "Cull far blocks", "chests, signs, heads, banners",
                Config::isFpsBoostTileCull(),
                [](bool b) { Config::setFpsBoostTileCull(b); });
      sliderRow(3181, "Block distance", Config::getFpsBoostTileDistance(), 8.0f, 64.0f,
                [](float v) { Config::setFpsBoostTileDistance(v); });
      switchRow(173, "Hide what's behind walls", "occlusion culling",
                Config::isFpsBoostOcclusion(),
                [](bool b) { Config::setFpsBoostOcclusion(b); });
      switchRow(174, "Also players behind walls", "hides their name tags too",
                Config::isFpsBoostOcclusionPlayers(),
                [](bool b) { Config::setFpsBoostOcclusionPlayers(b); });
      (void)right;
    }
    cy += cardH + 48.0f;
  }
}

static void utilsCardAnticheat(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const float acCardH = 262.0f;
  if (shouldShowInSearch("Anticheat", "Built-in heuristic anticheat detection NoSlow AutoBlock Eagle Scaffold")) {
    drawSectionLabel(cx, cy, "Anticheat", alpha);
    bool hAc = isHovered(mx, my, mainX + 190, cy + 30, g_w - 210, acCardH);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy + 30, g_w - 210, acCardH, hAc, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy + 30), "Detect Cheaters",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(
        cx, cardDescY(cy + 30),
        "Four client-side checks: NoSlow, AutoBlock, Eagle, Scaffold",
        applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    bool acEnabled = Config::isAnticheatEnabled();
    glDisable(GL_TEXTURE_2D);
    float acSwX = mainX + g_w - 65;
    bool hAcMaster = hAc && my < cy + 70;
    drawSwitch(40, acSwX, cardSwitchY(cy + 30), acEnabled, hAcMaster, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && hAcMaster) {
      Config::setAnticheatEnabled(!acEnabled);
      NotificationManager::getInstance()->add(
          "Utils", !acEnabled ? "Anticheat Enabled" : "Anticheat Disabled",
          !acEnabled ? NotificationType::Success : NotificationType::Warning);
    }

    float rowAlpha = alpha * (acEnabled ? 1.0f : 0.45f);
    struct AcSub {
      const char *label;
      bool (*get)();
      void (*set)(bool);
      int switchId;
    };
    static const AcSub kSubs[] = {
        {"NoSlow", &Config::isAnticheatNoSlowEnabled,
         &Config::setAnticheatNoSlowEnabled, 41},
        {"AutoBlock", &Config::isAnticheatAutoBlockEnabled,
         &Config::setAnticheatAutoBlockEnabled, 42},
        {"Eagle", &Config::isAnticheatEagleEnabled,
         &Config::setAnticheatEagleEnabled, 43},
        {"Scaffold", &Config::isAnticheatScaffoldEnabled,
         &Config::setAnticheatScaffoldEnabled, 44},
        {"Check Self", &Config::isAnticheatCheckSelfEnabled,
         &Config::setAnticheatCheckSelfEnabled, 46},
    };
    const float subStartY = cy + 84;
    const float subRowH = 32.0f;
    for (size_t i = 0; i < sizeof(kSubs) / sizeof(kSubs[0]); ++i) {
      float ry = subStartY + (float)i * subRowH;
      bool hSub = hAc && my >= ry - 2 && my < ry + subRowH - 2;
      bool cur = kSubs[i].get();
      drawSearchText(cx + 10, ry + 4, kSubs[i].label,
                           applyAlpha(0xFFFFFFFF, rowAlpha), 0.42f);
      glDisable(GL_TEXTURE_2D);
      drawSwitch(kSubs[i].switchId, acSwX, ry + 5, cur, hSub && acEnabled,
                 rowAlpha);
      glEnable(GL_TEXTURE_2D);
      if (clickEvent && hSub && acEnabled) {
        kSubs[i].set(!cur);
      }
    }
    cy += (int)acCardH + 25;
  }
}

void renderUtils(TabCtx &ctx) {

  using namespace ClickGUIState;
  using namespace ClickGUITheme;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  if (s_moduleSearch.empty()) {
    drawSectionLabel(cx, cy, "Utilities", alpha);
    cy += 40;
  }

  utilsCardChatBypass(ctx);

  utilsCardDirectUUID(ctx);

  utilsCardRawMouseFix(ctx);

  utilsCardMuteOwnFootsteps(ctx);

  utilsCardBowHitDistance(ctx);

  utilsCardPreventBowDropping(ctx);

  utilsCardIRC(ctx);

  utilsCardCapeFixer(ctx);
  utilsCardNickHelper(ctx);
  utilsCardBlockHitSound(ctx);

  utilsCardReplaySpammer(ctx);

  utilsCardNumberDenicker(ctx);


  utilsCardNowPlaying(ctx);

  utilsCardFPSBoost(ctx);
  utilsCardAnticheat(ctx);

  if (s_moduleSearch.empty()) {
    renderCustomScripts(ctx, "Utils");
  }
}

} // namespace Tabs
} // namespace Render
