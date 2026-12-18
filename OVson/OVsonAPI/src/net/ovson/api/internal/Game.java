package net.ovson.api.internal;

import net.ovson.api.model.Entity;
import net.ovson.api.model.ItemStack;
import net.ovson.api.model.Vec3;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.ConcurrentLinkedQueue;

/**
 * Typed shortcuts over {@link Mc} for the objects the API needs, plus
 * conversions between Minecraft objects and the API model classes.
 *
 * Internal: plugins should use the public API classes instead.
 */
public final class Game {
    private Game() {}

    // ---- class names (MCP) ----
    public static final String MINECRAFT = "net.minecraft.client.Minecraft";
    public static final String TIMER = "net.minecraft.util.Timer";
    public static final String PLAYER_SP = "net.minecraft.client.entity.EntityPlayerSP";
    public static final String ENTITY = "net.minecraft.entity.Entity";
    public static final String LIVING = "net.minecraft.entity.EntityLivingBase";
    public static final String PLAYER = "net.minecraft.entity.player.EntityPlayer";
    public static final String WORLD = "net.minecraft.world.World";
    public static final String WORLD_CLIENT = "net.minecraft.client.multiplayer.WorldClient";
    public static final String NET_HANDLER = "net.minecraft.client.network.NetHandlerPlayClient";
    public static final String NETWORK_MANAGER = "net.minecraft.network.NetworkManager";
    public static final String CONTROLLER = "net.minecraft.client.multiplayer.PlayerControllerMP";
    public static final String MOVEMENT_INPUT = "net.minecraft.util.MovementInput";
    public static final String ITEM_STACK = "net.minecraft.item.ItemStack";
    public static final String ITEM = "net.minecraft.item.Item";
    public static final String BLOCK = "net.minecraft.block.Block";
    public static final String BLOCK_POS = "net.minecraft.util.BlockPos";
    public static final String VEC3I = "net.minecraft.util.Vec3i";
    public static final String MC_VEC3 = "net.minecraft.util.Vec3";
    public static final String FACING = "net.minecraft.util.EnumFacing";
    public static final String AABB = "net.minecraft.util.AxisAlignedBB";
    public static final String MOP = "net.minecraft.util.MovingObjectPosition";
    public static final String CHAT_COMPONENT = "net.minecraft.util.IChatComponent";
    public static final String INV_PLAYER = "net.minecraft.entity.player.InventoryPlayer";
    public static final String CONTAINER = "net.minecraft.inventory.Container";
    public static final String SLOT = "net.minecraft.inventory.Slot";
    public static final String IINVENTORY = "net.minecraft.inventory.IInventory";
    public static final String CAPABILITIES = "net.minecraft.entity.player.PlayerCapabilities";
    public static final String GAME_SETTINGS = "net.minecraft.client.settings.GameSettings";
    public static final String KEY_BINDING = "net.minecraft.client.settings.KeyBinding";

    // -------------------------------------------------------------- main thread

    private static volatile Thread mainThread;
    private static final ConcurrentLinkedQueue<Runnable> MAIN_QUEUE = new ConcurrentLinkedQueue<>();

    /** Called every frame from the client thread by {@link ApiRuntime}. */
    static void markMainThread() {
        mainThread = Thread.currentThread();
    }

    public static boolean isMainThread() {
        return mainThread == null || Thread.currentThread() == mainThread;
    }

    /** Runs now when already on the client thread, otherwise next frame. */
    public static void runOnMain(Runnable r) {
        if (r == null) return;
        if (isMainThread()) {
            r.run();
        } else {
            MAIN_QUEUE.add(r);
        }
    }

    /** Always queues (used by Async.runOnMainThread). */
    public static void queueMain(Runnable r) {
        if (r != null) MAIN_QUEUE.add(r);
    }

    static void drainMainQueue() {
        Runnable r;
        int guard = 0;
        while ((r = MAIN_QUEUE.poll()) != null && guard++ < 10000) {
            try {
                r.run();
            } catch (Throwable t) {
                Mc.debug("main-thread task failed: " + t);
            }
        }
    }

    // ------------------------------------------------------------ core objects

    private static volatile Object cachedMc;

    /** The Minecraft singleton (looked up once; it never changes). */
    public static Object mc() {
        Object m = cachedMc;
        if (m == null) {
            m = Mc.callStatic(MINECRAFT, "getMinecraft", "()Lnet/minecraft/client/Minecraft;");
            cachedMc = m;
        }
        return m;
    }

    public static Object player() {
        return Mc.get(mc(), MINECRAFT, "thePlayer");
    }

    public static Object world() {
        return Mc.get(mc(), MINECRAFT, "theWorld");
    }

    public static Object controller() {
        return Mc.get(mc(), MINECRAFT, "playerController");
    }

    public static Object timer() {
        return Mc.get(mc(), MINECRAFT, "timer");
    }

    public static Object settings() {
        return Mc.get(mc(), MINECRAFT, "gameSettings");
    }

    public static Object currentScreen() {
        return Mc.get(mc(), MINECRAFT, "currentScreen");
    }

    public static Object netHandler() {
        return Mc.call(mc(), MINECRAFT, "getNetHandler", "()Lnet/minecraft/client/network/NetHandlerPlayClient;");
    }

    public static Object networkManager() {
        return Mc.call(netHandler(), NET_HANDLER, "getNetworkManager", "()Lnet/minecraft/network/NetworkManager;");
    }

    public static Object movementInput() {
        return Mc.get(player(), PLAYER_SP, "movementInput");
    }

    public static float partialTicks() {
        return Mc.getFloat(timer(), TIMER, "renderPartialTicks");
    }

    // ---------------------------------------------------------------- entities

    public static int entityId(Object mcEntity) {
        Object v = Mc.call(mcEntity, ENTITY, "getEntityId", "()I");
        return v instanceof Integer ? (Integer) v : -1;
    }

    public static Object entityById(int id) {
        Object world = world();
        if (world == null) return null;
        Object player = player();
        if (player != null && entityId(player) == id) return player;
        return Mc.call(world, WORLD, "getEntityByID", "(I)Lnet/minecraft/entity/Entity;", id);
    }

    public static Entity toApi(Object mcEntity) {
        if (mcEntity == null) return null;
        int id = entityId(mcEntity);
        return id < 0 ? null : new Entity(id);
    }

    public static Object toMc(Entity apiEntity) {
        return apiEntity == null ? null : entityById(apiEntity.getEntityId());
    }

    @SuppressWarnings("unchecked")
    public static List<Object> loadedEntities() {
        Object world = world();
        Object list = Mc.get(world, WORLD, "loadedEntityList");
        if (!(list instanceof List)) return Collections.emptyList();
        synchronized (list) {
            return new ArrayList<>((List<Object>) list);
        }
    }

    @SuppressWarnings("unchecked")
    public static List<Object> playerEntities() {
        Object world = world();
        Object list = Mc.get(world, WORLD, "playerEntities");
        if (!(list instanceof List)) return Collections.emptyList();
        synchronized (list) {
            return new ArrayList<>((List<Object>) list);
        }
    }

    public static Vec3 position(Object mcEntity) {
        return new Vec3(Mc.getDouble(mcEntity, ENTITY, "posX"),
                Mc.getDouble(mcEntity, ENTITY, "posY"),
                Mc.getDouble(mcEntity, ENTITY, "posZ"));
    }

    public static Vec3 eyes(Object mcEntity) {
        Object h = Mc.call(mcEntity, ENTITY, "getEyeHeight", "()F");
        float eye = h instanceof Float ? (Float) h : 1.62f;
        Vec3 p = position(mcEntity);
        return new Vec3(p.x, p.y + eye, p.z);
    }

    /** {yaw, pitch} from `from` looking at `to` (Minecraft convention). */
    public static float[] rotations(Vec3 from, Vec3 to) {
        double dx = to.x - from.x;
        double dy = to.y - from.y;
        double dz = to.z - from.z;
        double dist = Math.sqrt(dx * dx + dz * dz);
        float yaw = (float) (Math.toDegrees(Math.atan2(dz, dx)) - 90.0);
        float pitch = (float) -Math.toDegrees(Math.atan2(dy, dist));
        return new float[]{wrap(yaw), Math.max(-90f, Math.min(90f, pitch))};
    }

    public static float wrap(float angle) {
        angle %= 360.0f;
        if (angle >= 180.0f) angle -= 360.0f;
        if (angle < -180.0f) angle += 360.0f;
        return angle;
    }

    /** Centre of an entity's bounding box (aim point). */
    public static Vec3 boxCenter(Object mcEntity) {
        Object bb = Mc.call(mcEntity, ENTITY, "getEntityBoundingBox", "()Lnet/minecraft/util/AxisAlignedBB;");
        if (bb == null) return position(mcEntity);
        return new Vec3(
                (Mc.getDouble(bb, AABB, "minX") + Mc.getDouble(bb, AABB, "maxX")) / 2.0,
                (Mc.getDouble(bb, AABB, "minY") + Mc.getDouble(bb, AABB, "maxY")) / 2.0,
                (Mc.getDouble(bb, AABB, "minZ") + Mc.getDouble(bb, AABB, "maxZ")) / 2.0);
    }

    // ------------------------------------------------------------- conversions

    public static Object blockPos(int x, int y, int z) {
        return Mc.construct(BLOCK_POS, "(III)V", x, y, z);
    }

    public static Object blockPos(Vec3 v) {
        return blockPos((int) Math.floor(v.x), (int) Math.floor(v.y), (int) Math.floor(v.z));
    }

    public static Vec3 fromBlockPos(Object pos) {
        if (pos == null) return null;
        return new Vec3(Mc.getInt0(Mc.call(pos, VEC3I, "getX", "()I")),
                Mc.getInt0(Mc.call(pos, VEC3I, "getY", "()I")),
                Mc.getInt0(Mc.call(pos, VEC3I, "getZ", "()I")));
    }

    public static Object mcVec(Vec3 v) {
        return Mc.construct(MC_VEC3, "(DDD)V", v.x, v.y, v.z);
    }

    public static Vec3 fromMcVec(Object v) {
        if (v == null) return null;
        return new Vec3(Mc.getDouble(v, MC_VEC3, "xCoord"), Mc.getDouble(v, MC_VEC3, "yCoord"),
                Mc.getDouble(v, MC_VEC3, "zCoord"));
    }

    /** EnumFacing by name ("up", "north", ...); null if unknown. */
    public static Object facing(String name) {
        if (name == null) return null;
        return Mc.enumConst(FACING, name.trim());
    }

    public static String facingName(Object facing) {
        return facing instanceof Enum ? ((Enum<?>) facing).name().toLowerCase(java.util.Locale.ROOT) : "none";
    }

    public static String chatText(Object component, boolean formatted) {
        if (component == null) return "";
        Object s = Mc.call(component, CHAT_COMPONENT, formatted ? "getFormattedText" : "getUnformattedText",
                "()Ljava/lang/String;");
        return s == null ? "" : s.toString();
    }

    public static Object chatComponent(String text) {
        return Mc.construct("net.minecraft.util.ChatComponentText", "(Ljava/lang/String;)V", text == null ? "" : text);
    }

    /** "minecraft:diamond_sword" -> "diamond_sword". */
    public static String registryName(Object registry, Object obj) {
        if (registry == null || obj == null) return "";
        Object rl = Mc.call(registry, "net.minecraft.util.RegistryNamespaced", "getNameForObject",
                "(Ljava/lang/Object;)Ljava/lang/Object;", obj);
        if (rl == null) return "";
        String s = rl.toString();
        return s.startsWith("minecraft:") ? s.substring(10) : s;
    }

    public static String stripNamespace(String id) {
        if (id == null) return "";
        id = id.trim().toLowerCase(java.util.Locale.ROOT);
        return id.startsWith("minecraft:") ? id.substring(10) : id;
    }

    public static ItemStack toApiStack(Object mcStack) {
        if (mcStack == null) return null;
        Object item = Mc.call(mcStack, ITEM_STACK, "getItem", "()Lnet/minecraft/item/Item;");
        String type = registryName(Mc.getStatic(ITEM, "itemRegistry"), item);
        String unloc = String.valueOf(Mc.call(mcStack, ITEM_STACK, "getUnlocalizedName", "()Ljava/lang/String;"));
        String display = String.valueOf(Mc.call(mcStack, ITEM_STACK, "getDisplayName", "()Ljava/lang/String;"));
        int size = Mc.getInt(mcStack, ITEM_STACK, "stackSize");
        int maxSize = Mc.getInt0(Mc.call(mcStack, ITEM_STACK, "getMaxStackSize", "()I"));
        int damage = Mc.getInt0(Mc.call(mcStack, ITEM_STACK, "getItemDamage", "()I"));
        int maxDamage = Mc.getInt0(Mc.call(mcStack, ITEM_STACK, "getMaxDamage", "()I"));
        boolean isBlock = Mc.isInstance("net.minecraft.item.ItemBlock", item);
        int durability = maxDamage > 0 ? maxDamage - damage : 0;
        return new ItemStack(type, unloc, display, size, maxSize, durability, maxDamage, damage, isBlock, mcStack);
    }

    public static Object heldMcStack() {
        return Mc.call(player(), LIVING, "getHeldItem", "()Lnet/minecraft/item/ItemStack;");
    }
}
