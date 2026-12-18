#pragma once
#include "../Java.h"

namespace FocusFix {
    struct FocusIds {
        bool resolved = false;
        jclass mcCls = nullptr;
        jfieldID f_mc = nullptr;
        jfieldID f_player = nullptr;
        jfieldID f_world = nullptr;
        jfieldID f_focus = nullptr;
        jfieldID f_leftClick = nullptr;
        jfieldID f_rightClick = nullptr;
    };

    inline FocusIds &focusIds(JNIEnv *env) {
        static FocusIds ids;
        if (ids.resolved) return ids;

        jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
        if (!mcCls) return ids;  // retry next call
        ids.mcCls = mcCls;

        auto staticField = [&](const char *a, const char *b, const char *c,
                               const char *sigA, const char *sigC) -> jfieldID {
            jfieldID f = env->GetStaticFieldID(mcCls, a, sigA);
            if (!f) { if (env->ExceptionCheck()) env->ExceptionClear(); f = env->GetStaticFieldID(mcCls, b, sigA); }
            if (!f) { if (env->ExceptionCheck()) env->ExceptionClear(); f = env->GetStaticFieldID(mcCls, c, sigC); }
            if (!f && env->ExceptionCheck()) env->ExceptionClear();
            return f;
        };
        auto field = [&](const char *a, const char *b, const char *c,
                         const char *sig) -> jfieldID {
            jfieldID f = env->GetFieldID(mcCls, a, sig);
            if (!f) { if (env->ExceptionCheck()) env->ExceptionClear(); f = env->GetFieldID(mcCls, b, sig); }
            if (!f) { if (env->ExceptionCheck()) env->ExceptionClear(); f = env->GetFieldID(mcCls, c, sig); }
            if (!f && env->ExceptionCheck()) env->ExceptionClear();
            return f;
        };

        ids.f_mc = lc->GetStaticFieldID(mcCls, "theMinecraft", "Lnet/minecraft/client/Minecraft;",
                                        "field_71432_P", "S", "Lave;");
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (!ids.f_mc)
            ids.f_mc = staticField("theMinecraft", "field_71432_P", "S",
                                   "Lnet/minecraft/client/Minecraft;", "Lave;");
        ids.f_player = lc->GetFieldID(mcCls, "thePlayer", "Lnet/minecraft/client/entity/EntityPlayerSP;", "field_71439_g", "h");
        if (env->ExceptionCheck()) env->ExceptionClear();
        ids.f_world = lc->GetFieldID(mcCls, "theWorld", "Lnet/minecraft/client/multiplayer/WorldClient;", "field_71441_e", "f");
        if (env->ExceptionCheck()) env->ExceptionClear();
        auto named = [&](const char *mcp, const char *srg, const char *notch, const char *sig) -> jfieldID {
            jfieldID f = lc->GetFieldID(mcCls, mcp, sig, srg, notch);
            if (env->ExceptionCheck()) env->ExceptionClear();
            return f ? f : field(mcp, srg, notch, sig);
        };
        ids.f_focus = named("inGameHasFocus", "field_71415_G", "w", "Z");
        ids.f_leftClick = named("leftClickCounter", "field_71429_W", "ag", "I");
        ids.f_rightClick = named("rightClickDelayTimer", "field_71467_ac", "ap", "I");
        ids.resolved = (ids.f_mc != nullptr);
        return ids;
    }

    static void setIngameFocus(bool focus) {
        JNIEnv* env = lc->getEnv();
        if (!env) return;

        FocusIds &ids = focusIds(env);
        if (!ids.resolved) return;

        jobject mc = env->GetStaticObjectField(ids.mcCls, ids.f_mc);
        if (!mc) return;

        if (focus) {
            jobject player = ids.f_player ? env->GetObjectField(mc, ids.f_player) : nullptr;
            if (env->ExceptionCheck()) env->ExceptionClear();
            if (!player) {
                env->DeleteLocalRef(mc);
                return;
            }
            env->DeleteLocalRef(player);

            jobject world = ids.f_world ? env->GetObjectField(mc, ids.f_world) : nullptr;
            if (env->ExceptionCheck()) env->ExceptionClear();
            if (!world) {
                env->DeleteLocalRef(mc);
                return;
            }
            env->DeleteLocalRef(world);
        }

        if (ids.f_focus)
            env->SetBooleanField(mc, ids.f_focus, focus);

        const int clickDelay = focus ? 0 : 10000;
        if (ids.f_leftClick) env->SetIntField(mc, ids.f_leftClick, clickDelay);
        if (ids.f_rightClick) env->SetIntField(mc, ids.f_rightClick, clickDelay);

        env->DeleteLocalRef(mc);
    }
}
