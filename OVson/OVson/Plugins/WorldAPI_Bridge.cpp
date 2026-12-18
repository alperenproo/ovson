#include "WorldAPI_Bridge.h"
#include "../Logic/TeamColors.h"
#include "../Java.h"
#include "PluginLoader.h"
#include "../Logic/StatsTracker.internal.h"
#include <map>
#include <vector>

namespace WorldAPIBridge {

    static jobject getMinecraft(JNIEnv* env) {
        jclass mcClass = lc->GetClass("net.minecraft.client.Minecraft");
        if (!mcClass) return nullptr;
        jmethodID getMinecraft = lc->GetStaticMethodID(mcClass, "getMinecraft", "()Lnet/minecraft/client/Minecraft;", "func_71410_x", "A");
        if (!getMinecraft) return nullptr;
        return env->CallStaticObjectMethod(mcClass, getMinecraft);
    }

    static jobject getPlayer(JNIEnv* env) {
        jobject mc = getMinecraft(env);
        if (!mc) return nullptr;
        jclass mcClass = env->GetObjectClass(mc);
        jfieldID playerField = lc->GetFieldID(mcClass, "thePlayer", "Lnet/minecraft/client/entity/EntityPlayerSP;", "field_71439_g", "h");
        env->DeleteLocalRef(mcClass);
        if (!playerField) { env->DeleteLocalRef(mc); return nullptr; }
        jobject player = env->GetObjectField(mc, playerField);
        env->DeleteLocalRef(mc);
        return player;
    }

    static jobject getWorld(JNIEnv* env) {
        jobject mc = getMinecraft(env);
        if (!mc) return nullptr;
        jclass mcClass = env->GetObjectClass(mc);
        jfieldID worldField = lc->GetFieldID(mcClass, "theWorld", "Lnet/minecraft/client/multiplayer/WorldClient;", "field_71441_e", "f");
        env->DeleteLocalRef(mcClass);
        if (!worldField) { env->DeleteLocalRef(mc); return nullptr; }
        jobject world = env->GetObjectField(mc, worldField);
        env->DeleteLocalRef(mc);
        return world;
    }


    jobject JNICALL getTeams(JNIEnv* env, jobject obj) {
        jclass mapClass = env->FindClass("java/util/HashMap");
        if (!mapClass) return nullptr;
        jmethodID mapInit = env->GetMethodID(mapClass, "<init>", "()V");
        jmethodID mapPut = env->GetMethodID(mapClass, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
        jobject resultMap = env->NewObject(mapClass, mapInit);
        env->DeleteLocalRef(mapClass);

        jclass listClass = env->FindClass("java/util/ArrayList");
        if (!listClass) return resultMap;
        jmethodID listInit = env->GetMethodID(listClass, "<init>", "()V");
        jmethodID listAdd = env->GetMethodID(listClass, "add", "(Ljava/lang/Object;)Z");

        std::map<std::string, std::vector<std::string>> teamGroups;
        {
            for (const auto& kv : OVson::teamColors().snapshot()) {
                if (!kv.second.empty() && !kv.first.empty()) {
                    teamGroups[kv.second].push_back(kv.first);
                }
            }
        }

        for (const auto& tg : teamGroups) {
            jstring jTeamName = env->NewStringUTF(tg.first.c_str());
            jobject jPlayerList = env->NewObject(listClass, listInit);
            for (const auto& p : tg.second) {
                jstring jp = env->NewStringUTF(p.c_str());
                env->CallBooleanMethod(jPlayerList, listAdd, jp);
                env->DeleteLocalRef(jp);
            }
            env->CallObjectMethod(resultMap, mapPut, jTeamName, jPlayerList);
            env->DeleteLocalRef(jTeamName);
            env->DeleteLocalRef(jPlayerList);
        }
        env->DeleteLocalRef(listClass);
        if (env->ExceptionCheck()) env->ExceptionClear();
        return resultMap;
    }

    jobject JNICALL getScoreboardLines(JNIEnv* env, jobject obj) {
        jclass arrayListClass = env->FindClass("java/util/ArrayList");
        if (!arrayListClass) return nullptr;
        jmethodID init = env->GetMethodID(arrayListClass, "<init>", "()V");
        jmethodID addM = env->GetMethodID(arrayListClass, "add", "(Ljava/lang/Object;)Z");
        jobject list = env->NewObject(arrayListClass, init);
        env->DeleteLocalRef(arrayListClass);

        jobject world = getWorld(env);
        if (!world) return list;

        jclass worldCls = env->GetObjectClass(world);
        jmethodID m_getSb = lc->GetMethodID(worldCls, "getScoreboard", "()Lnet/minecraft/scoreboard/Scoreboard;", "func_96441_U", "Z", "()Lauo;");
        if (!m_getSb) m_getSb = lc->FindMethodBySignature(worldCls, "()Lnet/minecraft/scoreboard/Scoreboard;");
        if (!m_getSb) m_getSb = lc->FindMethodBySignature(worldCls, "()Lauo;");
        if (!m_getSb) {
            env->DeleteLocalRef(worldCls);
            env->DeleteLocalRef(world);
            return list;
        }

        jobject sb = env->CallObjectMethod(world, m_getSb);
        env->DeleteLocalRef(worldCls);
        env->DeleteLocalRef(world);
        if (!sb) return list;

        jclass sbCls = lc->GetClass("net.minecraft.scoreboard.Scoreboard");
        if (!sbCls) {
            env->DeleteLocalRef(sb);
            return list;
        }

        jmethodID getObjSlot = lc->GetMethodID(sbCls, "getObjectiveInDisplaySlot", "(I)Lnet/minecraft/scoreboard/ScoreObjective;", "func_96539_a", "a", "(I)Lauk;");
        if (!getObjSlot) getObjSlot = lc->FindMethodBySignature(sbCls, "(I)Lnet/minecraft/scoreboard/ScoreObjective;");
        if (!getObjSlot) getObjSlot = lc->FindMethodBySignature(sbCls, "(I)Lauk;");

        jobject objScore = getObjSlot ? env->CallObjectMethod(sb, getObjSlot, 1) : nullptr;
        if (!objScore) {
            env->DeleteLocalRef(sb);
            return list;
        }

        jmethodID getScores = lc->GetMethodID(sbCls, "getSortedScores", "(Lnet/minecraft/scoreboard/ScoreObjective;)Ljava/util/Collection;", "func_96534_i", "i", "(Lauk;)Ljava/util/Collection;");
        if (!getScores) getScores = lc->FindMethodBySignature(sbCls, "(Lnet/minecraft/scoreboard/ScoreObjective;)Ljava/util/Collection;");
        if (!getScores) getScores = lc->FindMethodBySignature(sbCls, "(Lauk;)Ljava/util/Collection;");

        jobject collection = getScores ? env->CallObjectMethod(sb, getScores, objScore) : nullptr;
        env->DeleteLocalRef(objScore);
        if (!collection) {
            env->DeleteLocalRef(sb);
            return list;
        }

        jclass collCls = env->GetObjectClass(collection);
        jmethodID toArrayM = env->GetMethodID(collCls, "toArray", "()[Ljava/lang/Object;");
        jobjectArray arr = toArrayM ? (jobjectArray)env->CallObjectMethod(collection, toArrayM) : nullptr;
        env->DeleteLocalRef(collCls);
        env->DeleteLocalRef(collection);

        if (arr) {
            int len = env->GetArrayLength(arr);
            jclass scoreCls = lc->GetClass("net.minecraft.scoreboard.Score");
            jmethodID getPlayerNameM = scoreCls ? lc->GetMethodID(scoreCls, "getPlayerName", "()Ljava/lang/String;", "func_96653_e", "e") : nullptr;
            
            jclass teamCls = lc->GetClass("net.minecraft.scoreboard.ScorePlayerTeam");
            jmethodID getPlayersTeamM = lc->GetMethodID(sbCls, "getPlayersTeam", "(Ljava/lang/String;)Lnet/minecraft/scoreboard/ScorePlayerTeam;", "func_96509_i", "h", "(Ljava/lang/String;)Laul;");
            jmethodID formatNameM = teamCls ? lc->GetStaticMethodID(teamCls, "formatPlayerName", "(Lnet/minecraft/scoreboard/Team;Ljava/lang/String;)Ljava/lang/String;", "func_96667_a", "a", "(Lauq;Ljava/lang/String;)Ljava/lang/String;") : nullptr;

            for (int i = 0; i < len; i++) {
                jobject scoreItem = env->GetObjectArrayElement(arr, i);
                if (scoreItem) {
                    if (getPlayerNameM) {
                        jstring jpn = (jstring)env->CallObjectMethod(scoreItem, getPlayerNameM);
                        if (jpn) {
                            jobject teamObj = (getPlayersTeamM) ? env->CallObjectMethod(sb, getPlayersTeamM, jpn) : nullptr;
                            jstring formatted = nullptr;
                            if (formatNameM && teamObj) {
                                formatted = (jstring)env->CallStaticObjectMethod(teamCls, formatNameM, teamObj, jpn);
                            }
                            if (!formatted) formatted = jpn;
                            env->CallBooleanMethod(list, addM, formatted);
                            if (formatted != jpn) env->DeleteLocalRef(formatted);
                            if (teamObj) env->DeleteLocalRef(teamObj);
                            env->DeleteLocalRef(jpn);
                        }
                    }
                    env->DeleteLocalRef(scoreItem);
                }
            }
            env->DeleteLocalRef(arr);
        }

        env->DeleteLocalRef(sb);
        if (env->ExceptionCheck()) env->ExceptionClear();
        return list;
    }


    static JNINativeMethod methods[] = {
        {(char*)"getTeams", (char*)"()Ljava/util/Map;", (void*)getTeams},
        {(char*)"getScoreboardLines", (char*)"()Ljava/util/List;", (void*)getScoreboardLines},
    };

    void registerNatives(JNIEnv* env, jclass cls) {
        PluginLoader::registerNativesSafe(env, cls, methods, (int)(sizeof(methods) / sizeof(methods[0])), "WorldAPI");
    }
}
