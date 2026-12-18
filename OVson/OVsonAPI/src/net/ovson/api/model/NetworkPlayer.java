package net.ovson.api.model;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;

/** A player in the tab list (may be far away / not a loaded entity). */
public class NetworkPlayer {
    private static final String INFO = "net.minecraft.client.network.NetworkPlayerInfo";
    private final Object networkPlayerInfo;

    public NetworkPlayer(Object networkPlayerInfo) {
        this.networkPlayerInfo = networkPlayerInfo;
    }

    private Object profile() {
        return Mc.call(networkPlayerInfo, INFO, "getGameProfile", "()Lcom/mojang/authlib/GameProfile;");
    }

    private static Object profileCall(Object profile, String method) {
        if (profile == null) return null;
        try {
            return profile.getClass().getMethod(method).invoke(profile);
        } catch (Throwable t) {
            return null;
        }
    }

    public String getName() {
        Object n = profileCall(profile(), "getName");
        return n == null ? "" : n.toString();
    }

    /** Tab-list name with colour codes (falls back to the plain name). */
    public String getDisplayName() {
        Object c = Mc.call(networkPlayerInfo, INFO, "getDisplayName", "()Lnet/minecraft/util/IChatComponent;");
        return c == null ? getName() : Game.chatText(c, true);
    }

    public int getPing() {
        return Mc.getInt0(Mc.call(networkPlayerInfo, INFO, "getResponseTime", "()I"));
    }

    public String getUUID() {
        Object id = profileCall(profile(), "getId");
        return id == null ? "" : id.toString();
    }

    /** Skin texture location (e.g. "minecraft:skins/abc123..."). */
    public String getSkinUrl() {
        Object rl = Mc.call(networkPlayerInfo, INFO, "getLocationSkin", "()Lnet/minecraft/util/ResourceLocation;");
        return rl == null ? "" : rl.toString();
    }

    @Override
    public String toString() {
        return "NetworkPlayer{" + getName() + "}";
    }
}
