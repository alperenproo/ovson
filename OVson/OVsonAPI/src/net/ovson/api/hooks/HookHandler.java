package net.ovson.api.hooks;

/** Runs before or after a hooked method, on the thread that called the method. */
public interface HookHandler {
    void onCall(HookCall call) throws Throwable;
}
