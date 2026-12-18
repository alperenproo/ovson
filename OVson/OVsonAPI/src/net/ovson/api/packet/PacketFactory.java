package net.ovson.api.packet;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;

/**
 * Creates client-to-server packets. Send them with
 * {@code PlayerAPI.sendPacket(...)} or {@code PlayerAPI.sendPacketNoEvent(...)}.
 * Every method returns null if the packet could not be built.
 */
public final class PacketFactory {
    private PacketFactory() {}

    private static final String C = "net.minecraft.network.play.client.";

    /** C01: a chat message or command ("/lobby"). Max 100 characters. */
    public static Object createChatPacket(String message) {
        String m = message == null ? "" : (message.length() > 100 ? message.substring(0, 100) : message);
        return Mc.construct(C + "C01PacketChatMessage", "(Ljava/lang/String;)V", m);
    }

    /** C02: action "attack", "interact" or "interact_at" on an entity id. */
    public static Object createUseEntityPacket(int entityId, String action) {
        Object p = Mc.construct(C + "C02PacketUseEntity", "()V");
        if (p == null) return null;
        Object act = Mc.enumConst(C + "C02PacketUseEntity$Action", action == null ? "ATTACK" : action);
        if (act == null) act = Mc.enumConst(C + "C02PacketUseEntity$Action", "ATTACK");
        Mc.set(p, C + "C02PacketUseEntity", "entityId", entityId);
        Mc.set(p, C + "C02PacketUseEntity", "action", act);
        return p;
    }

    /** C03: ground state only. */
    public static Object createPlayerPacket(boolean onGround) {
        return Mc.construct(C + "C03PacketPlayer", "(Z)V", onGround);
    }

    /** C04: position. */
    public static Object createPositionPacket(double x, double y, double z, boolean onGround) {
        return Mc.construct(C + "C03PacketPlayer$C04PacketPlayerPosition", "(DDDZ)V", x, y, z, onGround);
    }

    /** C05: rotation. */
    public static Object createRotationPacket(float yaw, float pitch, boolean onGround) {
        return Mc.construct(C + "C03PacketPlayer$C05PacketPlayerLook", "(FFZ)V", yaw, pitch, onGround);
    }

    /** C06: position + rotation. */
    public static Object createPosRotPacket(double x, double y, double z, float yaw, float pitch, boolean onGround) {
        return Mc.construct(C + "C03PacketPlayer$C06PacketPlayerPosLook", "(DDDFFZ)V", x, y, z, yaw, pitch, onGround);
    }

    /**
     * C07: action 0 start, 1 abort, 2 stop digging, 3 drop all, 4 drop one,
     * 5 release use item. facing 0 down, 1 up, 2 north, 3 south, 4 west, 5 east.
     */
    public static Object createDiggingPacket(int action, int x, int y, int z, int facing) {
        Class<?> cls = Mc.cls(C + "C07PacketPlayerDigging$Action");
        if (cls == null || !cls.isEnum()) return null;
        Object[] actions = cls.getEnumConstants();
        if (action < 0 || action >= actions.length) return null;
        Object face = Mc.callStatic(Game.FACING, "getFront", "(I)Lnet/minecraft/util/EnumFacing;", facing);
        return Mc.construct(C + "C07PacketPlayerDigging",
                "(Lnet/minecraft/network/play/client/C07PacketPlayerDigging$Action;Lnet/minecraft/util/BlockPos;Lnet/minecraft/util/EnumFacing;)V",
                actions[action], Game.blockPos(x, y, z), face);
    }

    /**
     * C08: right click on a block face with the held item (facing as in
     * createDiggingPacket). Use facing 255 with x=y=z=-1 to "use" the held
     * item in the air.
     */
    public static Object createBlockPlacePacket(int x, int y, int z, int facing) {
        Object held = Game.heldMcStack();
        if (facing == 255) {
            return Mc.construct(C + "C08PacketPlayerBlockPlacement", "(Lnet/minecraft/item/ItemStack;)V", held);
        }
        return Mc.construct(C + "C08PacketPlayerBlockPlacement",
                "(Lnet/minecraft/util/BlockPos;ILnet/minecraft/item/ItemStack;FFF)V",
                Game.blockPos(x, y, z), facing, held, 0.5f, 0.5f, 0.5f);
    }

    /** C09: select hotbar slot 0-8 (server side). */
    public static Object createHeldItemPacket(int slot) {
        return Mc.construct(C + "C09PacketHeldItemChange", "(I)V", slot);
    }

    /** C0A: arm swing. */
    public static Object createAnimationPacket() {
        return Mc.construct(C + "C0APacketAnimation", "()V");
    }

    /**
     * C0B: 0 start sneaking, 1 stop sneaking, 2 stop sleeping, 3 start
     * sprinting, 4 stop sprinting, 5 riding jump, 6 open inventory.
     */
    public static Object createEntityActionPacket(int actionId) {
        Class<?> cls = Mc.cls(C + "C0BPacketEntityAction$Action");
        if (cls == null || !cls.isEnum()) return null;
        Object[] actions = cls.getEnumConstants();
        if (actionId < 0 || actionId >= actions.length) return null;
        Object p = Mc.construct(C + "C0BPacketEntityAction", "()V");
        if (p == null) return null;
        Mc.set(p, C + "C0BPacketEntityAction", "entityID", Game.entityId(Game.player()));
        Mc.set(p, C + "C0BPacketEntityAction", "action", actions[actionId]);
        return p;
    }

    /** C0D: close window (0 = your inventory). */
    public static Object createCloseWindowPacket(int windowId) {
        return Mc.construct(C + "C0DPacketCloseWindow", "(I)V", windowId);
    }

    /** C13: your current abilities (flying etc.). */
    public static Object createAbilitiesPacket() {
        Object caps = Mc.get(Game.player(), Game.PLAYER, "capabilities");
        return Mc.construct(C + "C13PacketPlayerAbilities", "(Lnet/minecraft/entity/player/PlayerCapabilities;)V", caps);
    }
}
