#include "ShopClicks.h"

#include "../../Config/Config.h"
#include "../../Java.h"
#include "../../Utils/Logger.h"
#include "../../Utils/SafeGuard.h"
#include "../StatsTracker.h"

#include <cctype>
#include <string>

namespace OVson::Bedwars::ShopClicks {
namespace {

int g_standIn = 0;

struct Frame {
  JNIEnv *env;
  bool ok;
  explicit Frame(JNIEnv *e) : env(e), ok(e && e->PushLocalFrame(32) == 0) {
    if (e) clear();
  }
  ~Frame() {
    clear();
    if (ok) env->PopLocalFrame(nullptr);
  }
  void clear() {
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
};

jobject field(JNIEnv *env, jobject obj, const char *name, const char *sig, const char *srg,
              const char *notch, const char *notchSig) {
  jobject r = obj ? lc->GetObjectField(obj, name, sig, srg, notch, notchSig) : nullptr;
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return nullptr;
  }
  return r;
}

jmethodID method(JNIEnv *env, jobject obj, const char *name, const char *sig, const char *srg,
                 const char *notch, const char *notchSig) {
  jmethodID m = obj ? lc->GetMethodID(env->GetObjectClass(obj), name, sig, srg, notch, notchSig) : nullptr;
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return nullptr;
  }
  return m;
}

struct ChestIds {
  jclass cls = nullptr;  // global
  jfieldID lower = nullptr, slot = nullptr;
};

const ChestIds &chestIds(JNIEnv *env, jobject screen) {
  static ChestIds ids;
  jclass cls = env->GetObjectClass(screen);
  if (ids.cls && env->IsSameObject(ids.cls, cls)) return ids;
  if (ids.cls) env->DeleteGlobalRef(ids.cls);
  ids = {};
  ids.cls = (jclass)env->NewGlobalRef(cls);
  ids.lower = lc->GetFieldID(cls, "lowerChestInventory", "Lnet/minecraft/inventory/IInventory;",
                             "field_147015_w", "w", "Log;");
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (ids.lower) {
    ids.slot = lc->GetFieldID(cls, "theSlot", "Lnet/minecraft/inventory/Slot;", "field_147006_u", "u", "Lyg;");
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
  return ids;
}

bool isShopTitle(const std::string &title) {
  std::string t;
  for (size_t i = 0; i < title.size(); ++i) {
    const unsigned char c = (unsigned char)title[i];
    if (c == 0xC2 && i + 2 < title.size() && (unsigned char)title[i + 1] == 0xA7) {
      i += 2;
      continue;
    }
    t += (char)std::tolower(c);
  }
  while (!t.empty() && t.back() == ' ') t.pop_back();
  t.erase(0, t.find_first_not_of(' ') == std::string::npos ? t.size() : t.find_first_not_of(' '));
  static const char *const kShops[] = {"item shop", "quick buy", "blocks", "melee", "armor",
                                       "tools", "ranged", "potions", "utility", "rotating items"};
  for (const char *s : kShops)
    if (t == s) return true;
  return t.find("upgrades") != std::string::npos || t == "queue a trap";
}

int pickBlockButton(JNIEnv *env, jobject mc) {
  jobject settings = field(env, mc, "gameSettings", "Lnet/minecraft/client/settings/GameSettings;",
                           "field_71474_y", "t", "Lavh;");
  jobject key = field(env, settings, "keyBindPickBlock", "Lnet/minecraft/client/settings/KeyBinding;",
                      "field_74322_I", "aj", "Lavb;");
  jmethodID getCode = method(env, key, "getKeyCode", "()I", "func_151463_i", "i", nullptr);
  if (!getCode) return 2;
  const int button = env->CallIntMethod(key, getCode) + 100;
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return 2;
  }
  return button >= 1 && button <= 4 ? button : 0;
}

int standInForClick() {
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  Frame frame(env);
  if (!frame.ok) return 0;
  jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
  if (!mcCls) return 0;
  jobject mc = lc->GetStaticObjectField(mcCls, "theMinecraft", "Lnet/minecraft/client/Minecraft;",
                                        "field_71432_P", "S", "Lave;");
  jobject screen = field(env, mc, "currentScreen", "Lnet/minecraft/client/gui/GuiScreen;",
                         "field_71462_r", "m", "Laxu;");
  if (!screen) return 0;
  const ChestIds &ids = chestIds(env, screen);
  if (!ids.lower || !ids.slot) return 0;
  jobject chest = env->GetObjectField(screen, ids.lower);
  jobject slot = env->GetObjectField(screen, ids.slot);
  if (!chest || !slot) return 0;

  jobject owner = field(env, slot, "inventory", "Lnet/minecraft/inventory/IInventory;", "field_75224_c", "d", "Log;");
  if (!owner || !env->IsSameObject(owner, chest)) return 0;

  jmethodID getName = method(env, chest, "getDisplayName", "()Lnet/minecraft/util/IChatComponent;",
                             "func_145748_c_", "f_", "()Leu;");
  jobject title = getName ? env->CallObjectMethod(chest, getName) : nullptr;
  frame.clear();
  jmethodID getText = method(env, title, "getUnformattedText", "()Ljava/lang/String;", "func_150260_c", "c", nullptr);
  jstring text = getText ? (jstring)env->CallObjectMethod(title, getText) : nullptr;
  frame.clear();
  if (!text) return 0;
  const char *chars = env->GetStringUTFChars(text, nullptr);
  const bool shop = chars && isShopTitle(chars);
  if (chars) env->ReleaseStringUTFChars(text, chars);
  if (!shop) {
    static std::string s_lastTitle;
    const char *other = env->GetStringUTFChars(text, nullptr);
    if (other) {
      if (s_lastTitle != other) {
        s_lastTitle = other;
        Logger::info("[ShopClicks] menu '%s' is not a shop page", other);
      }
      env->ReleaseStringUTFChars(text, other);
    }
    return 0;
  }

  jobject player = field(env, mc, "thePlayer", "Lnet/minecraft/client/entity/EntityPlayerSP;",
                         "field_71439_g", "h", "Lbew;");
  jobject inventory = field(env, player, "inventory", "Lnet/minecraft/entity/player/InventoryPlayer;",
                            "field_71071_by", "bi", "Lwm;");
  jmethodID getHeld = method(env, inventory, "getItemStack", "()Lnet/minecraft/item/ItemStack;",
                             "func_70445_o", "p", "()Lzx;");
  jobject held = getHeld ? env->CallObjectMethod(inventory, getHeld) : nullptr;
  frame.clear();
  if (held) return 0;

  return pickBlockButton(env, mc);
}

void rewrite(UINT &msg, WPARAM &wParam, bool down) {
  const WORD keys = (WORD)(LOWORD(wParam) & ~MK_LBUTTON);
  switch (g_standIn) {
  case 1:
    msg = down ? WM_RBUTTONDOWN : WM_RBUTTONUP;
    wParam = keys | (down ? MK_RBUTTON : 0);
    break;
  case 2:
    msg = down ? WM_MBUTTONDOWN : WM_MBUTTONUP;
    wParam = keys | (down ? MK_MBUTTON : 0);
    break;
  default: {  // side buttons
    const WORD x = g_standIn == 3 ? XBUTTON1 : XBUTTON2;
    const WORD mk = g_standIn == 3 ? MK_XBUTTON1 : MK_XBUTTON2;
    msg = down ? WM_XBUTTONDOWN : WM_XBUTTONUP;
    wParam = MAKEWPARAM(keys | (down ? mk : 0), x);
  }
  }
}

} // namespace

void translate(UINT &msg, WPARAM &wParam) {
  if (msg == WM_LBUTTONUP) {
    if (g_standIn) rewrite(msg, wParam, false);  // the press was rewritten
    g_standIn = 0;
    return;
  }
  if (msg != WM_LBUTTONDOWN && msg != WM_LBUTTONDBLCLK) return;
  g_standIn = 0;
  if (!Config::isSteadyShopClicksEnabled() || (wParam & MK_SHIFT) || !OVson::isInHypixelGame()) return;
  SafeGuard::run("ShopClicks::standInForClick", []() { g_standIn = standInForClick(); });
  if (g_standIn) rewrite(msg, wParam, true);
}

} // namespace OVson::Bedwars::ShopClicks
