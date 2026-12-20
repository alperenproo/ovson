#pragma once
#include <jni.h>
#include <string>

namespace EventDispatcher {
    void initialize();
    void shutdown();

    void runFrame();

    bool postChatReceivedEvent(const std::string& message, std::string& json);
    void postKeyEvent(const std::string& name, int code, bool pressed, bool inGui);
    bool postKeyPressEvent(wchar_t character, int keyCode);
    bool postMouseEvent(int button, bool pressed, int x, int y, int scroll);
    void postAnticheatFlagEvent(const std::string& playerName);
}
