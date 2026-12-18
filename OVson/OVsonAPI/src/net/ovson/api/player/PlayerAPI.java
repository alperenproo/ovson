package net.ovson.api.player;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;
import net.ovson.api.internal.PacketHook;
import net.ovson.api.model.*;

import java.util.ArrayList;
import java.util.List;

/**
 * Your own player. Methods that change the game (attack, place, click,
 * timer, ...) run on the client thread; when called from another thread
 * (e.g. a packet event) they are queued for the next frame.
 */
public final class PlayerAPI {
    private PlayerAPI() {}

    private static Object p() { return Game.player(); }
    private static double d(String f) { return Mc.getDouble(p(), Game.ENTITY, f); }

    // ---------------------------------------------------------------- basics

    public static double getX() { return d("posX"); }
    public static double getY() { return d("posY"); }
    public static double getZ() { return d("posZ"); }

    public static float getHealth() {
        return Mc.getFloat0(Mc.call(p(), Game.LIVING, "getHealth", "()F"));
    }

    public static void setMotion(double x, double y, double z) {
        Object pl = p();
        Mc.set(pl, Game.ENTITY, "motionX", x);
        Mc.set(pl, Game.ENTITY, "motionY", y);
        Mc.set(pl, Game.ENTITY, "motionZ", z);
    }

    public static void swingItem() {
        Object pl = p();
        Game.runOnMain(() -> Mc.call(pl, Game.LIVING, "swingItem", "()V"));
    }

    public static boolean onGround() { return Mc.getBool(p(), Game.ENTITY, "onGround"); }

    public static Vec3 getMotion() { return new Vec3(d("motionX"), d("motionY"), d("motionZ")); }

    /**
     * Sets horizontal speed (blocks/tick) in the direction you are walking
     * (keys + yaw). Does nothing while not moving.
     */
    public static void setSpeed(double speed) {
        Object pl = p();
        if (pl == null || !isMoving()) return;
        double dir = Math.toRadians(moveDirection());
        Mc.set(pl, Game.ENTITY, "motionX", -Math.sin(dir) * speed);
        Mc.set(pl, Game.ENTITY, "motionZ", Math.cos(dir) * speed);
    }

    /** Multiplies horizontal motion. */
    public static void multiplyMotion(double multiplier) {
        Object pl = p();
        Mc.set(pl, Game.ENTITY, "motionX", d("motionX") * multiplier);
        Mc.set(pl, Game.ENTITY, "motionZ", d("motionZ") * multiplier);
    }

    /** Yaw of the walking direction from the current input. */
    private static float moveDirection() {
        float yaw = getYaw();
        float forward = getForward();
        float strafe = getStrafe();
        if (forward < 0) yaw += 180f;
        float f = forward < 0 ? -0.5f : (forward > 0 ? 0.5f : 1f);
        if (strafe > 0) yaw -= 90f * f;
        if (strafe < 0) yaw += 90f * f;
        return yaw;
    }

    // ---------------------------------------------------------------- input

    /** Forward input of the last tick (-1..1). */
    public static float getForward() { return Mc.getFloat(Game.movementInput(), Game.MOVEMENT_INPUT, "moveForward"); }

    /** Overrides the forward input until the next tick reads the keys. */
    public static void setForward(float forward) { Mc.set(Game.movementInput(), Game.MOVEMENT_INPUT, "moveForward", forward); }

    public static float getStrafe() { return Mc.getFloat(Game.movementInput(), Game.MOVEMENT_INPUT, "moveStrafe"); }

    public static void setStrafe(float strafe) { Mc.set(Game.movementInput(), Game.MOVEMENT_INPUT, "moveStrafe", strafe); }

    public static boolean isMoving() { return getForward() != 0f || getStrafe() != 0f; }

    public static boolean isDiagonal() { return getForward() != 0f && getStrafe() != 0f; }

    public static void jump() {
        Object pl = p();
        Game.runOnMain(() -> Mc.call(pl, Game.LIVING, "jump", "()V"));
    }

    /** Holds/releases the jump key (like pressing it). */
    public static void setJumping(boolean jumping) { setKey("keyBindJump", jumping); }

    public static boolean isJumping() { return Mc.getBool(Game.movementInput(), Game.MOVEMENT_INPUT, "jump"); }

    /** Holds/releases the sneak key (like pressing it). */
    public static void setSneaking(boolean sneaking) { setKey("keyBindSneak", sneaking); }

    public static boolean isSneaking() { return Mc.getBool0(Mc.call(p(), Game.ENTITY, "isSneaking", "()Z")); }

    public static void setSprinting(boolean sprinting) {
        Object pl = p();
        Game.runOnMain(() -> Mc.call(pl, Game.ENTITY, "setSprinting", "(Z)V", sprinting));
    }

    public static boolean isSprinting() { return Mc.getBool0(Mc.call(p(), Game.ENTITY, "isSprinting", "()Z")); }

    private static void setKey(String bindField, boolean down) {
        Object kb = Mc.get(Game.settings(), Game.GAME_SETTINGS, bindField);
        Mc.set(kb, Game.KEY_BINDING, "pressed", down);
    }

    // ------------------------------------------------------------- rotation

    public static float getYaw() { return Mc.getFloat(p(), Game.ENTITY, "rotationYaw"); }
    public static float getPitch() { return Mc.getFloat(p(), Game.ENTITY, "rotationPitch"); }
    public static void setYaw(float yaw) { Mc.set(p(), Game.ENTITY, "rotationYaw", yaw); }
    public static void setPitch(float pitch) { Mc.set(p(), Game.ENTITY, "rotationPitch", Math.max(-90f, Math.min(90f, pitch))); }

    public static void setRotations(float yaw, float pitch) {
        setYaw(yaw);
        setPitch(pitch);
    }

    /** Yaw the server last received from you. */
    public static float getServerYaw() { return Mc.getFloat(p(), Game.PLAYER_SP, "lastReportedYaw"); }

    public static float getServerPitch() { return Mc.getFloat(p(), Game.PLAYER_SP, "lastReportedPitch"); }

    /** {yaw, pitch} from your eyes to the entity's body centre. */
    public static float[] getRotationsToEntity(Entity entity) {
        Object pl = p();
        Object other = Game.toMc(entity);
        if (pl == null || other == null) return new float[]{getYaw(), getPitch()};
        return Game.rotations(Game.eyes(pl), Game.boxCenter(other));
    }

    public static float[] getRotationsToBlock(Vec3 vec) {
        Object pl = p();
        if (pl == null || vec == null) return new float[]{getYaw(), getPitch()};
        return Game.rotations(Game.eyes(pl), vec);
    }

    // -------------------------------------------------------------- raycast

    public static RaycastResult raycastBlock(double distance) {
        return raycastBlock(distance, getYaw(), getPitch());
    }

    /** First block hit along the given look direction, or null. */
    public static RaycastResult raycastBlock(double distance, float yaw, float pitch) {
        Object pl = p();
        if (pl == null) return null;
        Vec3 eyes = Game.eyes(pl);
        Vec3 end = eyes.add(Vec3.fromYawPitch(yaw, pitch).multiply(distance));
        Object hit = Mc.call(Game.world(), Game.WORLD, "rayTraceBlocks",
                "(Lnet/minecraft/util/Vec3;Lnet/minecraft/util/Vec3;ZZZ)Lnet/minecraft/util/MovingObjectPosition;",
                // last flag false: with nothing hit there is no result (true
                // would return a miss at the end of the ray, as if a block)
                Game.mcVec(eyes), Game.mcVec(end), false, false, false);
        if (hit == null) return null;
        Vec3 hv = Game.fromMcVec(Mc.get(hit, Game.MOP, "hitVec"));
        Vec3 bp = Game.fromBlockPos(Mc.call(hit, Game.MOP, "getBlockPos", "()Lnet/minecraft/util/BlockPos;"));
        if (hv == null || bp == null) return null;
        String side = Game.facingName(Mc.get(hit, Game.MOP, "sideHit"));
        return new RaycastResult(bp, hv.subtract(bp), side, null, eyes.distanceTo(hv));
    }

    public static RaycastResult raycastEntity(double distance) {
        return raycastEntity(distance, getYaw(), getPitch());
    }

    /** Closest entity hit along the look direction (blocks in the way stop it), or null. */
    public static RaycastResult raycastEntity(double distance, float yaw, float pitch) {
        Object pl = p();
        if (pl == null) return null;
        Vec3 eyes = Game.eyes(pl);
        Vec3 dir = Vec3.fromYawPitch(yaw, pitch);
        RaycastResult block = raycastBlock(distance, yaw, pitch);
        double limit = block != null ? block.distance : distance;
        Vec3 end = eyes.add(dir.multiply(limit));
        Object mcEyes = Game.mcVec(eyes);
        Object mcEnd = Game.mcVec(end);
        int selfId = Game.entityId(pl);
        RaycastResult best = null;
        for (Object e : Game.loadedEntities()) {
            if (Game.entityId(e) == selfId) continue;
            if (!Mc.getBool0(Mc.call(e, Game.ENTITY, "canBeCollidedWith", "()Z"))) continue;
            Object bb = Mc.call(e, Game.ENTITY, "getEntityBoundingBox", "()Lnet/minecraft/util/AxisAlignedBB;");
            float border = Mc.getFloat0(Mc.call(e, Game.ENTITY, "getCollisionBorderSize", "()F"));
            bb = Mc.call(bb, Game.AABB, "expand", "(DDD)Lnet/minecraft/util/AxisAlignedBB;",
                    (double) border, (double) border, (double) border);
            if (bb == null) continue;
            double dist;
            Vec3 hitPos;
            if (Mc.getBool0(Mc.call(bb, Game.AABB, "isVecInside", "(Lnet/minecraft/util/Vec3;)Z", mcEyes))) {
                dist = 0;
                hitPos = eyes;
            } else {
                Object hit = Mc.call(bb, Game.AABB, "calculateIntercept",
                        "(Lnet/minecraft/util/Vec3;Lnet/minecraft/util/Vec3;)Lnet/minecraft/util/MovingObjectPosition;",
                        mcEyes, mcEnd);
                if (hit == null) continue;
                hitPos = Game.fromMcVec(Mc.get(hit, Game.MOP, "hitVec"));
                if (hitPos == null) continue;
                dist = eyes.distanceTo(hitPos);
            }
            if (dist <= limit && (best == null || dist < best.distance)) {
                Vec3 epos = Game.position(e);
                best = new RaycastResult(hitPos, hitPos.subtract(epos), "none", Game.toApi(e), dist);
            }
        }
        return best;
    }

    // ---------------------------------------------------------------- combat

    /** Swings and attacks the entity, exactly like a left click on it. */
    public static void attack(Entity entity) {
        Object target = Game.toMc(entity);
        if (target == null) return;
        Game.runOnMain(() -> {
            Object pl = p();
            Mc.call(pl, Game.LIVING, "swingItem", "()V");
            Mc.call(Game.controller(), Game.CONTROLLER, "attackEntity",
                    "(Lnet/minecraft/entity/player/EntityPlayer;Lnet/minecraft/entity/Entity;)V", pl, target);
        });
    }

    /** Clears the vanilla left-click cooldown (so the next click registers). */
    public static void swingReset() {
        Mc.set(Game.mc(), Game.MINECRAFT, "leftClickCounter", 0);
    }

    // -------------------------------------------------------------- blocks

    /** Whether a block of the given id ("stone", "minecraft:wool"...) can be placed at pos. */
    public static boolean canPlaceBlock(Vec3 pos, String block) {
        if (pos == null) return false;
        Object b = Mc.callStatic(Game.BLOCK, "getBlockFromName",
                "(Ljava/lang/String;)Lnet/minecraft/block/Block;", block == null ? "stone" : block);
        if (b == null) return false;
        return Mc.getBool0(Mc.call(b, Game.BLOCK, "canPlaceBlockAt",
                "(Lnet/minecraft/world/World;Lnet/minecraft/util/BlockPos;)Z", Game.world(), Game.blockPos(pos)));
    }

    /**
     * Right-clicks the face {@code side} ("up", "north", ...) of the block at
     * {@code pos} with the held item (places a block when holding one).
     * {@code hitVec} is the exact clicked point; null = centre of the face.
     */
    public static void placeBlock(Vec3 pos, String side, Vec3 hitVec) {
        if (pos == null) return;
        Object facing = Game.facing(side);
        if (facing == null) facing = Game.facing("up");
        final Object face = facing;
        Vec3 hit = hitVec;
        if (hit == null) {
            Vec3 c = pos.floor().add(0.5, 0.5, 0.5);
            String n = Game.facingName(face);
            double ox = n.equals("east") ? 0.5 : n.equals("west") ? -0.5 : 0;
            double oy = n.equals("up") ? 0.5 : n.equals("down") ? -0.5 : 0;
            double oz = n.equals("south") ? 0.5 : n.equals("north") ? -0.5 : 0;
            hit = c.add(ox, oy, oz);
        }
        final Vec3 h = hit;
        Game.runOnMain(() -> {
            Object pl = p();
            Object ok = Mc.call(Game.controller(), Game.CONTROLLER, "onPlayerRightClick",
                    "(Lnet/minecraft/client/entity/EntityPlayerSP;Lnet/minecraft/client/multiplayer/WorldClient;Lnet/minecraft/item/ItemStack;Lnet/minecraft/util/BlockPos;Lnet/minecraft/util/EnumFacing;Lnet/minecraft/util/Vec3;)Z",
                    pl, Game.world(), Game.heldMcStack(), Game.blockPos(pos), face, Game.mcVec(h));
            if (Mc.getBool0(ok)) Mc.call(pl, Game.LIVING, "swingItem", "()V");
        });
    }

    /**
     * Block action at pos: "start" (start breaking / left click),
     * "stop" (finish breaking), "abort" (cancel breaking).
     */
    public static void clickBlock(Vec3 pos, String action) {
        if (pos == null) return;
        String a = action == null ? "start" : action.trim().toLowerCase(java.util.Locale.ROOT);
        Game.runOnMain(() -> {
            Object bp = Game.blockPos(pos);
            Object up = Game.facing("up");
            if (a.equals("start") || a.equals("click")) {
                Mc.call(Game.controller(), Game.CONTROLLER, "clickBlock",
                        "(Lnet/minecraft/util/BlockPos;Lnet/minecraft/util/EnumFacing;)Z", bp, up);
                Mc.call(p(), Game.LIVING, "swingItem", "()V");
            } else {
                String status = a.equals("stop") ? "STOP_DESTROY_BLOCK" : "ABORT_DESTROY_BLOCK";
                Object packet = Mc.construct("net.minecraft.network.play.client.C07PacketPlayerDigging",
                        "(Lnet/minecraft/network/play/client/C07PacketPlayerDigging$Action;Lnet/minecraft/util/BlockPos;Lnet/minecraft/util/EnumFacing;)V",
                        Mc.enumConst("net.minecraft.network.play.client.C07PacketPlayerDigging$Action", status), bp, up);
                sendPacket(packet);
            }
        });
    }

    // ---------------------------------------------------------------- network

    /** Sends a packet (goes through PacketSendEvent like any other). */
    public static void sendPacket(Object packet) {
        if (packet == null) return;
        Mc.call(Game.netHandler(), Game.NET_HANDLER, "addToSendQueue", "(Lnet/minecraft/network/Packet;)V", packet);
    }

    /** Sends a packet without firing PacketSendEvent (and its derived events). */
    public static void sendPacketNoEvent(Object packet) {
        if (packet == null) return;
        PacketHook.skipNext(packet);
        sendPacket(packet);
    }

    /** "mc.hypixel.net", or "singleplayer". */
    public static String getServerIP() {
        Object sd = Mc.call(Game.mc(), Game.MINECRAFT, "getCurrentServerData",
                "()Lnet/minecraft/client/multiplayer/ServerData;");
        Object ip = Mc.get(sd, "net.minecraft.client.multiplayer.ServerData", "serverIP");
        return ip == null ? "singleplayer" : ip.toString();
    }

    /** Your latency as shown in the tab list (ms). */
    public static int getPing() {
        Object pl = p();
        Object uuid = Mc.call(pl, Game.ENTITY, "getUniqueID", "()Ljava/util/UUID;");
        Object info = Mc.call(Game.netHandler(), Game.NET_HANDLER, "getPlayerInfo",
                "(Ljava/util/UUID;)Lnet/minecraft/client/network/NetworkPlayerInfo;", uuid);
        return Mc.getInt0(Mc.call(info, "net.minecraft.client.network.NetworkPlayerInfo", "getResponseTime", "()I"));
    }

    /** Leaves the server (shows the disconnected screen). */
    public static void disconnect() {
        Game.runOnMain(() -> Mc.call(Game.networkManager(), Game.NETWORK_MANAGER, "closeChannel",
                "(Lnet/minecraft/util/IChatComponent;)V", Game.chatComponent("Disconnected")));
    }

    // ------------------------------------------------------------- gamemode

    private static Object caps() { return Mc.get(p(), Game.PLAYER, "capabilities"); }

    public static boolean isCreative() { return Mc.getBool(caps(), Game.CAPABILITIES, "isCreativeMode"); }
    public static boolean isSpectator() { return Mc.getBool0(Mc.call(p(), Game.PLAYER, "isSpectator", "()Z")); }
    public static boolean isFlying() { return Mc.getBool(caps(), Game.CAPABILITIES, "isFlying"); }
    public static void setFlying(boolean flying) { Mc.set(caps(), Game.CAPABILITIES, "isFlying", flying); }
    public static boolean allowFlying() { return Mc.getBool(caps(), Game.CAPABILITIES, "allowFlying"); }

    // ---------------------------------------------------------------- timer

    /** Game speed multiplier (1 = normal). */
    public static void setTimer(float timer) {
        Mc.set(Game.timer(), Game.TIMER, "timerSpeed", Math.max(0.05f, Math.min(10f, timer)));
    }

    public static float getTimer() {
        Object t = Game.timer();
        return t == null ? 1.0f : Mc.getFloat(t, Game.TIMER, "timerSpeed");
    }

    // ---------------------------------------------------------------- client

    public static int getFPS() {
        Object v = Mc.getStatic(Game.MINECRAFT, "debugFPS");
        return Mc.getInt0(v);
    }

    /** {width, height} of the game window in pixels. */
    public static int[] getDisplaySize() {
        Object mc = Game.mc();
        return new int[]{Mc.getInt(mc, Game.MINECRAFT, "displayWidth"), Mc.getInt(mc, Game.MINECRAFT, "displayHeight")};
    }

    public static String getUsername() {
        Object n = Mc.call(p(), Game.ENTITY, "getName", "()Ljava/lang/String;");
        if (n != null) return n.toString();
        Object session = Mc.call(Game.mc(), Game.MINECRAFT, "getSession", "()Lnet/minecraft/util/Session;");
        try {
            return session == null ? "Unknown" : String.valueOf(session.getClass().getMethod("getUsername").invoke(session));
        } catch (Throwable t) {
            return "Unknown";
        }
    }

    public static String getUUID() {
        Object u = Mc.call(p(), Game.ENTITY, "getUniqueID", "()Ljava/util/UUID;");
        return u == null ? "" : u.toString();
    }

    public static long nanoTime() { return System.nanoTime(); }

    public static Entity getLocalPlayer() { return Game.toApi(p()); }

    // -------------------------------------------------------------- potions

    /** Removes an effect on your side only (the server still has it). */
    public static void removePotionEffect(int id) {
        Object pl = p();
        Game.runOnMain(() -> Mc.call(pl, Game.LIVING, "removePotionEffectClient", "(I)V", id));
    }

    public static boolean hasPotionEffect(int id) {
        return Mc.getBool0(Mc.call(p(), Game.LIVING, "isPotionActive", "(I)Z", id));
    }

    /** Amplifier (0 = level I), or -1 when not active. */
    public static int getPotionAmplifier(int id) {
        if (!hasPotionEffect(id)) return -1;
        Object types = Mc.getStatic("net.minecraft.potion.Potion", "potionTypes");
        if (!(types instanceof Object[]) || id < 0 || id >= ((Object[]) types).length) return -1;
        Object eff = Mc.call(p(), Game.LIVING, "getActivePotionEffect",
                "(Lnet/minecraft/potion/Potion;)Lnet/minecraft/potion/PotionEffect;", ((Object[]) types)[id]);
        return eff == null ? -1 : Mc.getInt0(Mc.call(eff, "net.minecraft.potion.PotionEffect", "getAmplifier", "()I"));
    }

    // ------------------------------------------------------- friends/enemies

    public static void addFriend(String name) { FriendsAPI.addFriend(name); }
    public static void removeFriend(String name) { FriendsAPI.removeFriend(name); }
    public static boolean isFriend(String name) { return FriendsAPI.isFriend(name); }
    public static List<String> getFriends() { return new ArrayList<>(FriendsAPI.getFriends()); }
    public static void addEnemy(String name) { FriendsAPI.addEnemy(name); }
    public static void removeEnemy(String name) { FriendsAPI.removeEnemy(name); }
    public static boolean isEnemy(String name) { return FriendsAPI.isEnemy(name); }
}
