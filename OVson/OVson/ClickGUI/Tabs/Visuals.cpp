#include "Tabs.h"
#include "../State.h"
#include "../Theme.h"
#include "../Helpers.h"
#include "../../Render/RenderUtils.h"
#include "../../Render/StatsOverlay.h"
#include "../../Render/NotificationManager.h"
#include "../../Render/BetterTab.h"
#include "../../Config/Config.h"
#include "../ClickGUI.h"
#include <cstdio>
#include <cstring>
#include <functional>
#include <gl/GL.h>
#include <map>
#include <string>
#include <vector>

namespace Render {
namespace Tabs {

static float s_sortColumnBtnY = 0.0f;
static float s_sortOrderBtnY = 0.0f;
static float s_tabDisplayBtnY = 0.0f;
static float s_dropdownBtnX = 0.0f;
static float s_dropdownBtnW = 0.0f;
static bool  s_ddMenuOpen = false;
static float s_ddMenuX = 0.0f, s_ddMenuY = 0.0f, s_ddMenuW = 0.0f,
             s_ddMenuH = 0.0f;

static void drawSettingsCard(TabCtx &ctx, const char *title, const char *desc, bool &val,
                             int id, float &cy_ref);


static void visualsCardStatsOverlay(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent =
      ctx.clickEvent &&
      !(s_ddMenuOpen &&
        isHovered(ctx.mx, ctx.my, s_ddMenuX, s_ddMenuY, s_ddMenuW, s_ddMenuH));
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Stats Overlay",
                         "Display player skill metrics in a table opacity scale compact")) {
    bool ovEnabled = StatsOverlay::isEnabled();
    const float panelX = mainX + 190;
    const float panelW = g_w - 210;
    const float cardY = cy - 10;
    const float topH = 62.0f;
    const float rowH = 36.0f;
    const float cardTarget = ovEnabled ? topH + 8.0f + rowH * 3 + 6.0f : topH;
    const float cardH = cardExpandHeight("vis.stats", cardTarget);
    bool cardHover = isHovered(mx, my, panelX, cardY, panelW, cardH);
    bool toggleHover = isHovered(mx, my, panelX, cardY, panelW, topH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(panelX, cardY, panelW, cardH, cardHover, alpha, ovEnabled);
    glEnable(GL_TEXTURE_2D);
    CardClip _clip(panelX, cardY, panelW, cardH, cardH != cardTarget);

    drawSearchText(cx, cardTitleY(cy - 10), "Stats Overlay", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy - 10), "Display player skill metrics in a table",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    float swX = mainX + g_w - 65;
    glDisable(GL_TEXTURE_2D);
    drawSwitch(1, swX, cardSwitchY(cy - 10), ovEnabled, toggleHover, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && toggleHover)
      StatsOverlay::setEnabled(!ovEnabled);

    if (cardH > topH + 0.5f) {  // stays drawn while collapsing
      glDisable(GL_TEXTURE_2D);
      RenderUtils::drawRect(panelX + 16, cardY + topH, panelW - 32, 1.0f,
                            0xFFFFFFFF, 0.06f * alpha);
      glEnable(GL_TEXTURE_2D);

      const float labelX = cx;
      const float sliderX = cx + 110.0f;
      const float inputW = 58.0f;
      const float inputX = panelX + panelW - 16.0f - inputW;
      const float sliderW = inputX - 16.0f - sliderX;
      float rowY = cardY + topH + 8.0f;

      drawTextV(labelX, rowY, rowH, "Opacity", applyAlpha(0xFFA0A0A5, alpha), 0.42f);
      {
        float v = Config::getOvOpacity();
        glDisable(GL_TEXTURE_2D);
        bool ch = drawSlider(3100, sliderX, rowY + rowH * 0.5f - 3.0f, sliderW,
                             6.0f, v, 0.2f, 1.0f, mx, my, lClick, alpha);
        glEnable(GL_TEXTURE_2D);
        float pct = v * 100.0f;
        ch = drawNumericInput(3100, inputX, rowY + (rowH - 25.0f) * 0.5f,
                              inputW, 25.0f, pct, 20.0f, 100.0f, 0, "%", mx, my,
                              clickEvent, alpha) || ch;
        if (pct != v * 100.0f) v = pct / 100.0f;
        if (ch) Config::setOvOpacity(v);
      }
      rowY += rowH;

      drawTextV(labelX, rowY, rowH, "Scale", applyAlpha(0xFFA0A0A5, alpha), 0.42f);
      {
        float v = Config::getOvScale();
        glDisable(GL_TEXTURE_2D);
        bool ch = drawSlider(3101, sliderX, rowY + rowH * 0.5f - 3.0f, sliderW,
                             6.0f, v, 0.7f, 1.5f, mx, my, lClick, alpha);
        glEnable(GL_TEXTURE_2D);
        float pct = v * 100.0f;
        ch = drawNumericInput(3101, inputX, rowY + (rowH - 25.0f) * 0.5f,
                              inputW, 25.0f, pct, 70.0f, 150.0f, 0, "%", mx, my,
                              clickEvent, alpha) || ch;
        if (pct != v * 100.0f) v = pct / 100.0f;
        if (ch) Config::setOvScale(v);
      }
      rowY += rowH;

      drawTextV(labelX, rowY, rowH, "Compact rows", applyAlpha(0xFFA0A0A5, alpha), 0.42f);
      {
        bool compact = Config::isOvCompact();
        bool hRow = isHovered(mx, my, panelX, rowY, panelW, rowH);
        glDisable(GL_TEXTURE_2D);
        drawSwitch(3102, swX, rowY + (rowH - 18.0f) * 0.5f, compact, hRow, alpha);
        glEnable(GL_TEXTURE_2D);
        if (clickEvent && hRow)
          Config::setOvCompact(!compact);
      }
    }
    cy += cardH + 10.0f;
  }
}

static void visualsCardMotionBlur(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent =
      ctx.clickEvent &&
      !(s_ddMenuOpen &&
        isHovered(ctx.mx, ctx.my, s_ddMenuX, s_ddMenuY, s_ddMenuW, s_ddMenuH));
  const float alpha = ctx.alpha;

  bool notifEnabled = Config::isNotificationsEnabled();
  bool oldNotif = notifEnabled;
  drawSettingsCard(ctx, "Refined Notifications",
                   "Enable toast alerts", notifEnabled, 2, cy);
  if (notifEnabled != oldNotif) {
    Config::setNotificationsEnabled(notifEnabled);
  }

  bool techEnabled = Config::isTechEnabled();
  bool oldTech = techEnabled;
  drawSettingsCard(ctx, "Tech Overlay", "Show technical JNI and system metrics",
                   techEnabled, 9, cy);
  if (techEnabled != oldTech) {
    Config::setTechEnabled(techEnabled);
  }

  bool tcbEnabled = Config::isTeamColoredHitboxesEnabled();
  bool oldTcb = tcbEnabled;
  drawSettingsCard(ctx, "Team Hitboxes",
                   "Colours F3+B hitboxes depending on player's team",
                   tcbEnabled, 10, cy);
  if (tcbEnabled != oldTcb) {
    Config::setTeamColoredHitboxesEnabled(tcbEnabled);
  }

  bool blurEnabled = Config::isMotionBlurEnabled();
  if (shouldShowInSearch("Motion Blur", "Camera blur and phosphor trails")) {
    const float panelX = mainX + 190;
    const float panelW = g_w - 210;
    const float cardY = cy - 10;
    const float topH = 62.0f;
    const int blurMode = Config::getMotionBlurMode();
    // rows: mode, intensity, then quality (camera) and/or trail blend
    const bool handSharp = Config::isMotionBlurKeepHandSharp();
    const int blurRows = 3 + (blurMode != 1 ? 1 : 0) + (blurMode != 0 ? 1 : 0) + (handSharp ? 0 : 1);
    const float cardTarget = blurEnabled ? topH + 14.0f + blurRows * 36.0f : topH;
    const float cardH = cardExpandHeight("vis.blur", cardTarget);
    bool cardHover = isHovered(mx, my, panelX, cardY, panelW, cardH);
    bool toggleHover = isHovered(mx, my, panelX, cardY, panelW, topH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(panelX, cardY, panelW, cardH, cardHover, alpha, blurEnabled);
    glEnable(GL_TEXTURE_2D);
    CardClip _clip(panelX, cardY, panelW, cardH, cardH != cardTarget);

    drawSearchText(cx, cardTitleY(cy - 10), "Motion Blur", applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy - 10),
                         "Camera blur and phosphor trails",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    float swX = mainX + g_w - 65;
    glDisable(GL_TEXTURE_2D);
    drawSwitch(4, swX, cardSwitchY(cy - 10), blurEnabled, toggleHover, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && toggleHover) {
      blurEnabled = !blurEnabled;
      Config::setMotionBlurEnabled(blurEnabled);
    }

    if (cardH > topH + 0.5f) {
      glDisable(GL_TEXTURE_2D);
      RenderUtils::drawRect(panelX + 16, cardY + topH, panelW - 32, 1.0f,
                            0xFFFFFFFF, 0.06f * alpha);
      glEnable(GL_TEXTURE_2D);
      float rowY = cardY + topH + 12.0f;
      const float segX = cx + 110.0f, segW = panelW - 240.0f, segH = 22.0f;
      auto segmentRow = [&](const char *label, const char *const *items, int count, int sel) {
        drawTextV(cx, rowY - 6.0f, 25.0f, label, applyAlpha(kFieldLabelColor, alpha), kFieldLabelScale);
        const int hit = drawSegmented(segX, rowY - 5.0f, segW, segH, items, count, sel, mx, my,
                                      clickEvent, alpha);
        glEnable(GL_TEXTURE_2D);
        rowY += 36.0f;
        return hit;
      };
      static const char *const kModes[] = {"Camera", "Phosphor", "Both"};
      int hit = segmentRow("Type", kModes, 3, blurMode);
      if (hit >= 0 && hit != blurMode) Config::setMotionBlurMode(hit);
      drawTextV(cx, rowY - 6.0f, 25.0f, "Blur Intensity",
                applyAlpha(kFieldLabelColor, alpha), kFieldLabelScale);
      float val = Config::getMotionBlurAmount();
      glDisable(GL_TEXTURE_2D);
      bool ch = drawSlider(80, cx + 110, rowY + 6, panelW - 240, 6.0f, val, 0.0f,
                           1.0f, mx, my, lClick, alpha);
      glEnable(GL_TEXTURE_2D);
      float percentage = val * 100.0f;
      ch = drawNumericInput(80, panelX + panelW - 58.0f, rowY - 6.0f,
                            54.0f, 25.0f, percentage, 0.0f, 100.0f, 0, "%",
                            mx, my, clickEvent, alpha) || ch;
      if (percentage != val * 100.0f)
        val = percentage / 100.0f;
      if (ch) Config::setMotionBlurAmount(val);
      rowY += 36.0f;
      if (blurMode != 1) {
        static const char *const kQuality[] = {"Low", "Medium", "High"};
        hit = segmentRow("Quality", kQuality, 3, Config::getMotionBlurQuality());
        if (hit >= 0) Config::setMotionBlurQuality(hit);
      }
      if (blurMode != 0) {
        static const char *const kBlend[] = {"Smooth", "Bright", "Soft"};
        hit = segmentRow("Phosphor", kBlend, 3, Config::getMotionBlurTrailBlend());
        if (hit >= 0) Config::setMotionBlurTrailBlend(hit);
      }
      static const char *const kHand[] = {"Sharp", "Blurred"};
      hit = segmentRow("Held Item", kHand, 2, handSharp ? 0 : 1);
      if (hit >= 0) Config::setMotionBlurKeepHandSharp(hit == 0);
      if (!handSharp) {
        drawTextV(cx, rowY - 6.0f, 25.0f, "Hand Intensity",
                  applyAlpha(kFieldLabelColor, alpha), kFieldLabelScale);
        float hv = Config::getMotionBlurHandAmount();
        glDisable(GL_TEXTURE_2D);
        bool hch = drawSlider(81, cx + 110, rowY + 6, panelW - 240, 6.0f, hv, 0.0f, 1.0f,
                              mx, my, lClick, alpha);
        glEnable(GL_TEXTURE_2D);
        float hp = hv * 100.0f;
        hch = drawNumericInput(81, panelX + panelW - 58.0f, rowY - 6.0f, 54.0f, 25.0f, hp,
                               0.0f, 100.0f, 0, "%", mx, my, clickEvent, alpha) || hch;
        if (hp != hv * 100.0f) hv = hp / 100.0f;
        if (hch) Config::setMotionBlurHandAmount(hv);
        rowY += 36.0f;
      }
    }
    cy += cardH + 10.0f;
  }
}

static void visualsCardNameTags(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent =
      ctx.clickEvent &&
      !(s_ddMenuOpen &&
        isHovered(ctx.mx, ctx.my, s_ddMenuX, s_ddMenuY, s_ddMenuW, s_ddMenuH));
  const float alpha = ctx.alpha;

  bool nameTagsEnabled = Config::isNameTagsEnabled();
  if (shouldShowInSearch("NameTags", "Adds Bedwars stats to players' own name tags")) {
    const float panelX = mainX + 190;
    const float panelW = g_w - 210;
    const float cardY = cy - 10;
    const float topH = 62.0f;
    const float lx = cx;                        // content left
    const float rx = panelX + panelW - 16.0f;   // content right

    auto slots = Config::getNameTagStats();
    auto labelFor = [](const std::string &k) -> const char * {
      if (k == "star") return "Star";
      if (k == "fkdr") return "FKDR";
      if (k == "fk")   return "Final Kills";
      if (k == "wins") return "Wins";
      if (k == "wlr")  return "WLR";
      if (k == "ws")   return "Winstreak";
      return "?";
    };

    const float statsLabelY = cardY + topH + 12.0f;
    const float chipsTop    = statsLabelY + 22.0f;
    const float chipH = 30.0f, gap = 9.0f, padX = 13.0f, numW = 14.0f;
    const float tscale = 0.45f;

    struct Rc { float x, y, w; };
    std::vector<Rc> rc(slots.size());
    {
      float curX = 0, curY = 0;
      float maxRowW = rx - lx;
      for (size_t r = 0; r < slots.size(); ++r) {
        bool en = slots[r].second;
        float lw = g_guiFont.getStringWidth(labelFor(slots[r].first)) *
                   (tscale / 0.5f);
        float w = padX * 2.0f + (en ? numW : 0.0f) + lw;
        if (curX + w > maxRowW && curX > 0) { curX = 0; curY += chipH + gap; }
        rc[r] = {curX, curY, w};
        curX += w + gap;
      }
    }
    float chipsBottom = rc.empty() ? chipsTop + chipH : chipsTop + rc.back().y + chipH;
    const float cardTarget = nameTagsEnabled ? (chipsBottom + 12.0f - cardY) : topH;
    const float cardH = cardExpandHeight("vis.nametags", cardTarget);

    bool cardHover   = isHovered(mx, my, panelX, cardY, panelW, cardH);
    bool toggleHover = isHovered(mx, my, panelX, cardY, panelW, topH);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(panelX, cardY, panelW, cardH, cardHover, alpha,
                  nameTagsEnabled);
    glEnable(GL_TEXTURE_2D);
    CardClip _clip(panelX, cardY, panelW, cardH, cardH != cardTarget);

    drawSearchText(cx, cardTitleY(cardY), "NameTags",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cardY),
                         "Adds Bedwars stats to players' own name tags",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);
    float swX = mainX + g_w - 65;
    glDisable(GL_TEXTURE_2D);
    drawSwitch(7, swX, cardSwitchY(cardY), nameTagsEnabled, toggleHover, alpha);
    glEnable(GL_TEXTURE_2D);
    if (clickEvent && toggleHover) {
      nameTagsEnabled = !nameTagsEnabled;
      Config::setNameTagsEnabled(nameTagsEnabled);
    }

    if (cardH > topH + 0.5f) {
      glDisable(GL_TEXTURE_2D);
      RenderUtils::drawRect(panelX + 16, cardY + topH, panelW - 32, 1.0f,
                            0xFFFFFFFF, 0.06f * alpha);
      glEnable(GL_TEXTURE_2D);

      drawTextV(lx, statsLabelY, 18.0f, "Stats",
                applyAlpha(kFieldLabelColor, alpha), kFieldLabelScale);
      drawTextV(lx + textW("Stats", kFieldLabelScale) + 10.0f, statsLabelY, 18.0f,
                "click to toggle  -  drag to reorder",
                applyAlpha(kFieldHintColor, alpha), 0.34f);

      static int  s_chipDrag  = -1;
      static int  s_chipPress = -1;
      static bool s_chipMoved = false;
      auto chipAt = [&](float px, float py) -> int {
        for (size_t r = 0; r < rc.size(); ++r) {
          float absX = lx + rc[r].x;
          float absY = chipsTop + rc[r].y;
          if (px >= absX && px <= absX + rc[r].w && py >= absY && py <= absY + chipH)
            return (int)r;
        }
        return -1;
      };

      static std::map<std::string, float> s_ax, s_ay;
      int enRank = 0;
      for (size_t r = 0; r < slots.size(); ++r) {
        const std::string &k = slots[r].first;
        float txr = rc[r].x, tyr = rc[r].y;
        if (!s_ax.count(k)) { s_ax[k] = txr; s_ay[k] = tyr; }
        s_ax[k] += (txr - s_ax[k]) * 0.30f;
        s_ay[k] += (tyr - s_ay[k]) * 0.30f;
        float x = lx + s_ax[k], y = chipsTop + s_ay[k], w = rc[r].w;

        bool en = slots[r].second;
        bool dragging = ((int)r == s_chipDrag);
        float absRCX = lx + rc[r].x;
        float absRCY = chipsTop + rc[r].y;
        bool hov = isHovered(mx, my, absRCX, absRCY, w, chipH);

        glDisable(GL_TEXTURE_2D);
        if (en) {
          RenderUtils::drawGlow(x, y, w, chipH, 9.0f, ClickGUITheme::accent(),
                                (dragging ? 0.5f : 0.30f) * alpha);
          RenderUtils::drawRoundedRect(x, y, w, chipH, 9.0f,
                                       ClickGUITheme::accent(), 0.92f * alpha);
          if (dragging || hov)
            RenderUtils::drawRoundedOutline(x, y, w, chipH, 9.0f, 1.5f,
                                            0xFFFFFFFF,
                                            (dragging ? 0.85f : 0.35f) * alpha);
        } else {
          DWORD cb = hov ? 0x16FFFFFF : 0x0CFFFFFF;
          RenderUtils::drawRoundedRect(x, y, w, chipH, 9.0f, cb,
                                       (((cb >> 24) & 0xFF) / 255.0f) * alpha);
          RenderUtils::drawRoundedOutline(x, y, w, chipH, 9.0f, 1.0f, 0x22FFFFFF,
                                          0.6f * alpha);
        }
        glEnable(GL_TEXTURE_2D);

        float tx = x + padX;
        if (en) {
          char nb[4];
          snprintf(nb, sizeof(nb), "%d", ++enRank);
          drawTextV(tx, y, chipH, nb, applyAlpha(0xB0FFFFFF, alpha), tscale);
          tx += numW;
        }
        drawTextV(tx, y, chipH, labelFor(k),
                  applyAlpha(en ? 0xFFFFFFFF : 0xFFA0A0A8, alpha), tscale);
      }

      if (clickEvent) {
        int hit = chipAt(mx, my);
        if (hit >= 0) { s_chipDrag = hit; s_chipPress = hit; s_chipMoved = false; }
      }
      if (s_chipDrag >= 0 && lClick) {
        int tgt = chipAt(mx, my);
        if (tgt >= 0 && tgt != s_chipDrag) {
          auto mv = slots[s_chipDrag];
          slots.erase(slots.begin() + s_chipDrag);
          slots.insert(slots.begin() + tgt, mv);
          Config::setNameTagStats(slots);
          s_chipDrag = tgt;
          s_chipMoved = true;
        }
      }
      if (!lClick) {
        if (s_chipDrag >= 0 && !s_chipMoved && s_chipPress >= 0 &&
            s_chipPress < (int)slots.size()) {
          slots[s_chipPress].second = !slots[s_chipPress].second;
          Config::setNameTagStats(slots);
        }
        s_chipDrag = -1;
        s_chipPress = -1;
        s_chipMoved = false;
      }
    }

    cy += cardH + 10.0f;
  }
}

static void visualsCardTableCustomization(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent =
      ctx.clickEvent &&
      !(s_ddMenuOpen &&
        isHovered(ctx.mx, ctx.my, s_ddMenuX, s_ddMenuY, s_ddMenuW, s_ddMenuH));
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Table Customization", "Columns and sorting for stats table")) {
    cy += 20;
    drawSectionLabel(cx, cy, "Table Customization", alpha);
    cy += 30;

    {
    const float totalW = g_w - 240.0f;
    const float leftW  = 200.0f;
    const float pGap   = 12.0f;
    const float rightW = totalW - leftW - pGap;
    const float leftX  = cx;
    const float rightX = cx + leftW + pGap;
    const float paneY  = cy;

    const float pad    = 14.0f;
    const float fieldStep = 58.0f;
    const float ddH    = 28.0f;
    const float leftH  = pad + 2 * fieldStep + 16.0f + ddH + pad;

    struct ColToggle {
      std::string name;
      bool enabled;
      std::function<void(bool)> setter;
    };
    std::vector<ColToggle> toggles;
    if (s_columnTargetMode == 0) {
      toggles = {
          {"Star", Config::isOvShowStar(),
           [](bool b) { Config::setOvShowStar(b); }},
          {"FK", Config::isOvShowFk(), [](bool b) { Config::setOvShowFk(b); }},
          {"FKDR", Config::isOvShowFkdr(),
           [](bool b) { Config::setOvShowFkdr(b); }},
          {"Wins", Config::isOvShowWins(),
           [](bool b) { Config::setOvShowWins(b); }},
          {"WLR", Config::isOvShowWlr(),
           [](bool b) { Config::setOvShowWlr(b); }},
          {"WS", Config::isOvShowWs(), [](bool b) { Config::setOvShowWs(b); }},
          {"Kills", Config::isOvShowKills(),
           [](bool b) { Config::setOvShowKills(b); }},
          {"KDR", Config::isOvShowKdr(),
           [](bool b) { Config::setOvShowKdr(b); }},
          {"Beds", Config::isOvShowBeds(),
           [](bool b) { Config::setOvShowBeds(b); }},
          {"BLR", Config::isOvShowBlr(),
           [](bool b) { Config::setOvShowBlr(b); }},
          {"Ping", Config::isOvShowPing(),
           [](bool b) { Config::setOvShowPing(b); }},
          {"Tags", Config::isOvShowTags(),
           [](bool b) { Config::setOvShowTags(b); }}};
    } else {
      toggles = {{"Star", Config::isProShowStar(),
                  [](bool b) { Config::setProShowStar(b); }},
                 {"FK", Config::isProShowFk(),
                  [](bool b) { Config::setProShowFk(b); }},
                 {"FKDR", Config::isProShowFkdr(),
                  [](bool b) { Config::setProShowFkdr(b); }},
                 {"Wins", Config::isProShowWins(),
                  [](bool b) { Config::setProShowWins(b); }},
                 {"WLR", Config::isProShowWlr(),
                  [](bool b) { Config::setProShowWlr(b); }},
                 {"WS", Config::isProShowWs(),
                  [](bool b) { Config::setProShowWs(b); }},
                 {"Kills", Config::isProShowKills(),
                  [](bool b) { Config::setProShowKills(b); }},
                 {"KDR", Config::isProShowKdr(),
                  [](bool b) { Config::setProShowKdr(b); }},
                 {"Beds", Config::isProShowBeds(),
                  [](bool b) { Config::setProShowBeds(b); }},
                 {"BLR", Config::isProShowBlr(),
                  [](bool b) { Config::setProShowBlr(b); }},
                 {"Ping", Config::isProShowPing(),
                  [](bool b) { Config::setProShowPing(b); }},
                 {"Tags", Config::isProShowTags(),
                  [](bool b) { Config::setProShowTags(b); }},
                 {"HP", Config::isProShowHp(),
                  [](bool b) { Config::setProShowHp(b); }}};
    }

    const float headH  = 46.0f;
    const float pGapX  = 8.0f;
    const float pGapY  = 8.0f;
    const float pillW  = (rightW - 2 * pad - pGapX) / 2;
    const float pillH  = 30.0f;
    const int   pRows  = ((int)toggles.size() + 1) / 2;
    const float rightH = headH + pRows * pillH + (pRows - 1) * pGapY + pad;
    const float maxH   = (leftH > rightH) ? leftH : rightH;

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(leftX, paneY, leftW, maxH, false, alpha);
    glEnable(GL_TEXTURE_2D);

    const float ddX = leftX + pad;
    const float ddW = leftW - 2 * pad;
    s_dropdownBtnX = ddX;
    s_dropdownBtnW = ddW;

    auto field = [&](int idx, const char *label, const char *value, bool &open,
                     float &btnYOut) {
      float fy = paneY + pad + idx * fieldStep;
      drawSearchText(ddX, textY(fy, 12.0f, 0.33f), label,
                           applyAlpha(ClickGUITheme::textMuted(), alpha), 0.33f);
      float by = fy + 16.0f;
      btnYOut = by;
      bool hov = isHovered(mx, my, ddX, by, ddW, ddH);
      drawDropdownButton(ddX, by, ddW, ddH, value, hov, open, alpha);
      if (clickEvent && hov) {
        bool wasOpen = open;
        s_isSortColumnDropdownOpen = false;
        s_isSortOrderDropdownOpen = false;
        s_isTabDisplayDropdownOpen = false;
        open = !wasOpen;
      }
    };

    std::string curSort = Config::getSortMode();
    field(0, "SORT COLUMN", curSort.c_str(), s_isSortColumnDropdownOpen,
          s_sortColumnBtnY);
    field(1, "SORT ORDER",
          Config::isTabSortDescending() ? "Descending" : "Ascending",
          s_isSortOrderDropdownOpen, s_sortOrderBtnY);
    std::string curDisp = Config::getTabDisplayMode();
    field(2, "TAB DISPLAY", curDisp.c_str(), s_isTabDisplayDropdownOpen,
          s_tabDisplayBtnY);

    glDisable(GL_TEXTURE_2D);
    drawThemeCard(rightX, paneY, rightW, maxH, false, alpha);
    glEnable(GL_TEXTURE_2D);

    drawTextV(rightX + pad, paneY + 2.0f, headH - 4.0f, "Visible Columns",
              applyAlpha(ClickGUITheme::textPrimary(), alpha), 0.44f);

    {
      const char *segLabels[] = {"Overlay", "Tab List"};
      const float segW = 150.0f, segH = 24.0f;
      const float segX = rightX + rightW - pad - segW;
      const float segY = paneY + (headH - segH) * 0.5f;
      int hit = drawSegmented(segX, segY, segW, segH, segLabels, 2,
                              s_columnTargetMode, mx, my, clickEvent, alpha);
      if (hit >= 0)
        s_columnTargetMode = hit;
    }

    const DWORD acc = ClickGUITheme::accent();
    for (size_t i = 0; i < toggles.size(); ++i) {
      int col = (int)(i % 2);
      int row = (int)(i / 2);
      float px = rightX + pad + col * (pillW + pGapX);
      float py = paneY + headH + row * (pillH + pGapY);
      bool hov = isHovered(mx, my, px, py, pillW, pillH);
      bool on  = toggles[i].enabled;
      const float pr = 7.0f;

      glDisable(GL_TEXTURE_2D);
      if (on) {
        RenderUtils::drawRoundedRect(px, py, pillW, pillH, pr, acc,
                                     (hov ? 0.16f : 0.11f) * alpha);
        RenderUtils::drawRoundedOutline(px, py, pillW, pillH, pr, 1.0f, acc,
                                        (hov ? 0.55f : 0.38f) * alpha);
        RenderUtils::drawCircle(px + pillW - 15.0f, py + pillH * 0.5f, 3.0f,
                                acc, alpha);
      } else {
        DWORD f = hov ? ClickGUITheme::surface2() : ClickGUITheme::surface1();
        RenderUtils::drawRoundedRect(px, py, pillW, pillH, pr, f,
                                     (((f >> 24) & 0xFF) / 255.0f) * alpha);
        DWORD b = hov ? ClickGUITheme::hairlineStrong()
                      : ClickGUITheme::hairline();
        RenderUtils::drawRoundedOutline(px, py, pillW, pillH, pr, 1.0f, b,
                                        (((b >> 24) & 0xFF) / 255.0f) * alpha);
        RenderUtils::drawCircle(px + pillW - 15.0f, py + pillH * 0.5f, 3.0f,
                                0xFF4A4F5A, alpha);
      }
      glEnable(GL_TEXTURE_2D);

      drawTextV(px + 12.0f, py, pillH, toggles[i].name,
                applyAlpha(on ? ClickGUITheme::textPrimary()
                              : (hov ? 0xFFC8CBD2 : ClickGUITheme::textMuted()),
                           alpha),
                0.40f);
      if (clickEvent && hov)
        toggles[i].setter(!toggles[i].enabled);
    }

    cy = paneY + maxH + 20;
  }
  }
}

static void visualsCardTabListOverlay(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent =
      ctx.clickEvent &&
      !(s_ddMenuOpen &&
        isHovered(ctx.mx, ctx.my, s_ddMenuX, s_ddMenuY, s_ddMenuW, s_ddMenuH));
  const float alpha = ctx.alpha;
  if (shouldShowInSearch("Tab List Overlay", "Show stats next to names in player TAB list BetterTab Compact mode")) {
    bool hTab = isHovered(mx, my, mainX + 190, cy - 10, g_w - 210, 85);
    glDisable(GL_TEXTURE_2D);
    drawThemeCard(mainX + 190, cy - 10, g_w - 210, 85, hTab, alpha);
    glEnable(GL_TEXTURE_2D);

    drawSearchText(cx, cardTitleY(cy - 10), "Tab List Overlay",
                         applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
    drawSearchText(cx, cardDescY(cy - 10),
                         "Show stats next to names in player TAB list",
                         applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

    bool tabEnabled = Config::isTabEnabled();
    glDisable(GL_TEXTURE_2D);
    float tabSwX = mainX + g_w - 65;
    drawSwitch(30, tabSwX, cardSwitchY(cy - 10), tabEnabled, hTab && (my < cy + 30), alpha);
    glEnable(GL_TEXTURE_2D);

    bool hPro = hTab && (my >= cy + 30);
    bool proEnabled = Config::isBetterTabModeEnabled();
    float proAlpha = alpha * (tabEnabled ? 1.0f : 0.4f);

    drawTextV(cx, cy + 42, 26, "BetterTab",
              applyAlpha(0xFFFFFFFF, proAlpha), 0.42f);
    glDisable(GL_TEXTURE_2D);
    drawSwitch(33, tabSwX, cy + 46, proEnabled, hPro && tabEnabled, proAlpha);
    glEnable(GL_TEXTURE_2D);

    bool customizeClicked = false;
    if (tabEnabled && proEnabled) {
        float btnW = 92.0f;
        float btnH = 26.0f;
        float btnX = tabSwX - btnW - 10.0f;
        float btnY = cy + 42.0f;

        bool hCustomizeBtn = isHovered(mx, my, btnX, btnY, btnW, btnH);
        glDisable(GL_TEXTURE_2D);
        drawThemeButton(btnX, btnY, btnW, btnH, hCustomizeBtn, false, alpha);
        glEnable(GL_TEXTURE_2D);
        drawTextC(btnX, btnY, btnW, btnH, "Customize",
                  applyAlpha(hCustomizeBtn ? 0xFFFFFFFF : 0xFFC8CBD2, alpha),
                  0.40f);
        
        if (clickEvent && hCustomizeBtn) {
            BetterTab::setResizeMode(true);
            ClickGUI::setOpen(false);
            customizeClicked = true;
        }

        const bool compact = Config::isBetterTabCompact();
        const float cmpX = btnX - btnW - 8.0f;
        const bool hCompactBtn = isHovered(mx, my, cmpX, btnY, btnW, btnH);
        glDisable(GL_TEXTURE_2D);
        drawThemeButton(cmpX, btnY, btnW, btnH, hCompactBtn, compact, alpha);
        glEnable(GL_TEXTURE_2D);
        drawTextC(cmpX, btnY, btnW, btnH, compact ? "Compact: on" : "Compact: off",
                  applyAlpha(compact || hCompactBtn ? 0xFFFFFFFF : 0xFFC8CBD2, alpha),
                  0.40f);
        if (clickEvent && hCompactBtn) {
            Config::setBetterTabCompact(!compact);
            customizeClicked = true;
        }
    }

    if (clickEvent && hTab && !customizeClicked) {
      if (my < cy + 30) {
        Config::setTabEnabled(!tabEnabled);
        NotificationManager::getInstance()->add(
            "Tab", !tabEnabled ? "Tab List Enabled" : "Tab List Disabled",
            !tabEnabled ? NotificationType::Success
                        : NotificationType::Warning);
      } else if (tabEnabled) {
        Config::setBetterTabModeEnabled(!proEnabled);
        NotificationManager::getInstance()->add(
            "Tab",
            !proEnabled ? "Better Mode Enabled" : "Better Mode Disabled",
            !proEnabled ? NotificationType::Success
                        : NotificationType::Warning);
      }
    }
    
    cy += 95;
  }
}

void renderVisuals(TabCtx &ctx) {

  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent =
      ctx.clickEvent &&
      !(s_ddMenuOpen &&
        isHovered(ctx.mx, ctx.my, s_ddMenuX, s_ddMenuY, s_ddMenuW, s_ddMenuH));
  const float alpha = ctx.alpha;

  if (s_moduleSearch.empty()) {
    drawSectionLabel(cx, cy, "Overlays", alpha);
    cy += 40;
  }

  visualsCardStatsOverlay(ctx);
  visualsCardMotionBlur(ctx);
  visualsCardNameTags(ctx);

  visualsCardTableCustomization(ctx);

  if (s_moduleSearch.empty()) {
    drawSectionLabel(cx, cy, "Tab List & Chat Features", alpha);
    cy += 40;
  }

  visualsCardTabListOverlay(ctx);

    if (shouldShowInSearch("Pre-Game Chat Stats", "Auto-fetch stats when players speak in pre-game lobby")) {
      bool hChatStats = isHovered(mx, my, mainX + 190, cy - 10, g_w - 210, 62);
      glDisable(GL_TEXTURE_2D);
      drawThemeCard(mainX + 190, cy - 10, g_w - 210, 62, hChatStats, alpha);
      glEnable(GL_TEXTURE_2D);

      glEnable(GL_TEXTURE_2D);
      drawSearchText(cx, cardTitleY(cy - 10), "Pre-Game Chat Stats",
                           applyAlpha(0xFFFFFFFF, alpha * s_contentAlpha), kCardTitleScale);
      drawSearchText(
          cx, cardDescY(cy - 10), "Auto-fetch stats when players speak in pre-game lobby",
          applyAlpha(0xFFA0A0A5, alpha * s_contentAlpha), kCardDescScale);

      bool chatStatsEnabled = Config::isPreGameChatStatsEnabled();
      glDisable(GL_TEXTURE_2D);
      float csSwX = mainX + g_w - 65;
      drawSwitch(31, csSwX, cardSwitchY(cy - 10), chatStatsEnabled, hChatStats, alpha);
      glEnable(GL_TEXTURE_2D);

      if (clickEvent && hChatStats) {
        Config::setPreGameChatStatsEnabled(!chatStatsEnabled);
        NotificationManager::getInstance()->add(
            "Chat",
            !chatStatsEnabled ? "Pre-Game Stats Enabled"
                              : "Pre-Game Stats Disabled",
            !chatStatsEnabled ? NotificationType::Success
                              : NotificationType::Warning);
      }
      cy += 72;
    }

    if (shouldShowInSearch("Lobby Mention Stats", "Auto-fetch stats when your name is mentioned in lobby")) {
      bool hLobbyMention = isHovered(mx, my, mainX + 190, cy - 10, g_w - 210, 62);
      glDisable(GL_TEXTURE_2D);
      drawThemeCard(mainX + 190, cy - 10, g_w - 210, 62, hLobbyMention, alpha);
      glEnable(GL_TEXTURE_2D);

      glEnable(GL_TEXTURE_2D);
      drawSearchText(cx, cardTitleY(cy - 10), "Lobby Mention Stats",
                           applyAlpha(0xFFFFFFFF, alpha * s_contentAlpha), kCardTitleScale);
      drawSearchText(
          cx, cardDescY(cy - 10), "Auto-fetch stats when your name is mentioned in lobby",
          applyAlpha(0xFFA0A0A5, alpha * s_contentAlpha), kCardDescScale);

      bool lobbyMentionEnabled = Config::isLobbyMentionStatsEnabled();
      glDisable(GL_TEXTURE_2D);
      float lmSwX = mainX + g_w - 65;
      drawSwitch(101, lmSwX, cardSwitchY(cy - 10), lobbyMentionEnabled, hLobbyMention, alpha);
      glEnable(GL_TEXTURE_2D);

      if (clickEvent && hLobbyMention) {
        Config::setLobbyMentionStatsEnabled(!lobbyMentionEnabled);
        NotificationManager::getInstance()->add(
            "Chat",
            !lobbyMentionEnabled ? "Lobby Mention Stats Enabled"
                                 : "Lobby Mention Stats Disabled",
            !lobbyMentionEnabled ? NotificationType::Success
                                 : NotificationType::Warning);
      }
      cy += 72;
    }

    if (shouldShowInSearch("In-Game Chat Stats", "Inject player stats into chat messages")) {
      bool hovAnyStyle = false;
      float tempStyleX = cx + 80;
      for (int i = 0; i < 2; ++i) {
        if (isHovered(mx, my, tempStyleX, cardRowY(cy - 10, 1), 85, 25))
          hovAnyStyle = true;
        tempStyleX += 90;
      }

      bool hInGameChat = isHovered(mx, my, mainX + 190, cy - 10, g_w - 210, cardHeightForRows(2, 25));
      bool hovAnyStat = false;
      float tempStatX = cx + 80;
      for (int i = 0; i < 5; ++i) {
        if (isHovered(mx, my, tempStatX, cardRowY(cy - 10, 0), 50, 25))
          hovAnyStat = true;
        tempStatX += 55;
      }

      glDisable(GL_TEXTURE_2D);
      drawThemeCard(mainX + 190, cy - 10, g_w - 210, cardHeightForRows(2, 25), hInGameChat, alpha);
      glEnable(GL_TEXTURE_2D);

      drawSearchText(cx, cardTitleY(cy - 10), "In-Game Chat Stats",
                           applyAlpha(0xFFFFFFFF, alpha * s_contentAlpha), kCardTitleScale);
      drawSearchText(
          cx, cardDescY(cy - 10), "Inject player stats into chat messages",
          applyAlpha(0xFFA0A0A5, alpha * s_contentAlpha), kCardDescScale);

      bool inGameChatStatsEnabled = Config::isChatStatsEnabled();
      glDisable(GL_TEXTURE_2D);
      float igSwX = mainX + g_w - 65;
      drawSwitch(38, igSwX, cardSwitchY(cy - 10), inGameChatStatsEnabled,
                 hInGameChat && !hovAnyStat && !hovAnyStyle, alpha);
      glEnable(GL_TEXTURE_2D);

      if (clickEvent && hInGameChat && !hovAnyStat && !hovAnyStyle) {
        Config::setChatStatsEnabled(!inGameChatStatsEnabled);
        NotificationManager::getInstance()->add(
            "Chat",
            !inGameChatStatsEnabled ? "In-Game Stats Enabled" : "In-Game Stats Disabled",
            !inGameChatStatsEnabled ? NotificationType::Success
                           : NotificationType::Warning);
      }

      drawTextV(cx, cardRowY(cy - 10, 0), 25, "Stat Type",
                applyAlpha(kFieldLabelColor, alpha * s_contentAlpha), kFieldLabelScale);

      float stStatX = cx + 80;
      const char *statLabels[] = {"FKDR", "WLR", "Finals", "Wins", "BBLR"};
      const char *statKeys[] = {"fkdr", "wlr", "fk", "wins", "blr"};
      std::string curStatFmt = Config::getChatStatsFormat();

      for (int i = 0; i < 5; ++i) {
        bool hov = isHovered(mx, my, stStatX, cardRowY(cy - 10, 0), 50, 25);
        bool sel = (curStatFmt == statKeys[i]);
        glDisable(GL_TEXTURE_2D);
        drawThemeButton(stStatX, cardRowY(cy - 10, 0), 50, 25, hov, sel, alpha * s_contentAlpha);
        glEnable(GL_TEXTURE_2D);
        drawTextC(stStatX, cardRowY(cy - 10, 0), 50, 25, statLabels[i],
                  applyAlpha(sel ? 0xFFFFFFFF : 0xFF808085, alpha * s_contentAlpha),
                  0.38f);
        if (clickEvent && hov) {
          Config::setChatStatsFormat(statKeys[i]);
        }
        stStatX += 55;
      }

      drawTextV(cx, cardRowY(cy - 10, 1), 25, "Format",
                applyAlpha(kFieldLabelColor, alpha * s_contentAlpha), kFieldLabelScale);

      float stStyleX = cx + 80;
      const char *styleLabels[] = {"Compact", "Detailed"};
      const char *styleKeys[] = {"compact", "detailed"};
      std::string curStyleFmt = Config::getChatStatsStyle();

      for (int i = 0; i < 2; ++i) {
        bool hov = isHovered(mx, my, stStyleX, cardRowY(cy - 10, 1), 85, 25);
        bool sel = (curStyleFmt == styleKeys[i]);
        glDisable(GL_TEXTURE_2D);
        drawThemeButton(stStyleX, cardRowY(cy - 10, 1), 85, 25, hov, sel, alpha * s_contentAlpha);
        glEnable(GL_TEXTURE_2D);
        drawTextC(stStyleX, cardRowY(cy - 10, 1), 85, 25, styleLabels[i],
                  applyAlpha(sel ? 0xFFFFFFFF : 0xFF808085, alpha * s_contentAlpha),
                  0.38f);
        if (clickEvent && hov) {
          Config::setChatStatsStyle(styleKeys[i]);
        }
        stStyleX += 90;
      }

      cy += cardHeightForRows(2, 25) + kCardGap;
    }

    if (shouldShowInSearch("Team Stats Report", "Auto-report team averages to chat")) {
      bool hReport = isHovered(mx, my, mainX + 190, cy - 10, g_w - 210, cardHeightForRows(1, 25));

      bool hovAnyChannel = false;
      float tempChX = cx + 80;
      for (int i = 0; i < 3; ++i) {
        if (isHovered(mx, my, tempChX, cardRowY(cy - 10, 0), 55, 25))
          hovAnyChannel = true;
        tempChX += 62;
      }

      glDisable(GL_TEXTURE_2D);
      drawThemeCard(mainX + 190, cy - 10, g_w - 210, cardHeightForRows(1, 25), hReport, alpha);
      glEnable(GL_TEXTURE_2D);

      glEnable(GL_TEXTURE_2D);
      drawSearchText(cx, cardTitleY(cy - 10), "Team Stats Report",
                           applyAlpha(0xFFFFFFFF, alpha * s_contentAlpha), kCardTitleScale);
      drawSearchText(
          cx, cardDescY(cy - 10), "Auto-report team averages to chat",
          applyAlpha(0xFFA0A0A5, alpha * s_contentAlpha), kCardDescScale);

      bool reportEnabled = Config::isTeamReportEnabled();
      glDisable(GL_TEXTURE_2D);
      float repSwX = mainX + g_w - 65;
      drawSwitch(32, repSwX, cardSwitchY(cy - 10), reportEnabled, hReport && !hovAnyChannel,
                 alpha);
      glEnable(GL_TEXTURE_2D);

      if (clickEvent && hReport && !hovAnyChannel) {
        Config::setTeamReportEnabled(!reportEnabled);
        NotificationManager::getInstance()->add(
            "Team Report",
            !reportEnabled ? "Team Report Enabled" : "Team Report Disabled",
            !reportEnabled ? NotificationType::Success
                           : NotificationType::Warning);
      }

      glEnable(GL_TEXTURE_2D);
      drawTextV(cx, cardRowY(cy - 10, 0), 25, "Channel",
                applyAlpha(kFieldLabelColor, alpha * s_contentAlpha), kFieldLabelScale);

      const char *channels[] = {"/pc", "/ac", "/shout"};
      std::string curChannel = Config::getTeamReportChannel();
      float chX = cx + 80;
      for (int i = 0; i < 3; ++i) {
        bool hov = isHovered(mx, my, chX, cardRowY(cy - 10, 0), 55, 25);
        bool sel = (curChannel == channels[i]);
        glDisable(GL_TEXTURE_2D);
        drawThemeButton(chX, cardRowY(cy - 10, 0), 55, 25, hov, sel, alpha * s_contentAlpha);
        glEnable(GL_TEXTURE_2D);
        drawTextC(chX, cardRowY(cy - 10, 0), 55, 25, channels[i],
                  applyAlpha(sel ? 0xFFFFFFFF : 0xFF808085, alpha * s_contentAlpha),
                  0.40f);
        if (clickEvent && hov) {
          Config::setTeamReportChannel(channels[i]);
          NotificationManager::getInstance()->add(
              "Team Report", std::string("Channel set to ") + channels[i],
              NotificationType::Info);
        }
        chX += 62;
      }
      cy += cardHeightForRows(1, 25) + kCardGap;
    }
  if (s_moduleSearch.empty()) cy += 20;

  {
    const float mX = (s_dropdownBtnX > 0.0f) ? s_dropdownBtnX : (cx + 14.0f);
    const float mW = (s_dropdownBtnW > 0.0f) ? s_dropdownBtnW : 172.0f;
    const float btnH = 28.0f;
    const bool rawClick = ctx.clickEvent;

    animTo(s_sortColumnDropdownAnim, s_isSortColumnDropdownOpen ? 1.0f : 0.0f, 18.0f);
    animTo(s_sortOrderDropdownAnim, s_isSortOrderDropdownOpen ? 1.0f : 0.0f, 18.0f);
    animTo(s_tabDisplayDropdownAnim, s_isTabDisplayDropdownOpen ? 1.0f : 0.0f, 18.0f);

    s_ddMenuOpen = false;
    auto menu = [&](float btnY, const char *const *items, int count, int sel,
                    float anim, bool &open) -> int {
      if (anim <= 0.01f)
        return -1;
      float menuY = btnY + btnH;
      float menuH = 4.0f + 8.0f + 26.0f * count;
      if (open) {
        s_ddMenuOpen = true;
        s_ddMenuX = mX;
        s_ddMenuY = menuY;
        s_ddMenuW = mW;
        s_ddMenuH = menuH;
      }
      int hit = drawDropdownMenu(mX, menuY, mW, items, count, sel, mx, my,
                                 rawClick, anim, alpha);
      if (open && rawClick && hit < 0 &&
          !isHovered(mx, my, mX, btnY, mW, btnH + menuH + 4.0f))
        open = false;
      if (hit >= 0)
        open = false;
      return hit;
    };

    {
      const char *sM[] = {"Team", "Star", "FK", "FKDR", "Wins", "WLR", "WS"};
      std::string cs = Config::getSortMode();
      int sel = -1;
      for (int i = 0; i < 7; ++i)
        if (cs == sM[i]) sel = i;
      int hit = menu(s_sortColumnBtnY, sM, 7, sel, s_sortColumnDropdownAnim,
                     s_isSortColumnDropdownOpen);
      if (hit >= 0) {
        Config::setSortMode(sM[hit]);
        NotificationManager::getInstance()->add(
            "Sort", "Sorting by " + std::string(sM[hit]),
            NotificationType::Info);
      }
    }
    {
      const char *oM[] = {"Ascending", "Descending"};
      int sel = Config::isTabSortDescending() ? 1 : 0;
      int hit = menu(s_sortOrderBtnY, oM, 2, sel, s_sortOrderDropdownAnim,
                     s_isSortOrderDropdownOpen);
      if (hit >= 0) {
        Config::setTabSortDescending(hit == 1);
        NotificationManager::getInstance()->add(
            "Sort", std::string("Order: ") + oM[hit], NotificationType::Info);
      }
    }
    {
      const char *dM[] = {"fk", "fkdr", "wins", "wlr", "ws"};
      std::string cd = Config::getTabDisplayMode();
      int sel = -1;
      for (int i = 0; i < 5; ++i)
        if (cd == dM[i]) sel = i;
      int hit = menu(s_tabDisplayBtnY, dM, 5, sel, s_tabDisplayDropdownAnim,
                     s_isTabDisplayDropdownOpen);
      if (hit >= 0) {
        Config::setTabDisplayMode(dM[hit]);
        NotificationManager::getInstance()->add(
            "Tab", "Display: " + std::string(dM[hit]), NotificationType::Info);
      }
    }
  }

  if (s_moduleSearch.empty()) {
    renderCustomScripts(ctx, "Visuals");
  }
}

static void drawSettingsCard(TabCtx &ctx, const char *title, const char *desc, bool &val,
                             int id, float &cy_ref) {
  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  lClick = ctx.lClick;
  const bool  clickEvent =
      ctx.clickEvent &&
      !(s_ddMenuOpen &&
        isHovered(ctx.mx, ctx.my, s_ddMenuX, s_ddMenuY, s_ddMenuW, s_ddMenuH));
  const float alpha = ctx.alpha;
  (void)cy;
  if (!shouldShowInSearch(title, desc)) return;
  bool hover = isHovered(mx, my, mainX + 190, cy_ref - 10, g_w - 210, 62);

  glDisable(GL_TEXTURE_2D);
  drawThemeCard(mainX + 190, cy_ref - 10, g_w - 210, 62, hover, alpha, val);
  glEnable(GL_TEXTURE_2D);

  drawSearchText(cx, cardTitleY(cy_ref - 10), title, applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
  drawSearchText(cx, cardDescY(cy_ref - 10), desc, applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

  float swX = mainX + g_w - 65;
  drawSwitch(id, swX, cardSwitchY(cy_ref - 10), val, hover, alpha);

  if (clickEvent && hover) {
    val = !val;
  }
  cy_ref += 72;
  
}

} // namespace Tabs
} // namespace Render
