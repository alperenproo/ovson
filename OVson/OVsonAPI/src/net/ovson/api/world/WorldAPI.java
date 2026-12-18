package net.ovson.api.world;

import net.ovson.api.internal.Callers;
import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;
import net.ovson.api.model.*;

import java.util.ArrayList;
import java.util.Collection;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/** The world you are in: entities, blocks, tab list, titles, sounds. */
public final class WorldAPI {
    private WorldAPI() {}

    private static Object w() { return Game.world(); }

    public static boolean exists() { return w() != null; }

    /** -1 nether, 0 overworld, 1 end. */
    public static int getDimension() {
        Object provider = Mc.get(w(), Game.WORLD, "provider");
        return Mc.getInt0(Mc.call(provider, "net.minecraft.world.WorldProvider", "getDimensionId", "()I"));
    }

    public static long getWorldTime() {
        Object v = Mc.call(w(), Game.WORLD, "getWorldTime", "()J");
        return v instanceof Long ? (Long) v : 0L;
    }

    public static long getTotalWorldTime() {
        Object v = Mc.call(w(), Game.WORLD, "getTotalWorldTime", "()J");
        return v instanceof Long ? (Long) v : 0L;
    }

    public static boolean isRaining() { return Mc.getBool0(Mc.call(w(), Game.WORLD, "isRaining", "()Z")); }
    public static boolean isThundering() { return Mc.getBool0(Mc.call(w(), Game.WORLD, "isThundering", "()Z")); }

    /** Sun angle 0..1 (0 = noon, 0.5 = midnight). */
    public static float getSunAngle() {
        return Mc.getFloat0(Mc.call(w(), Game.WORLD, "getCelestialAngle", "(F)F", 1.0f));
    }

    /** 0 peaceful, 1 easy, 2 normal, 3 hard. */
    public static int getDifficulty() {
        Object d = Mc.call(w(), Game.WORLD, "getDifficulty", "()Lnet/minecraft/world/EnumDifficulty;");
        return Mc.getInt0(Mc.call(d, "net.minecraft.world.EnumDifficulty", "getDifficultyId", "()I"));
    }

    // -------------------------------------------------------------- entities

    public static List<Entity> getEntities() {
        List<Entity> out = new ArrayList<>();
        for (Object e : Game.loadedEntities()) {
            Entity a = Game.toApi(e);
            if (a != null) out.add(a);
        }
        return out;
    }

    /** Loaded players (including you). */
    public static List<Entity> getPlayerEntities() {
        List<Entity> out = new ArrayList<>();
        for (Object e : Game.playerEntities()) {
            Entity a = Game.toApi(e);
            if (a != null) out.add(a);
        }
        return out;
    }

    public static Entity getEntityById(int id) {
        return Game.entityById(id) == null ? null : new Entity(id);
    }

    public static boolean isValidEntity(Entity entity) {
        Object e = Game.toMc(entity);
        return e != null && !Mc.getBool(e, Game.ENTITY, "isDead");
    }

    public static List<Entity> getEntitiesInRadius(Vec3 pos, double radius) {
        List<Entity> out = new ArrayList<>();
        if (pos == null) return out;
        double r2 = radius * radius;
        for (Object e : Game.loadedEntities()) {
            if (Game.position(e).distanceToSq(pos) <= r2) {
                Entity a = Game.toApi(e);
                if (a != null) out.add(a);
            }
        }
        return out;
    }

    /** Entities whose {@link Entity#getType()} (or class name) matches, case-insensitive. */
    public static List<Entity> getEntitiesByType(String type) {
        List<Entity> out = new ArrayList<>();
        if (type == null) return out;
        for (Entity e : getEntities()) {
            if (type.equalsIgnoreCase(e.getType())) out.add(e);
            else {
                Object mc = Game.toMc(e);
                if (mc != null && mc.getClass().getSimpleName().equalsIgnoreCase(type)) out.add(e);
            }
        }
        return out;
    }

    /** Closest living entity other than you (null if none within maxDistance). */
    public static Entity getClosestEntity(double maxDistance) {
        return closest(maxDistance, false);
    }

    /** Closest other player (null if none within maxDistance). */
    public static Entity getClosestPlayer(double maxDistance) {
        return closest(maxDistance, true);
    }

    private static Entity closest(double maxDistance, boolean playersOnly) {
        Object self = Game.player();
        if (self == null) return null;
        Vec3 me = Game.position(self);
        int selfId = Game.entityId(self);
        Object best = null;
        double bestD = maxDistance * maxDistance;
        for (Object e : playersOnly ? Game.playerEntities() : Game.loadedEntities()) {
            if (Game.entityId(e) == selfId) continue;
            if (!playersOnly && !Mc.isInstance(Game.LIVING, e)) continue;
            double d = Game.position(e).distanceToSq(me);
            if (d <= bestD) {
                bestD = d;
                best = e;
            }
        }
        return Game.toApi(best);
    }

    // ---------------------------------------------------------------- blocks

    private static Object state(int x, int y, int z) {
        return Mc.call(w(), Game.WORLD, "getBlockState",
                "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/block/state/IBlockState;", Game.blockPos(x, y, z));
    }

    private static Object blockOf(Object state) {
        return Mc.call(state, "net.minecraft.block.state.IBlockState", "getBlock", "()Lnet/minecraft/block/Block;");
    }

    private static final String[] INTERACTABLE = {
            "net.minecraft.block.BlockContainer", "net.minecraft.block.BlockDoor", "net.minecraft.block.BlockButton",
            "net.minecraft.block.BlockLever", "net.minecraft.block.BlockTrapDoor", "net.minecraft.block.BlockFenceGate",
            "net.minecraft.block.BlockWorkbench", "net.minecraft.block.BlockBed", "net.minecraft.block.BlockAnvil",
            "net.minecraft.block.BlockEnchantmentTable"};

    public static Block getBlockAt(int x, int y, int z) {
        if (w() == null) return null;
        Object state = state(x, y, z);
        Object b = blockOf(state);
        if (b == null) return null;
        String type = Game.registryName(Mc.getStatic(Game.BLOCK, "blockRegistry"), b);
        Object loc = Mc.call(b, Game.BLOCK, "getLocalizedName", "()Ljava/lang/String;");
        boolean interact = false;
        for (String c : INTERACTABLE) if (Mc.isInstance(c, b)) { interact = true; break; }
        int meta = Mc.getInt0(Mc.call(b, Game.BLOCK, "getMetaFromState",
                "(Lnet/minecraft/block/state/IBlockState;)I", state));
        Mc.call(b, Game.BLOCK, "setBlockBoundsBasedOnState",
                "(Lnet/minecraft/world/IBlockAccess;Lnet/minecraft/util/BlockPos;)V", w(), Game.blockPos(x, y, z));
        float bw = (float) (num(Mc.call(b, Game.BLOCK, "getBlockBoundsMaxX", "()D")) - num(Mc.call(b, Game.BLOCK, "getBlockBoundsMinX", "()D")));
        float bh = (float) (num(Mc.call(b, Game.BLOCK, "getBlockBoundsMaxY", "()D")) - num(Mc.call(b, Game.BLOCK, "getBlockBoundsMinY", "()D")));
        float bl = (float) (num(Mc.call(b, Game.BLOCK, "getBlockBoundsMaxZ", "()D")) - num(Mc.call(b, Game.BLOCK, "getBlockBoundsMinZ", "()D")));
        return new Block(type, loc == null ? type : loc.toString(), interact, meta, x, y, z, bw, bh, bl);
    }

    private static double num(Object o) {
        return o instanceof Number ? ((Number) o).doubleValue() : 0.0;
    }

    public static Block getBlockAt(Vec3 pos) {
        return getBlockAt((int) Math.floor(pos.x), (int) Math.floor(pos.y), (int) Math.floor(pos.z));
    }

    /** Numeric block id (0 = air). */
    public static int getBlockIdAt(int x, int y, int z) {
        Object b = blockOf(state(x, y, z));
        return b == null ? 0 : Mc.getInt0(Mc.callStatic(Game.BLOCK, "getIdFromBlock",
                "(Lnet/minecraft/block/Block;)I", b));
    }

    /** Light level at the position (0-15). */
    public static int getLightLevelAt(int x, int y, int z) {
        return Mc.getInt0(Mc.call(w(), Game.WORLD, "getLightFromNeighbors",
                "(Lnet/minecraft/util/BlockPos;)I", Game.blockPos(x, y, z)));
    }

    /** Full, opaque block (you can stand on it, it blocks sight). */
    public static boolean isBlockSolid(int x, int y, int z) {
        Object b = blockOf(state(x, y, z));
        return b != null && Mc.getBool0(Mc.call(b, Game.BLOCK, "isOpaqueCube", "()Z"));
    }

    /** True when no block is between the two points. */
    public static boolean canSeeBlock(Vec3 start, Vec3 end) {
        if (start == null || end == null || w() == null) return false;
        Object hit = Mc.call(w(), Game.WORLD, "rayTraceBlocks",
                "(Lnet/minecraft/util/Vec3;Lnet/minecraft/util/Vec3;ZZZ)Lnet/minecraft/util/MovingObjectPosition;",
                Game.mcVec(start), Game.mcVec(end), false, true, false);
        if (hit == null) return true;
        Vec3 bp = Game.fromBlockPos(Mc.call(hit, Game.MOP, "getBlockPos", "()Lnet/minecraft/util/BlockPos;"));
        return bp != null && bp.equals(end.floor());  // hitting the target block itself counts as visible
    }

    @SuppressWarnings("unchecked")
    public static List<TileEntity> getTileEntities() {
        List<TileEntity> out = new ArrayList<>();
        Object list = Mc.get(w(), Game.WORLD, "loadedTileEntityList");
        if (!(list instanceof List)) return out;
        List<Object> copy;
        synchronized (list) {
            copy = new ArrayList<>((List<Object>) list);
        }
        for (Object te : copy) {
            String cls = net.ovson.api.internal.PacketNames.simpleName(te.getClass());
            Object pos = Mc.call(te, "net.minecraft.tileentity.TileEntity", "getPos", "()Lnet/minecraft/util/BlockPos;");
            Object state = Mc.call(w(), Game.WORLD, "getBlockState",
                    "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/block/state/IBlockState;", pos);
            String id = Game.registryName(Mc.getStatic(Game.BLOCK, "blockRegistry"), blockOf(state));
            out.add(new TileEntity(cls, id, te));
        }
        return out;
    }

    // -------------------------------------------------------------- tab list

    @SuppressWarnings("unchecked")
    public static List<NetworkPlayer> getNetworkPlayers() {
        Object col = Mc.call(Game.netHandler(), Game.NET_HANDLER, "getPlayerInfoMap", "()Ljava/util/Collection;");
        if (!(col instanceof Collection)) return Collections.emptyList();
        List<NetworkPlayer> out = new ArrayList<>();
        for (Object info : new ArrayList<>((Collection<Object>) col)) out.add(new NetworkPlayer(info));
        return out;
    }

    private static Object tabOverlay() {
        Object gui = Mc.get(Game.mc(), Game.MINECRAFT, "ingameGUI");
        return Mc.get(gui, "net.minecraft.client.gui.GuiIngame", "overlayPlayerList");
    }

    /** Tab list header with colour codes ("" when none). */
    public static String getTabHeader() {
        return Game.chatText(Mc.get(tabOverlay(), "net.minecraft.client.gui.GuiPlayerTabOverlay", "header"), true);
    }

    public static String getTabFooter() {
        return Game.chatText(Mc.get(tabOverlay(), "net.minecraft.client.gui.GuiPlayerTabOverlay", "footer"), true);
    }

    /** Team colour -> player names, from OVson's Bedwars team tracking. */
    public static native Map<String, List<String>> getTeams();

    /** Sidebar lines, top to bottom, with colour codes. */
    public static native List<String> getScoreboardLines();

    // ----------------------------------------------------------------- sound

    /** Plays a sound for you only, e.g. "random.orb", "note.pling". */
    public static void playSound(String sound, float volume, float pitch, double x, double y, double z) {
        Object world = w();
        if (world == null || sound == null) return;
        Game.runOnMain(() -> Mc.call(world, Game.WORLD_CLIENT, "playSound", "(DDDLjava/lang/String;FFZ)V",
                x, y, z, sound, volume, pitch, false));
    }

    // ------------------------------------------------------ client entities

    /** Entity id -> class loader of the plugin that spawned it (null = unknown). */
    private static final Map<Integer, ClassLoader> CLIENT_ENTITIES = new LinkedHashMap<>();
    private static int nextClientId = -100000;

    /**
     * Spawns an entity only you can see, by entity name ("Zombie",
     * "ArmorStand", "Pig"...). Returns null if the name is unknown.
     */
    public static Entity spawnClientEntity(String type, double x, double y, double z) {
        Object world = w();
        if (world == null || type == null) return null;
        Object e = Mc.callStatic("net.minecraft.entity.EntityList", "createEntityByName",
                "(Ljava/lang/String;Lnet/minecraft/world/World;)Lnet/minecraft/entity/Entity;", type, world);
        if (e == null) return null;
        ClassLoader owner = Callers.pluginLoader();
        int id;
        synchronized (CLIENT_ENTITIES) {
            id = nextClientId--;
            CLIENT_ENTITIES.put(id, owner);
        }
        Mc.call(e, Game.ENTITY, "setPosition", "(DDD)V", x, y, z);
        final int fid = id;
        Game.runOnMain(() -> Mc.call(world, Game.WORLD_CLIENT, "addEntityToWorld",
                "(ILnet/minecraft/entity/Entity;)V", fid, e));
        return new Entity(id);
    }

    /** Removes an entity spawned with spawnClientEntity. */
    public static void removeClientEntity(Entity entity) {
        if (entity == null) return;
        int id = entity.getEntityId();
        synchronized (CLIENT_ENTITIES) {
            if (!CLIENT_ENTITIES.containsKey(id)) return;
            CLIENT_ENTITIES.remove(id);
        }
        Object world = w();
        Game.runOnMain(() -> Mc.call(world, Game.WORLD_CLIENT, "removeEntityFromWorld",
                "(I)Lnet/minecraft/entity/Entity;", id));
    }

    /** Removes the entities the calling plugin spawned; other plugins' entities stay. */
    public static void clearClientEntities() {
        ClassLoader owner = Callers.pluginLoader();
        List<Integer> ids = new ArrayList<>();
        synchronized (CLIENT_ENTITIES) {
            for (Map.Entry<Integer, ClassLoader> e : CLIENT_ENTITIES.entrySet()) {
                if (e.getValue() == owner) ids.add(e.getKey());
            }
            CLIENT_ENTITIES.keySet().removeAll(ids);
        }
        Object world = w();
        Game.runOnMain(() -> {
            for (int id : ids) {
                Mc.call(world, Game.WORLD_CLIENT, "removeEntityFromWorld", "(I)Lnet/minecraft/entity/Entity;", id);
            }
        });
    }

    // ---------------------------------------------------------------- titles

    private static Object ingame() { return Mc.get(Game.mc(), Game.MINECRAFT, "ingameGUI"); }

    /** Title on screen right now ("" when none). */
    public static String getTitleText() {
        Object gui = ingame();
        if (Mc.getInt(gui, "net.minecraft.client.gui.GuiIngame", "titlesTimer") <= 0) return "";
        Object t = Mc.get(gui, "net.minecraft.client.gui.GuiIngame", "displayedTitle");
        return t == null ? "" : t.toString();
    }

    /** Shows a title for you only. Times are in ticks (20 = 1 second). */
    public static void setTitleText(String title, String subtitle, int fadeIn, int stay, int fadeOut) {
        Object gui = ingame();
        Game.runOnMain(() -> {
            String desc = "(Ljava/lang/String;Ljava/lang/String;III)V";
            String cls = "net.minecraft.client.gui.GuiIngame";
            Mc.call(gui, cls, "displayTitle", desc, null, null, fadeIn, stay, fadeOut);  // timings
            if (subtitle != null) Mc.call(gui, cls, "displayTitle", desc, null, subtitle, -1, -1, -1);
            Mc.call(gui, cls, "displayTitle", desc, title == null ? "" : title, null, -1, -1, -1);
        });
    }

    public static void clearTitleText() {
        Object gui = ingame();
        Game.runOnMain(() -> {
            Mc.set(gui, "net.minecraft.client.gui.GuiIngame", "titlesTimer", 0);
            Mc.set(gui, "net.minecraft.client.gui.GuiIngame", "displayedTitle", "");
            Mc.set(gui, "net.minecraft.client.gui.GuiIngame", "displayedSubTitle", "");
        });
    }

    /** Biome name at the column, e.g. "Plains". */
    public static String getBiomeAt(int x, int z) {
        Object biome = Mc.call(w(), Game.WORLD, "getBiomeGenForCoords",
                "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/world/biome/BiomeGenBase;", Game.blockPos(x, 64, z));
        Object n = Mc.get(biome, "net.minecraft.world.biome.BiomeGenBase", "biomeName");
        return n == null ? "" : n.toString();
    }
}
