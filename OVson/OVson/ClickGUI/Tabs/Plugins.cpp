#include "Tabs.h"
#include "../State.h"
#include "../Theme.h"
#include "../Helpers.h"
#include "../../Render/RenderUtils.h"
#include "../../Render/NotificationManager.h"
#include "../../Plugins/PluginLoader.h"
#include "../../Utils/Logger.h"
#include "../../Java.h"
#include <gl/GL.h>
#include "../../JavaHook/JavaHook.h"
#include "../ClickGUI_Bridge.h"
#include "../ClickGUI.h"
#include <windows.h>
#include <shlobj.h>
#include <filesystem>

namespace Render {
namespace Tabs {

static bool s_pluginsDirty = false;

static std::vector<std::string> readPluginLoadProblems() {
  std::vector<std::string> out;
  wchar_t *localAppData = nullptr;
  if (SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, NULL, &localAppData) != S_OK)
    return out;
  std::wstring path = std::wstring(localAppData) + L"\\OVson\\plugins\\plugin_debug.log";
  CoTaskMemFree(localAppData);
  FILE *f = nullptr;
  if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return out;
  std::string all;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), f)) > 0) all.append(buf, n);
  fclose(f);
  size_t start = all.rfind("=== Starting Plugin Load ===");
  if (start == std::string::npos) return out;
  std::string currentJar;
  size_t pos = start;
  while (pos < all.size()) {
    size_t end = all.find('\n', pos);
    if (end == std::string::npos) end = all.size();
    std::string line = all.substr(pos, end - pos);
    pos = end + 1;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    const std::string jarTag = "Loading plugin jar: ";
    size_t j = line.find(jarTag);
    if (j != std::string::npos) { currentJar = line.substr(j + jarTag.size()); continue; }
    if (line.find("Exception while inspecting class") != std::string::npos ||
        line.find("Failed to load plugin") != std::string::npos ||
        line.find("ScriptManager.init failed") != std::string::npos) {
      size_t k = line.find_first_not_of(" ->");
      std::string msg = (k == std::string::npos) ? line : line.substr(k);
      if (!currentJar.empty()) msg = currentJar + ": " + msg;
      if (msg.size() > 140) msg = msg.substr(0, 137) + "...";
      out.push_back(msg);
      if (out.size() >= 6) break;
    }
  }
  return out;
}

void renderPlugins(TabCtx &ctx) {
  using namespace ClickGUIState;
  using namespace ClickGUIHelpers;
  const float mainX = ctx.mainX;
  const float cx    = ctx.cx;
  float      &cy    = ctx.cy;
  const float mx    = ctx.mx;
  const float my    = ctx.my;
  const bool  clickEvent = ctx.clickEvent;
  const float alpha = ctx.alpha;

  const bool isSearching = !s_moduleSearch.empty();

  if (!isSearching) {
    drawSectionLabel(cx, cy, "Plugins", alpha);
    cy += 28;

    {
      float btnW = 160.0f, btnH = 36.0f;
      float btnX = mainX + 200, btnY = cy;
      bool hBtn = isHovered(mx, my, btnX, btnY, btnW, btnH);
      glDisable(GL_TEXTURE_2D);
      drawThemeButton(btnX, btnY, btnW, btnH, hBtn, false, alpha);
      glEnable(GL_TEXTURE_2D);
      drawTextC(btnX, btnY, btnW, btnH, "+ Add Plugin",
                           applyAlpha(hBtn ? 0xFFFFFFFF : 0xFFC0C0C5, alpha),
                           0.44f);
      if (clickEvent && hBtn) {
        wchar_t* localAppData;
        if (SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, NULL, &localAppData) == S_OK) {
          std::wstring dir = std::wstring(localAppData) + L"\\OVson\\plugins";
          CoTaskMemFree(localAppData);
          if (!std::filesystem::exists(dir))
            std::filesystem::create_directories(dir);
          ShellExecuteW(NULL, L"open", L"explorer.exe", dir.c_str(), NULL, SW_SHOWDEFAULT);
        }
      }
    }

    {
      float btnW = 100.0f, btnH = 36.0f;
      float btnX = mainX + 370, btnY = cy;
      bool hBtn = isHovered(mx, my, btnX, btnY, btnW, btnH);
      glDisable(GL_TEXTURE_2D);
      drawThemeButton(btnX, btnY, btnW, btnH, hBtn, false, alpha);
      glEnable(GL_TEXTURE_2D);
      drawTextC(btnX, btnY, btnW, btnH, "Reload",
                           applyAlpha(hBtn ? 0xFFFFFFFF : 0xFFC0C0C5, alpha),
                           0.44f);
      if (clickEvent && hBtn) {
        PluginLoader::reloadPlugins();
        ClickGUIBridge::requestLayoutRefresh();
        s_pluginsDirty = true;
        NotificationManager::getInstance()->add(
            "Plugins", "Plugins reloaded.", NotificationType::Success);
      }
    }

    cy += 46;
    g_guiFont.drawString(cx, cy,
                         "Only add plugins from people you trust.",
                         applyAlpha(0xFFE0B050, alpha), 0.36f);
    cy += 24;
  }

  JNIEnv* env = lc ? lc->getEnv() : nullptr;
  int pluginCount = 0;

  struct PluginInfo {
    std::string name;
    std::string version;
    std::string author;
    bool enabled;
  };
  static std::vector<PluginInfo> s_pluginCache;
  static ULONGLONG s_pluginCacheAt = 0;
  const ULONGLONG nowMs = GetTickCount64();
  const bool refresh = s_pluginsDirty || s_pluginCacheAt == 0 ||
                       nowMs - s_pluginCacheAt > 1000;
  std::vector<PluginInfo> plugins;
  static bool s_debugLogged = false;
  if (env && refresh) {
    if (env->ExceptionCheck()) env->ExceptionClear();

    jclass pmClass = PluginLoader::getPluginManagerClass(env);
    if (!s_debugLogged) {
      Logger::info("[Plugins Tab] getPluginManagerClass returned: %s", pmClass ? "OK" : "NULL");
    }
    if (pmClass) {
      jmethodID getPlugins = Remap::staticMethodID(env, pmClass, "getPlugins", "()Ljava/util/List;");
      if (!s_debugLogged) {
        Logger::info("[Plugins Tab] getPlugins method: %s", getPlugins ? "OK" : "NULL");
      }
      if (getPlugins) {
        jobject list = env->CallStaticObjectMethod(pmClass, getPlugins);
        if (env->ExceptionCheck()) {
          if (!s_debugLogged) Logger::error("[Plugins Tab] Exception calling getPlugins");
          env->ExceptionDescribe();
          env->ExceptionClear();
        }
        if (!s_debugLogged) {
          Logger::info("[Plugins Tab] list object: %s", list ? "OK" : "NULL");
        }
        if (list) {
          jclass listClass = env->GetObjectClass(list);
          jmethodID sizeMethod = env->GetMethodID(listClass, "size", "()I");
          jmethodID getMethod = env->GetMethodID(listClass, "get", "(I)Ljava/lang/Object;");
          pluginCount = env->CallIntMethod(list, sizeMethod);
          if (!s_debugLogged) {
            Logger::info("[Plugins Tab] pluginCount = %d", pluginCount);
          }
          
          for (int i = 0; i < pluginCount; i++) {
            jobject plugin = env->CallObjectMethod(list, getMethod, i);
            if (plugin) {
              jclass pluginCls = env->GetObjectClass(plugin);
              
              jmethodID getNameM = env->GetMethodID(pluginCls, "getName", "()Ljava/lang/String;");
              jmethodID getVersionM = Remap::methodID(env, pluginCls, "getVersion", "()Ljava/lang/String;");
              jmethodID getAuthorM = env->GetMethodID(pluginCls, "getAuthor", "()Ljava/lang/String;");
              jmethodID isEnabledM = Remap::methodID(env, pluginCls, "isEnabled", "()Z");
              
              PluginInfo info;
              
              if (getNameM) {
                jstring jName = (jstring)env->CallObjectMethod(plugin, getNameM);
                if (jName) {
                  const char* c = env->GetStringUTFChars(jName, nullptr);
                  info.name = c ? c : "Unknown";
                  if (c) env->ReleaseStringUTFChars(jName, c);
                  env->DeleteLocalRef(jName);
                }
              } else { info.name = "Unknown"; }

              if (getVersionM) {
                jstring jVer = (jstring)env->CallObjectMethod(plugin, getVersionM);
                if (jVer) {
                  const char* c = env->GetStringUTFChars(jVer, nullptr);
                  info.version = c ? c : "?";
                  if (c) env->ReleaseStringUTFChars(jVer, c);
                  env->DeleteLocalRef(jVer);
                }
              } else { info.version = "?"; }

              if (getAuthorM) {
                jstring jAuth = (jstring)env->CallObjectMethod(plugin, getAuthorM);
                if (jAuth) {
                  const char* c = env->GetStringUTFChars(jAuth, nullptr);
                  info.author = c ? c : "Unknown";
                  if (c) env->ReleaseStringUTFChars(jAuth, c);
                  env->DeleteLocalRef(jAuth);
                }
              } else { info.author = "Unknown"; }

              if (isEnabledM) {
                info.enabled = env->CallBooleanMethod(plugin, isEnabledM);
              } else { info.enabled = false; }
              
              if (env->ExceptionCheck()) env->ExceptionClear();

              plugins.push_back(info);
              env->DeleteLocalRef(pluginCls);
              env->DeleteLocalRef(plugin);
            }
          }
          env->DeleteLocalRef(listClass);
          env->DeleteLocalRef(list);
        }
      }
      env->DeleteLocalRef(pmClass);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    s_debugLogged = true;
    s_pluginCache = plugins;
    s_pluginCacheAt = nowMs;
    s_pluginsDirty = false;
  }
  plugins = s_pluginCache;

  if (isSearching) {
    bool anyMatch = false;
    for (const auto& p : plugins) {
      if (shouldShowInSearch(p.name.c_str(), p.author.c_str())) {
        anyMatch = true;
        break;
      }
    }
    if (!anyMatch) return;

    drawSectionLabel(cx, cy, "Plugins", alpha);
    cy += 28;
  }

  if (plugins.empty()) {
    if (!isSearching) {
      drawSearchText(cx, cy + 10, "No plugins loaded.",
                           applyAlpha(0xFFA0A0A5, alpha), 0.45f);
      drawSearchText(cx, cy + 30,
                           "Drop .jar files into the plugins folder and click Reload.",
                           applyAlpha(0xFF707075, alpha), 0.38f);
      cy += 60;
    }
  } else {
    for (size_t i = 0; i < plugins.size(); i++) {
      auto& p = plugins[i];
      if (isSearching && !shouldShowInSearch(p.name.c_str(), p.author.c_str())) {
        continue;
      }
      float cardH = 80.0f;
      float cardX = mainX + 190;
      float cardW = g_w - 210;
      bool hCard = isHovered(mx, my, cardX, cy - 5, cardW, cardH);

      glDisable(GL_TEXTURE_2D);
      drawThemeCard(cardX, cy - 5, cardW, cardH, hCard, alpha);
      glEnable(GL_TEXTURE_2D);

      glDisable(GL_TEXTURE_2D);
      DWORD iconBg = p.enabled ? 0xFF4A9EFF : 0xFF555560;
      RenderUtils::drawRoundedRect(cx, cy + 14, 42.0f, 42.0f, 10.0f, iconBg,
                                   alpha * 0.85f);
      glEnable(GL_TEXTURE_2D);
      
      std::string initial(1, p.name.empty() ? '?' : (char)toupper(p.name[0]));
      drawTextC(cx, cy + 14, 42.0f, 42.0f, initial,
                applyAlpha(0xFFFFFFFF, alpha), 0.55f);

      float textX = cx + 55;
      drawSearchText(textX, cy + 5, p.name.c_str(),
                           applyAlpha(0xFFFFFFFF, alpha), 0.50f);
      
      std::string meta = "v" + p.version + "  by " + p.author;
      drawSearchText(textX, cy + 24, meta.c_str(),
                           applyAlpha(0xFF8888AA, alpha), 0.38f);
      
      std::string status = p.enabled ? "Enabled" : "Disabled";
      DWORD statusCol = p.enabled ? 0xFF55FF77 : 0xFFFF5555;
      drawSearchText(textX, cy + 42, status.c_str(),
                           applyAlpha(statusCol, alpha), 0.36f);

      float swX = mainX + g_w - 65;
      glDisable(GL_TEXTURE_2D);
      drawSwitch(200 + (int)i, swX, cy + 26, p.enabled, hCard, alpha);
      glEnable(GL_TEXTURE_2D);

      if (clickEvent && isHovered(mx, my, swX - 5, cy + 26 - 5, 55, 30)) {
        bool newEn = !p.enabled;
        p.enabled = newEn;
        if (env) {
          jclass pmCls = PluginLoader::getPluginManagerClass(env);
          if (pmCls) {
            jmethodID getPluginsM = Remap::staticMethodID(env, pmCls, "getPlugins", "()Ljava/util/List;");
            jobject plist = env->CallStaticObjectMethod(pmCls, getPluginsM);
            if (plist) {
              jclass listCls = env->GetObjectClass(plist);
              jmethodID getM = env->GetMethodID(listCls, "get", "(I)Ljava/lang/Object;");
              jobject pluginObj = env->CallObjectMethod(plist, getM, (jint)i);
              if (pluginObj) {
                jclass pCls = env->GetObjectClass(pluginObj);
                jmethodID setEn = Remap::methodID(env, pCls, "setEnabled", "(Z)V");
                if (setEn) {
                  env->CallVoidMethod(pluginObj, setEn, newEn ? JNI_TRUE : JNI_FALSE);
                }
                env->DeleteLocalRef(pCls);
                env->DeleteLocalRef(pluginObj);
              }
              env->DeleteLocalRef(listCls);
              env->DeleteLocalRef(plist);
            }
            env->DeleteLocalRef(pmCls);
          }
          if (env->ExceptionCheck()) env->ExceptionClear();
        }
        s_pluginsDirty = true;
        NotificationManager::getInstance()->add(
            "Plugin",
            newEn ? (p.name + " enabled") : (p.name + " disabled"),
            newEn ? NotificationType::Success : NotificationType::Warning);
      }

      cy += cardH + 10;
    }
  }

  if (!isSearching) {
    static std::vector<std::string> s_problems;
    static ULONGLONG s_problemsAt = 0;
    if (s_pluginsDirty || s_problemsAt == 0 || nowMs - s_problemsAt > 3000) {
      s_problems = readPluginLoadProblems();
      s_problemsAt = nowMs;
    }
    if (!s_problems.empty()) {
      const float cardX = mainX + 190;
      const float cardW = g_w - 210;
      const float lineH = 18.0f;
      const float cardH = 48.0f + lineH * (float)s_problems.size();
      glDisable(GL_TEXTURE_2D);
      drawThemeCard(cardX, cy - 5, cardW, cardH, false, alpha);
      RenderUtils::drawRoundedRect(cardX + 3.0f, cy + 7.0f, 2.5f, cardH - 24.0f, 1.25f,
                                   0xFFF87171, alpha);
      glEnable(GL_TEXTURE_2D);
      g_guiFont.drawString(cx, cy + 4, "Last load had problems",
                           applyAlpha(0xFFF87171, alpha), 0.44f);
      g_guiFont.drawString(cx, cy + 20, "from plugins/plugin_debug.log",
                           applyAlpha(0xFF707078, alpha), 0.34f);
      float ly = cy + 38.0f;
      for (const auto &line : s_problems) {
        g_guiFont.drawString(cx, ly, line, applyAlpha(0xFFC8CBD2, alpha), 0.36f);
        ly += lineH;
      }
      // open the log
      const float bw = 92.0f, bh = 26.0f;
      const float bx = cardX + cardW - bw - 14.0f, by = cy + 2.0f;
      bool hLog = isHovered(mx, my, bx, by, bw, bh);
      glDisable(GL_TEXTURE_2D);
      drawThemeButton(bx, by, bw, bh, hLog, false, alpha);
      glEnable(GL_TEXTURE_2D);
      drawTextC(bx, by, bw, bh, "Open log",
                applyAlpha(hLog ? 0xFFFFFFFF : 0xFFC8CBD2, alpha), 0.38f);
      if (clickEvent && hLog) {
        wchar_t *lad = nullptr;
        if (SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, NULL, &lad) == S_OK) {
          std::wstring logPath = std::wstring(lad) + L"\\OVson\\plugins\\plugin_debug.log";
          CoTaskMemFree(lad);
          ShellExecuteW(NULL, L"open", logPath.c_str(), NULL, NULL, SW_SHOWDEFAULT);
        }
      }
      cy += cardH + 10.0f;
    }
  }

  cy += 10;
  drawSearchText(cx, cy, "Plugin Folder:",
                       applyAlpha(0xFF8888AA, alpha), 0.36f);
  drawSearchText(cx, cy + 16, "%LOCALAPPDATA%\\OVson\\plugins",
                       applyAlpha(0xFF707075, alpha), 0.34f);
  cy += 50;
  if (s_moduleSearch.empty()) {
    renderCustomScripts(ctx, "Plugins");
  }
}

} // namespace Tabs
} // namespace Render
