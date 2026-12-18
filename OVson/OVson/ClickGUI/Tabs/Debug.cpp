#include "Tabs.h"
#include "../State.h"
#include "../Theme.h"
#include "../Helpers.h"
#include "../../Render/RenderUtils.h"
#include "../../Render/NotificationManager.h"
#include "../../Config/Config.h"
#include "../../Logic/StatsTracker.h"
#include <cstdio>
#include <gl/GL.h>
#include <string>

namespace Render {
namespace Tabs {

void renderDebug(TabCtx &ctx) {
  using namespace ClickGUIState;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  drawSectionLabel(cx, cy, "Debug Console Settings", alpha);
  cy += 40;

  {
    char perf[160];
    snprintf(perf, sizeof(perf),
             "Game: %.0f fps   |   ClickGUI CPU: %.2f ms per frame",
             g_perfFps, g_perfGuiCpuMs);
    g_guiFont.drawString(cx, cy - 18, perf, applyAlpha(0xFFA0A0A5, alpha), 0.40f);
    cy += 12;
  }

  bool dbgGlobal = Config::isGlobalDebugEnabled();
  bool hDbgCard = isHovered(mx, my, mainX + 190, cy - 10, g_w - 210, kCardTopH);

  glDisable(GL_TEXTURE_2D);
  drawThemeCard(mainX + 190, cy - 10, g_w - 210, 60, hDbgCard, alpha);
  glEnable(GL_TEXTURE_2D);

  g_guiFont.drawString(cx, cardTitleY(cy - 10), "Master Debug Switch",
                       applyAlpha(0xFFFFFFFF, alpha), kCardTitleScale);
  g_guiFont.drawString(cx, cardDescY(cy - 10), "Master toggle for all client debug logs",
                       applyAlpha(0xFFA0A0A5, alpha), kCardDescScale);

  float dbgSwX = mainX + g_w - 65;
  glDisable(GL_TEXTURE_2D);
  drawSwitch(5, dbgSwX, cardSwitchY(cy - 10), dbgGlobal, hDbgCard, alpha);
  glEnable(GL_TEXTURE_2D);

  if (clickEvent && hDbgCard)
    Config::setGlobalDebugEnabled(!dbgGlobal);

  cy += 75;

  if (Config::isGlobalDebugEnabled()) {
    auto renderDebugToggle = [&](const char *title, int id,
                                 Config::DebugCategory cat) {
      bool enabled = Config::isDebugEnabled(cat);
      bool hov = isHovered(mx, my, cx, cy - 5, 240, 30);

      drawTextV(cx, cy - 5, 28, title,
                applyAlpha(hov ? 0xFFFFFFFF : 0xFF808085, alpha), 0.44f);
      float toggleX = cx + 180;

      glDisable(GL_TEXTURE_2D);
      drawSwitch(id, toggleX, cy, enabled, hov, alpha);
      glEnable(GL_TEXTURE_2D);

      if (clickEvent && hov)
        Config::setDebugEnabled(cat, !enabled);
      cy += 35;
    };

    renderDebugToggle("Game Detection", 7,
                      Config::DebugCategory::GameDetection);
    renderDebugToggle("Urchin Service", 9, Config::DebugCategory::Urchin);
    renderDebugToggle("GUI Internals", 11, Config::DebugCategory::GUI);
    renderDebugToggle("General / Other", 12, Config::DebugCategory::General);
    cy += 15;
  }

  g_guiFont.drawString(cx, cy, "Logs are sent to OutputDebugString",
                       applyAlpha(0xFF808085, alpha), 0.42f);
  cy += 20;
  g_guiFont.drawString(cx, cy, "Use DbgView to see live output.",
                       applyAlpha(0xFF808085, alpha), 0.42f);
  cy += 40;

  bool hTest = isHovered(mx, my, cx, cy, 200, 35);
  glDisable(GL_TEXTURE_2D);
  drawThemeButton(cx, cy, 200, 35, hTest, false, alpha);
  glEnable(GL_TEXTURE_2D);

  std::string testText = "SEND TEST TOAST";
  drawTextC(cx, cy, 200, 35, "Send test toast",
            applyAlpha(hTest ? 0xFFFFFFFF : 0xFFC8CBD2, alpha), 0.42f);
  if (clickEvent && hTest) {
    NotificationManager::getInstance()->add(
        "System", "Toast notifications are working!",
        NotificationType::Success);
  }
  cy += 50;

  bool hClear = isHovered(mx, my, cx, cy, 200, 35);
  glDisable(GL_TEXTURE_2D);
  drawThemeButton(cx, cy, 200, 35, hClear, false, alpha);
  glEnable(GL_TEXTURE_2D);

  std::string clearText = "CLEAR CACHE";
  drawTextC(cx, cy, 200, 35, "Clear cache",
            applyAlpha(hClear ? 0xFFFFFFFF : 0xFFC8CBD2, alpha), 0.42f);
  if (clickEvent && hClear) {
    OVson::clearAllCaches();
    NotificationManager::getInstance()->add(
        "System", "All caches cleared and reset!", NotificationType::Success);
  }
  cy += 50;
}

} // namespace Tabs
} // namespace Render
