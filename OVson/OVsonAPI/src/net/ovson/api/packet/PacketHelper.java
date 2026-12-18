package net.ovson.api.packet;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;
import net.ovson.api.internal.PacketNames;

import java.lang.reflect.Field;

/**
 * Reads (and edits) packets from packet events. Getters return 0 / "" /
 * false when the packet is not of the expected kind.
 */
public final class PacketHelper {
    private PacketHelper() {}

    private static final String C03 = "net.minecraft.network.play.client.C03PacketPlayer";
    private static final String S12 = "net.minecraft.network.play.server.S12PacketEntityVelocity";
    private static final String S08 = "net.minecraft.network.play.server.S08PacketPlayerPosLook";
    private static final String C01 = "net.minecraft.network.play.client.C01PacketChatMessage";
    private static final String S02 = "net.minecraft.network.play.server.S02PacketChat";

    /** Readable name, e.g. "C03PacketPlayer$C06PacketPlayerPosLook" or "S02PacketChat". */
    public static String getPacketType(Object packet) {
        return PacketNames.name(packet);
    }

    // ---- C03 family (your movement packets) ----
    public static double getPacketX(Object packet) { return Mc.isInstance(C03, packet) ? Mc.getDouble(packet, C03, "x") : 0; }
    public static double getPacketY(Object packet) { return Mc.isInstance(C03, packet) ? Mc.getDouble(packet, C03, "y") : 0; }
    public static double getPacketZ(Object packet) { return Mc.isInstance(C03, packet) ? Mc.getDouble(packet, C03, "z") : 0; }
    public static float getPacketYaw(Object packet) { return Mc.isInstance(C03, packet) ? Mc.getFloat(packet, C03, "yaw") : 0; }
    public static float getPacketPitch(Object packet) { return Mc.isInstance(C03, packet) ? Mc.getFloat(packet, C03, "pitch") : 0; }
    public static boolean getPacketOnGround(Object packet) { return Mc.isInstance(C03, packet) && Mc.getBool(packet, C03, "onGround"); }

    // ---- S12 velocity (knockback) ----
    public static int getVelocityEntityId(Object packet) { return Mc.isInstance(S12, packet) ? Mc.getInt(packet, S12, "entityID") : -1; }
    /** Blocks per tick (the packet stores value * 8000). */
    public static double getVelocityX(Object packet) { return Mc.isInstance(S12, packet) ? Mc.getInt(packet, S12, "motionX") / 8000.0 : 0; }
    public static double getVelocityY(Object packet) { return Mc.isInstance(S12, packet) ? Mc.getInt(packet, S12, "motionY") / 8000.0 : 0; }
    public static double getVelocityZ(Object packet) { return Mc.isInstance(S12, packet) ? Mc.getInt(packet, S12, "motionZ") / 8000.0 : 0; }

    // ---- S08 teleport / setback ----
    public static double getPosLookX(Object packet) { return Mc.isInstance(S08, packet) ? Mc.getDouble(packet, S08, "x") : 0; }
    public static double getPosLookY(Object packet) { return Mc.isInstance(S08, packet) ? Mc.getDouble(packet, S08, "y") : 0; }
    public static double getPosLookZ(Object packet) { return Mc.isInstance(S08, packet) ? Mc.getDouble(packet, S08, "z") : 0; }
    public static float getPosLookYaw(Object packet) { return Mc.isInstance(S08, packet) ? Mc.getFloat(packet, S08, "yaw") : 0; }
    public static float getPosLookPitch(Object packet) { return Mc.isInstance(S08, packet) ? Mc.getFloat(packet, S08, "pitch") : 0; }

    // ---- chat ----
    /** Text of a C01 (sent) or S02 (received, unformatted) chat packet. */
    public static String getChatMessage(Object packet) {
        if (Mc.isInstance(C01, packet)) {
            Object m = Mc.get(packet, C01, "message");
            return m == null ? "" : m.toString();
        }
        if (Mc.isInstance(S02, packet)) return Game.chatText(Mc.get(packet, S02, "chatComponent"), false);
        return "";
    }

    /** S02 position: 0 chat, 1 system, 2 action bar. -1 for other packets. */
    public static int getChatType(Object packet) {
        return Mc.isInstance(S02, packet) ? Mc.getInt(packet, S02, "type") : -1;
    }

    // ---- generic ----

    private static Field findField(Object packet, String fieldName) {
        if (packet == null || fieldName == null) return null;
        for (Class<?> c = packet.getClass(); c != null && c != Object.class; c = c.getSuperclass()) {
            String mcp = PacketNames.mcpClassName(c);
            if (mcp != null) {
                Field f = Mc.field(mcp, fieldName);  // MCP name -> runtime name
                if (f != null) return f;
            }
            try {
                Field f = c.getDeclaredField(fieldName);  // raw runtime name
                f.setAccessible(true);
                return f;
            } catch (Throwable ignored) {}
        }
        return null;
    }

    /**
     * Any packet field by its MCP name (e.g. "entityId", "chatComponent") or
     * runtime name. Returns null if not found.
     */
    public static Object getPacketField(Object packet, String fieldName) {
        Field f = findField(packet, fieldName);
        try {
            return f == null ? null : f.get(packet);
        } catch (Throwable t) {
            return null;
        }
    }

    /** Sets a packet field (number types are converted automatically). */
    public static void setPacketField(Object packet, String fieldName, Object value) {
        Field f = findField(packet, fieldName);
        if (f == null) return;
        try {
            Class<?> t = f.getType();
            if (value instanceof Number) {
                Number n = (Number) value;
                if (t == int.class) value = n.intValue();
                else if (t == double.class) value = n.doubleValue();
                else if (t == float.class) value = n.floatValue();
                else if (t == long.class) value = n.longValue();
                else if (t == short.class) value = n.shortValue();
                else if (t == byte.class) value = n.byteValue();
            }
            f.set(packet, value);
        } catch (Throwable t) {
            Mc.debug("setPacketField " + fieldName + " failed: " + t);
        }
    }
}
