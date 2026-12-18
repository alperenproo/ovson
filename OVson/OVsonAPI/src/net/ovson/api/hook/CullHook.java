package net.ovson.api.hook;

import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.util.HashMap;
import java.util.Iterator;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;

/**
 * FPS Boost: decides whether an entity or tile entity is drawn this frame.
 *
 * {@link CullTransformer} puts a call to {@link #skipEntity} at the start of
 * RenderManager.renderEntityStatic and to {@link #skipTile} at the start of
 * TileEntityRendererDispatcher.renderTileEntity. Returning true skips the draw.
 *
 * Two kinds of culling:
 * - distance: non-living entities (items, arrows, XP, item frames...) and
 *   armor stands beyond {@link #entityDistance}, tile entities (chests,
 *   signs, skulls, banners...) beyond {@link #tileDistance};
 * - occlusion: things fully hidden behind opaque blocks. A background thread
 *   casts rays from the camera to each candidate's bounding box through the
 *   block grid; the render thread only reads the cached answer.
 *
 * Never culled: anything within 4 blocks, the camera entity, and (unless
 * {@link #occlusionPlayers}) players, whose name tags show through walls.
 *
 * This class is defined into Minecraft's class loader by OVson, so it only
 * uses JDK types; Minecraft members are found by reflection under their
 * MCP, SRG or obfuscated name. Any failure disables culling (draw normally).
 * Settings are written by the native side. Internal.
 */
public final class CullHook {
    private CullHook() {}

    // ------------------------------------------------ settings (native)
    public static volatile boolean enabled;
    public static volatile boolean entityCull = true;
    public static volatile double entityDistance = 48.0;
    public static volatile boolean tileCull = true;
    public static volatile double tileDistance = 32.0;
    public static volatile boolean occlusion = true;
    public static volatile boolean occlusionPlayers = false;

    // ------------------------------------------------ stats (native reads/resets)
    public static long entitiesChecked, entitiesCulled, tilesChecked, tilesCulled;
    /** Render-thread time spent inside skipEntity/skipTile (the culling's own cost). */
    public static long hookNs;
    /** Occlusion worker: passes, busy time, boxes recomputed / reused, rays cast. */
    public static volatile long workerPasses, workerNs, workerComputed, workerReused, workerRays;
    /** "ok", "init failed: ..." - for the native log. */
    public static volatile String status = "idle";

    // ------------------------------------------------ hooks

    /** Called at the start of RenderManager.renderEntityStatic. */
    public static boolean skipEntity(Object renderManager, Object entity) {
        if (!enabled || entity == null || renderManager == null) return false;
        final long t0 = System.nanoTime();
        try {
            return entity(renderManager, entity);
        } catch (Throwable t) {
            return false;
        } finally {
            hookNs += System.nanoTime() - t0;
        }
    }

    /** Called at the start of TileEntityRendererDispatcher.renderTileEntity. */
    public static boolean skipTile(Object dispatcher, Object tileEntity) {
        if (!enabled || tileEntity == null) return false;
        final long t0 = System.nanoTime();
        try {
            return tile(tileEntity);
        } catch (Throwable t) {
            return false;
        } finally {
            hookNs += System.nanoTime() - t0;
        }
    }

    // ------------------------------------------------ frame breakdown
    //
    // CullTransformer also hooks Minecraft's Profiler (startSection/endSection),
    // which the game calls ~100x per frame even with the debug profiler off.
    // Timing those sections on the render thread shows where a frame goes
    // (terrain, entities, block entities, particles, ...).

    private static volatile Thread renderThread;
    private static final int MAX_DEPTH = 48;
    private static final String[] PATH = new String[MAX_DEPTH];
    private static final long[] START = new long[MAX_DEPTH];
    private static int depth;
    private static final HashMap<String, long[]> SECTIONS = new HashMap<>();
    /** parent path + name -> child path, so building paths does not allocate per call */
    private static final HashMap<String, HashMap<String, String>> CHILD = new HashMap<>();

    /** The native side calls this from the render thread (sections of other threads, e.g. the integrated server, are ignored). */
    public static void markRenderThread() {
        renderThread = Thread.currentThread();
    }

    public static void profStart(String name) {
        if (Thread.currentThread() != renderThread || name == null) return;
        if (depth >= MAX_DEPTH) {
            depth = 0;  // lost track: resync on the next outermost section
            return;
        }
        String path;
        if (depth == 0) {
            path = name;
        } else {
            String parent = PATH[depth - 1];
            HashMap<String, String> kids = CHILD.get(parent);
            if (kids == null) {
                kids = new HashMap<>();
                CHILD.put(parent, kids);
            }
            path = kids.get(name);
            if (path == null) {
                path = parent + "." + name;
                kids.put(name, path);
            }
        }
        PATH[depth] = path;
        START[depth] = System.nanoTime();
        depth++;
    }

    public static void profEnd() {
        if (Thread.currentThread() != renderThread || depth == 0) return;
        depth--;
        long dt = System.nanoTime() - START[depth];
        long[] acc = SECTIONS.get(PATH[depth]);
        if (acc == null) {
            acc = new long[2];
            SECTIONS.put(PATH[depth], acc);
        }
        acc[0] += dt;
        acc[1]++;
    }

    /** Only hooked when the client's endStartSection does not call the other two itself. */
    public static void profEndStart(String name) {
        profEnd();
        profStart(name);
    }

    /**
     * The sections that took the most time since the last call, as
     * "path  ms/frame  calls/frame" lines, then starts over. Render thread.
     */
    public static String profReport(long frames) {
        if (frames <= 0) frames = 1;
        java.util.List<Map.Entry<String, long[]>> list = new java.util.ArrayList<>(SECTIONS.entrySet());
        list.sort((a, b) -> Long.compare(b.getValue()[0], a.getValue()[0]));
        StringBuilder sb = new StringBuilder();
        int shown = 0;
        for (Map.Entry<String, long[]> e : list) {
            double msPerFrame = e.getValue()[0] / 1e6 / frames;
            if (msPerFrame < 0.02 || shown >= 28) break;
            sb.append(String.format(java.util.Locale.ROOT, "%-58s %7.3f ms/frame  %6.1f calls/frame%n", e.getKey(), msPerFrame,
                    e.getValue()[1] / (double) frames));
            shown++;
        }
        SECTIONS.clear();
        if (CHILD.size() > 4096) CHILD.clear();
        return sb.length() == 0 ? "(no profiler sections seen)" : sb.toString();
    }

    /** Stops the occlusion thread (uninject). */
    public static void stop() {
        enabled = false;
        Thread t = worker;
        worker = null;
        if (t != null) t.interrupt();
        ENTITY_TARGETS.clear();
        TILE_TARGETS.clear();
    }

    // ------------------------------------------------ reflection

    private static volatile int initState;  // 0 = not tried, 1 = ok, -1 = failed
    private static Class<?> cPlayer, cLiving, cArmorStand, cWorld;
    private static Field fViewX, fViewY, fViewZ, fLivingPlayer;
    private static Field fPosX, fPosY, fPosZ, fEntityId, fBox;
    private static Field fMinX, fMinY, fMinZ, fMaxX, fMaxY, fMaxZ;
    private static Field fTePos, fVecX, fVecY, fVecZ;
    private static Field fStaticX, fStaticY, fStaticZ;
    private static Field fTheMc, fTheWorld, fGameSettings, fThirdPerson;
    private static Method mGetBlockState, mGetBlock, mIsOpaque, mEyeHeight;
    private static Constructor<?> newBlockPos;

    private static boolean init() {
        if (initState != 0) return initState > 0;
        try {
            ClassLoader l = CullHook.class.getClassLoader();
            Class<?> cEntity = cls(l, "net.minecraft.entity.Entity", "pk");
            Class<?> cRm = cls(l, "net.minecraft.client.renderer.entity.RenderManager", "biu");
            Class<?> cTerd = cls(l, "net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher", "bhc");
            Class<?> cTe = cls(l, "net.minecraft.tileentity.TileEntity", "akw");
            Class<?> cBox = cls(l, "net.minecraft.util.AxisAlignedBB", "aug");
            Class<?> cVec = cls(l, "net.minecraft.util.Vec3i", "df");
            Class<?> cPos = cls(l, "net.minecraft.util.BlockPos", "cj");
            Class<?> cMc = cls(l, "net.minecraft.client.Minecraft", "ave");
            Class<?> cSettings = cls(l, "net.minecraft.client.settings.GameSettings", "avh");
            Class<?> cState = cls(l, "net.minecraft.block.state.IBlockState", "alz");
            Class<?> cBlock = cls(l, "net.minecraft.block.Block", "afh");
            cWorld = cls(l, "net.minecraft.world.World", "adm");
            cPlayer = cls(l, "net.minecraft.entity.player.EntityPlayer", "wn");
            cLiving = cls(l, "net.minecraft.entity.EntityLivingBase", "pr");
            cArmorStand = cls(l, "net.minecraft.entity.item.EntityArmorStand", "um");

            fViewX = field(cRm, double.class, "viewerPosX", "field_78730_l", "h");
            fViewY = field(cRm, double.class, "viewerPosY", "field_78731_m", "i");
            fViewZ = field(cRm, double.class, "viewerPosZ", "field_78728_n", "j");
            fLivingPlayer = field(cRm, cEntity, "livingPlayer", "field_78734_h", "c");
            fPosX = field(cEntity, double.class, "posX", "field_70165_t", "s");
            fPosY = field(cEntity, double.class, "posY", "field_70163_u", "t");
            fPosZ = field(cEntity, double.class, "posZ", "field_70161_v", "u");
            fEntityId = field(cEntity, int.class, "entityId", "field_145783_c", "c");
            fBox = field(cEntity, cBox, "boundingBox", "field_70121_D", "f");
            fMinX = field(cBox, double.class, "minX", "field_72340_a", "a");
            fMinY = field(cBox, double.class, "minY", "field_72338_b", "b");
            fMinZ = field(cBox, double.class, "minZ", "field_72339_c", "c");
            fMaxX = field(cBox, double.class, "maxX", "field_72336_d", "d");
            fMaxY = field(cBox, double.class, "maxY", "field_72337_e", "e");
            fMaxZ = field(cBox, double.class, "maxZ", "field_72334_f", "f");
            fTePos = field(cTe, cPos, "pos", "field_174879_c", "c");
            fVecX = field(cVec, int.class, "x", "field_177962_a", "a");
            fVecY = field(cVec, int.class, "y", "field_177960_b", "c");
            fVecZ = field(cVec, int.class, "z", "field_177961_c", "d");
            fStaticX = field(cTerd, double.class, "staticPlayerX", "field_147554_b", "b");
            fStaticY = field(cTerd, double.class, "staticPlayerY", "field_147555_c", "c");
            fStaticZ = field(cTerd, double.class, "staticPlayerZ", "field_147552_d", "d");
            fTheMc = field(cMc, cMc, "theMinecraft", "field_71432_P", "S");
            fTheWorld = field(cMc, cWorld, "theWorld", "field_71441_e", "f");
            fGameSettings = field(cMc, cSettings, "gameSettings", "field_71474_y", "t");
            fThirdPerson = field(cSettings, int.class, "thirdPersonView", "field_74320_O", "aB");
            mGetBlockState = method(cWorld, cState, new Class<?>[] {cPos}, "getBlockState", "func_180495_p", "p");
            mGetBlock = method(cState, cBlock, new Class<?>[0], "getBlock", "func_177230_c", "c");
            mIsOpaque = method(cBlock, boolean.class, new Class<?>[0], "isOpaqueCube", "func_149662_c", "c");
            mEyeHeight = method(cEntity, float.class, new Class<?>[0], "getEyeHeight", "func_70047_e", "aS");
            newBlockPos = cPos.getConstructor(int.class, int.class, int.class);
            initState = 1;
            status = "ok";
            return true;
        } catch (Throwable t) {
            initState = -1;
            status = "init failed: " + t;
            return false;
        }
    }

    private static Class<?> cls(ClassLoader l, String... names) throws ClassNotFoundException {
        for (String n : names) {
            try {
                return Class.forName(n, false, l);
            } catch (Throwable ignored) {
            }
        }
        throw new ClassNotFoundException(names[0]);
    }

    /** A field of the given type under any of the names, searching superclasses. */
    private static Field field(Class<?> owner, Class<?> type, String... names) throws NoSuchFieldException {
        for (Class<?> k = owner; k != null; k = k.getSuperclass()) {
            for (String n : names) {
                try {
                    Field f = k.getDeclaredField(n);
                    if (!type.isAssignableFrom(f.getType()) && !f.getType().isAssignableFrom(type)) continue;
                    f.setAccessible(true);
                    return f;
                } catch (NoSuchFieldException ignored) {
                }
            }
        }
        throw new NoSuchFieldException(owner.getName() + "." + names[0]);
    }

    /** A method with this exact return/parameter types under any of the names (obfuscated names repeat). */
    private static Method method(Class<?> owner, Class<?> ret, Class<?>[] params, String... names)
            throws NoSuchMethodException {
        for (Class<?> k = owner; k != null; k = k.getSuperclass()) {
            for (String n : names) {
                for (Method m : k.getDeclaredMethods()) {
                    if (!m.getName().equals(n) || Modifier.isStatic(m.getModifiers())) continue;
                    if (!java.util.Arrays.equals(m.getParameterTypes(), params)) continue;
                    if (!ret.isAssignableFrom(m.getReturnType())) continue;
                    m.setAccessible(true);
                    return m;
                }
            }
        }
        throw new NoSuchMethodException(owner.getName() + "." + names[0]);
    }

    // ------------------------------------------------ entity / tile decisions

    private static final int KIND_OTHER = 0, KIND_LIVING = 1, KIND_PLAYER = 2, KIND_ARMOR_STAND = 3;
    private static final ClassValue<Integer> KIND = new ClassValue<Integer>() {
        @Override
        protected Integer computeValue(Class<?> c) {
            if (cPlayer.isAssignableFrom(c)) return KIND_PLAYER;
            if (cArmorStand.isAssignableFrom(c)) return KIND_ARMOR_STAND;
            if (cLiving.isAssignableFrom(c)) return KIND_LIVING;
            return KIND_OTHER;
        }
    };

    /** Camera (viewer feet position), last seen on the render thread. */
    private static volatile double camX, camY, camZ;
    private static volatile Object viewEntity;

    private static boolean entity(Object rm, Object e) throws Exception {
        if (!init()) return false;
        Object view = fLivingPlayer.get(rm);
        if (e == view) return false;
        double vx = fViewX.getDouble(rm), vy = fViewY.getDouble(rm), vz = fViewZ.getDouble(rm);
        camX = vx;
        camY = vy;
        camZ = vz;
        viewEntity = view;
        entitiesChecked++;

        double dx = fPosX.getDouble(e) - vx, dy = fPosY.getDouble(e) - vy, dz = fPosZ.getDouble(e) - vz;
        double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < 16.0) return false;  // within 4 blocks: always draw

        int kind = KIND.get(e.getClass());
        if (entityCull && (kind == KIND_OTHER || kind == KIND_ARMOR_STAND)) {
            double max = entityDistance;
            if (d2 > max * max) {
                entitiesCulled++;
                return true;
            }
        }
        if (occlusion && (kind != KIND_PLAYER || occlusionPlayers)) {
            Object box = fBox.get(e);
            if (box == null) return false;
            Target t = request(ENTITY_TARGETS, fEntityId.getInt(e));
            t.set(fMinX.getDouble(box), fMinY.getDouble(box), fMinZ.getDouble(box),
                  fMaxX.getDouble(box), fMaxY.getDouble(box), fMaxZ.getDouble(box));
            if (!t.visible) {
                entitiesCulled++;
                return true;
            }
        }
        return false;
    }

    private static boolean tile(Object te) throws Exception {
        if (!init()) return false;
        Object pos = fTePos.get(te);
        if (pos == null) return false;
        int x = fVecX.getInt(pos), y = fVecY.getInt(pos), z = fVecZ.getInt(pos);
        double vx = fStaticX.getDouble(null), vy = fStaticY.getDouble(null), vz = fStaticZ.getDouble(null);
        camX = vx;
        camY = vy;
        camZ = vz;
        tilesChecked++;

        double dx = x + 0.5 - vx, dy = y + 0.5 - vy, dz = z + 0.5 - vz;
        double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < 16.0) return false;
        if (tileCull) {
            double max = tileDistance;
            if (d2 > max * max) {
                tilesCulled++;
                return true;
            }
        }
        if (occlusion) {
            Target t = request(TILE_TARGETS, pack(x, y, z));
            t.set(x, y, z, x + 1, y + 1, z + 1);
            if (!t.visible) {
                tilesCulled++;
                return true;
            }
        }
        return false;
    }

    // ------------------------------------------------ occlusion

    /** A box whose visibility the worker keeps up to date. */
    private static final class Target {
        volatile double x0, y0, z0, x1, y1, z1;
        volatile long askedNs;
        volatile boolean visible = true;  // new: drawn until proven hidden
        int hiddenPasses;                 // worker only
        // worker only: inputs of the last computation, to skip unchanged ones
        double cx = Double.NaN, cy, cz, bx0, by0, bz0, bx1, by1, bz1;
        long computedNs;

        void set(double ax, double ay, double az, double bx, double by, double bz) {
            x0 = ax; y0 = ay; z0 = az; x1 = bx; y1 = by; z1 = bz;
            askedNs = System.nanoTime();
        }
    }

    private static final ConcurrentHashMap<Long, Target> ENTITY_TARGETS = new ConcurrentHashMap<>();
    private static final ConcurrentHashMap<Long, Target> TILE_TARGETS = new ConcurrentHashMap<>();
    private static volatile Thread worker;

    private static Target request(ConcurrentHashMap<Long, Target> map, long key) {
        Target t = map.get(key);
        if (t == null) {
            t = new Target();
            Target prev = map.putIfAbsent(key, t);
            if (prev != null) t = prev;
            ensureWorker();
        }
        return t;
    }

    private static long pack(int x, int y, int z) {
        return ((long) (x & 0x3FFFFFF) << 38) | ((long) (z & 0x3FFFFFF) << 12) | (y & 0xFFF);
    }

    private static synchronized void ensureWorker() {
        if (worker != null) return;
        Thread t = new Thread(CullHook::runWorker, "OVson-Culling");
        t.setDaemon(true);
        t.setPriority(Thread.NORM_PRIORITY - 1);
        worker = t;
        t.start();
    }

    private static void runWorker() {
        Thread self = Thread.currentThread();
        long cacheClearedNs = System.nanoTime();
        while (worker == self) {
            try {
                long busyMs = 0;
                if (enabled && occlusion && initState > 0) {
                    long now = System.nanoTime();
                    // blocks rarely change; refresh the opacity cache twice a second
                    if (now - cacheClearedNs > 500_000_000L) {
                        clearOpaque();
                        cacheClearedNs = now;
                    }
                    pass(now);
                    long took = System.nanoTime() - now;
                    workerPasses++;
                    workerNs += took;
                    busyMs = took / 1_000_000L;
                }
                // rest at least as long as the pass took: at most half a core
                Thread.sleep(Math.max(8L, busyMs));
            } catch (InterruptedException e) {
                break;
            } catch (Throwable ignored) {
                // keep going; a failed pass leaves the previous answers
            }
        }
    }

    private static void pass(long now) throws Exception {
        Object mc = fTheMc.get(null);
        Object world = mc == null ? null : fTheWorld.get(mc);
        if (world == null) {
            ENTITY_TARGETS.clear();
            TILE_TARGETS.clear();
            clearOpaque();
            return;
        }
        // third person: the camera is not at the eye; draw everything
        Object settings = fGameSettings.get(mc);
        boolean thirdPerson = settings != null && fThirdPerson.getInt(settings) != 0;

        double eye = 1.62;
        Object view = viewEntity;
        if (view != null) {
            try {
                eye = ((Float) mEyeHeight.invoke(view)).doubleValue();
            } catch (Throwable ignored) {
            }
        }
        double ex = camX, ey = camY + eye, ez = camZ;
        update(ENTITY_TARGETS, world, ex, ey, ez, now, thirdPerson);
        update(TILE_TARGETS, world, ex, ey, ez, now, thirdPerson);
    }

    private static void update(ConcurrentHashMap<Long, Target> map, Object world, double ex, double ey, double ez,
                               long now, boolean thirdPerson) {
        for (Iterator<Map.Entry<Long, Target>> it = map.entrySet().iterator(); it.hasNext();) {
            Target t = it.next().getValue();
            if (now - t.askedNs > 2_000_000_000L) {  // not drawn for 2 s
                it.remove();
                continue;
            }
            if (thirdPerson) {
                t.hiddenPasses = 0;
                t.visible = true;
                t.cx = Double.NaN;  // recompute when back in first person
                continue;
            }
            // Same camera, same box and computed recently: the answer stands.
            // (Standing still with things standing still is the common case;
            // the age limit picks up placed / broken blocks.)
            final double x0 = t.x0, y0 = t.y0, z0 = t.z0, x1 = t.x1, y1 = t.y1, z1 = t.z1;
            if (Math.abs(ex - t.cx) < 0.02 && Math.abs(ey - t.cy) < 0.02 && Math.abs(ez - t.cz) < 0.02
                    && x0 == t.bx0 && y0 == t.by0 && z0 == t.bz0 && x1 == t.bx1 && y1 == t.by1 && z1 == t.bz1
                    && now - t.computedNs < 500_000_000L && t.hiddenPasses != 1) {
                workerReused++;
                continue;
            }
            t.cx = ex; t.cy = ey; t.cz = ez;
            t.bx0 = x0; t.by0 = y0; t.bz0 = z0; t.bx1 = x1; t.by1 = y1; t.bz1 = z1;
            t.computedNs = now;
            workerComputed++;
            boolean vis = boxVisible(world, ex, ey, ez, t);
            if (vis) {
                t.hiddenPasses = 0;
                t.visible = true;
            } else if (++t.hiddenPasses >= 2) {  // two passes in a row: avoids flicker
                t.visible = false;
            }
        }
    }

    private static boolean boxVisible(Object world, double ex, double ey, double ez, Target t) {
        final double g = 0.05;  // slightly larger box: err towards drawing
        double x0 = t.x0 - g, y0 = t.y0 - g, z0 = t.z0 - g, x1 = t.x1 + g, y1 = t.y1 + g, z1 = t.z1 + g;
        if (ex >= x0 && ex <= x1 && ey >= y0 && ey <= y1 && ez >= z0 && ez <= z1) return true;
        if (rayClear(world, ex, ey, ez, (x0 + x1) * 0.5, (y0 + y1) * 0.5, (z0 + z1) * 0.5)) return true;
        for (int i = 0; i < 8; i++) {
            double px = (i & 1) == 0 ? x0 : x1;
            double py = (i & 2) == 0 ? y0 : y1;
            double pz = (i & 4) == 0 ? z0 : z1;
            if (rayClear(world, ex, ey, ez, px, py, pz)) return true;
        }
        return false;
    }

    /** Walks the block grid from a to b (Amanatides & Woo); false when an opaque block is in the way. */
    private static boolean rayClear(Object world, double ax, double ay, double az, double bx, double by, double bz) {
        workerRays++;
        int x = floor(ax), y = floor(ay), z = floor(az);
        final int tx = floor(bx), ty = floor(by), tz = floor(bz);
        double dx = bx - ax, dy = by - ay, dz = bz - az;
        int sx = dx > 0 ? 1 : (dx < 0 ? -1 : 0);
        int sy = dy > 0 ? 1 : (dy < 0 ? -1 : 0);
        int sz = dz > 0 ? 1 : (dz < 0 ? -1 : 0);
        final double inf = Double.POSITIVE_INFINITY;
        double tdx = sx != 0 ? Math.abs(1.0 / dx) : inf;
        double tdy = sy != 0 ? Math.abs(1.0 / dy) : inf;
        double tdz = sz != 0 ? Math.abs(1.0 / dz) : inf;
        double tmx = sx > 0 ? (x + 1 - ax) / dx : (sx < 0 ? (ax - x) / -dx : inf);
        double tmy = sy > 0 ? (y + 1 - ay) / dy : (sy < 0 ? (ay - y) / -dy : inf);
        double tmz = sz > 0 ? (z + 1 - az) / dz : (sz < 0 ? (az - z) / -dz : inf);
        for (int step = 0; step < 512; step++) {
            double tcur;
            if (tmx < tmy) {
                if (tmx < tmz) { x += sx; tcur = tmx; tmx += tdx; }
                else { z += sz; tcur = tmz; tmz += tdz; }
            } else {
                if (tmy < tmz) { y += sy; tcur = tmy; tmy += tdy; }
                else { z += sz; tcur = tmz; tmz += tdz; }
            }
            if (tcur > 1.0) return true;                    // passed the target point
            if (x == tx && y == ty && z == tz) return true;  // the target's own cell never blocks
            if (opaque(world, x, y, z)) return false;
        }
        return true;
    }

    private static int floor(double v) {
        int i = (int) v;
        return v < i ? i - 1 : i;
    }

    // Opacity cache, worker only: open addressing on primitive arrays (no
    // boxing in the ray loop). Clearing bumps a generation instead of wiping.
    private static final int OC_SIZE = 1 << 17, OC_MASK = OC_SIZE - 1, OC_PROBES = 12;
    private static final long[] OC_KEY = new long[OC_SIZE];
    private static final int[] OC_GEN = new int[OC_SIZE];
    private static final boolean[] OC_VAL = new boolean[OC_SIZE];
    private static int ocGen = 1;

    private static void clearOpaque() {
        if (++ocGen == 0) {  // wrapped: really wipe once
            java.util.Arrays.fill(OC_GEN, 0);
            ocGen = 1;
        }
    }

    private static boolean opaque(Object world, int x, int y, int z) {
        if (y < 0 || y > 255) return false;
        final long key = pack(x, y, z);
        long h = key * 0x9E3779B97F4A7C15L;
        final int home = (int) (h >>> 47) & OC_MASK;
        int slot = home;
        for (int i = 0; i < OC_PROBES; i++) {
            int s = (home + i) & OC_MASK;
            if (OC_GEN[s] != ocGen) {  // empty in this generation
                slot = s;
                break;
            }
            if (OC_KEY[s] == key) return OC_VAL[s];
        }
        boolean result = lookupOpaque(world, x, y, z);
        OC_KEY[slot] = key;
        OC_VAL[slot] = result;
        OC_GEN[slot] = ocGen;
        return result;
    }

    private static boolean lookupOpaque(Object world, int x, int y, int z) {
        boolean result = false;
        try {
            Object pos = newBlockPos.newInstance(x, y, z);
            Object state = mGetBlockState.invoke(world, pos);
            if (state != null) {
                Object block = mGetBlock.invoke(state);
                result = block != null && (Boolean) mIsOpaque.invoke(block);
            }
        } catch (Throwable ignored) {
            // chunk changing under us: treat as see-through
        }
        return result;
    }
}
