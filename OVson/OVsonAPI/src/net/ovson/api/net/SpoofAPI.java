package net.ovson.api.net;

import net.ovson.api.internal.PacketHook;

/**
 * Fake lag: holds your outgoing packets for a while before sending them.
 * Packets keep their order. 0 turns it off; packets already held still go
 * out at their scheduled time. Keep it short: the server kicks you when
 * keep-alive answers are too late.
 */
public class SpoofAPI {
    /** Delay every outgoing packet by this many milliseconds (0 = off, max 5000). */
    public static void setFakeLag(int durationMs) {
        PacketHook.setFakeLag(durationMs);
    }

    /** Current fake lag in milliseconds (0 = off). */
    public static int getFakeLag() {
        return PacketHook.getFakeLag();
    }

    /** Packets currently being held back. */
    public static int getChokedPacketsCount() {
        return PacketHook.chokedCount();
    }
}
