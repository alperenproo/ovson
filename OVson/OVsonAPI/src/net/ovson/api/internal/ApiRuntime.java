package net.ovson.api.internal;

import net.ovson.api.event.*;
import net.ovson.api.event.input.MouseEvent;
import net.ovson.api.event.player.*;
import net.ovson.api.event.render.PostRenderEntityEvent;
import net.ovson.api.event.render.PreRenderEntityEvent;
import net.ovson.api.event.render.Render3DEvent;
import net.ovson.api.event.render.RenderEntityEvent;
import net.ovson.api.event.render.ScreenRenderEvent;
import net.ovson.api.event.world.ScoreboardEvent;
import net.ovson.api.event.world.WorldJoinEvent;
import net.ovson.api.event.world.WorldLeaveEvent;
import net.ovson.api.hooks.Hook;
import net.ovson.api.hooks.HookCall;
import net.ovson.api.hooks.HookManager;
import net.ovson.api.ui.Hud;
import net.ovson.api.ui.Screen;
import net.ovson.api.model.Entity;
import net.ovson.api.model.MovementInput;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.concurrent.atomic.AtomicInteger;

/**
 * Drives the API once per rendered frame (called from OVson's native render
 * hook on the client thread): runs queued main-thread tasks, posts tick,
 * render and state-change events, and keeps the packet hook installed.
 *
 * Internal: not part of the plugin API.
 */
public final class ApiRuntime {
    private ApiRuntime() {}

    private static final AtomicInteger scroll = new AtomicInteger();

    static {
        EventBus.internalObserver = e -> {
            if (e instanceof MouseEvent) scroll.addAndGet(((MouseEvent) e).getScroll());
        };
    }

    public static int takeScroll() {
        return scroll.getAndSet(0);
    }

    // ---------------------------------------------------------------- state

    private static Object lastScreen;
    private static Object lastWorld;
    private static final Set<Integer> knownEntities = new HashSet<>();
    private static boolean wasOnGround = true;
    private static float lastHealth = -1f;
    private static int lastFood = -1;
    private static float lastSaturation = -1f;
    private static List<String> lastScoreboard = new ArrayList<>();

    private static boolean has(Class<? extends Event> c) {
        return EventBus.getInstance().hasListeners(c);
    }

    private static void post(Event e) {
        EventBus.getInstance().post(e);
    }

    // ---------------------------------------------------------------- frame

    /** Entry point, called by the native render hook every frame. */
    public static void onFrame() {
        try {
            Game.markMainThread();
            Game.drainMainQueue();
            Gpu.collect();
            PacketHook.ensureInstalled();

            Object mc = Game.mc();
            if (mc == null) return;
            float pt = Game.partialTicks();

            // game ticks that ran during this frame
            int ticks = Math.min(Mc.getInt(Game.timer(), Game.TIMER, "elapsedTicks"), 10);
            for (int i = 0; i < ticks; i++) onTick();

            checkScreen(mc, pt);
            checkWorld();

            int scale = guiScale(mc);
            cachedScale = scale;
            Object world = Game.world();
            if (world != null) updateCamera(mc, scale);
            installWorldHook();
            updateEntityHook();
            // 3D normally runs inside world rendering (WorldRenderHook); this
            // is the fallback when that hook is not installed.
            if (!renderedInWorld && world != null && Game.player() != null && wants3D()) {
                reportFallback();
                if (NativeRender.begin3D(pt)) {
                    try {
                        post3D(pt);
                    } finally {
                        NativeRender.end3D();
                        GlCache.restore();
                    }
                }
            }
            renderedInWorld = false;
            cameraLive = false;

            boolean hud = Hud.wantsFrame();
            if (hud || has(Render2DEvent.class)) {
                NativeRender.begin2D(scale);
                try {
                    if (has(Render2DEvent.class)) post(new Render2DEvent(pt));
                    if (hud) Hud.render();
                } finally {
                    NativeRender.end2D();
                    GlCache.restore();
                }
            }
            if (Screen.anyOpen()) {
                int[] m = net.ovson.api.input.KeybindAPI.getMousePosition();
                NativeRender.begin2D(scale);
                try {
                    Screen.renderCurrent(m[0] / scale, m[1] / scale, pt);
                } finally {
                    NativeRender.end2D();
                    GlCache.restore();
                }
            }
        } catch (Throwable t) {
            Mc.debug("ApiRuntime.onFrame failed: " + t);
        }
    }

    private static volatile int cachedScale = 2;

    /** Current Minecraft GUI scale (window pixels per GUI unit). */
    public static int guiScale() {
        return cachedScale;
    }

    /** The Minecraft ItemStack behind an API ItemStack (internal). */
    public static Object handleOf(net.ovson.api.model.ItemStack s) {
        return s == null ? null : s.getMinecraftStack();
    }

    private static final float[] MV = new float[16];
    private static final float[] PROJ = new float[16];

    /** Hands the camera of the last world frame to the native renderer. */
    private static void updateCamera(Object mc, int scale) {
        if (cameraLive) {  // taken inside world rendering this frame: always right
            NativeRender.setCamera(null, null, 0, 0, 0, scale);
            reportCamera();
            return;
        }
        Object mvBuf = Mc.getStatic("net.minecraft.client.renderer.ActiveRenderInfo", "MODELVIEW");
        Object pBuf = Mc.getStatic("net.minecraft.client.renderer.ActiveRenderInfo", "PROJECTION");
        if (!(mvBuf instanceof java.nio.FloatBuffer) || !(pBuf instanceof java.nio.FloatBuffer)) return;
        java.nio.FloatBuffer a = (java.nio.FloatBuffer) mvBuf, b = (java.nio.FloatBuffer) pBuf;
        if (a.capacity() < 16 || b.capacity() < 16) return;
        for (int i = 0; i < 16; i++) {
            MV[i] = a.get(i);
            PROJ[i] = b.get(i);
        }
        Object rm = Mc.call(mc, Game.MINECRAFT, "getRenderManager",
                "()Lnet/minecraft/client/renderer/entity/RenderManager;");
        String rmc = "net.minecraft.client.renderer.entity.RenderManager";
        NativeRender.setCamera(MV, PROJ, Mc.getDouble(rm, rmc, "viewerPosX"), Mc.getDouble(rm, rmc, "viewerPosY"),
                Mc.getDouble(rm, rmc, "viewerPosZ"), scale);
    }

    /** The native renderer already has this frame's camera (see onWorldRender). */
    private static boolean cameraLive;
    private static boolean cameraReported;

    private static void reportCamera() {
        if (cameraReported) return;
        cameraReported = true;
        Object b = Mc.getStatic("net.minecraft.client.renderer.ActiveRenderInfo", "PROJECTION");
        boolean filled = false;
        if (b instanceof java.nio.FloatBuffer) {
            java.nio.FloatBuffer f = (java.nio.FloatBuffer) b;
            for (int i = 0; i < f.limit(); i++) filled |= f.get(i) != 0;
        }
        Mc.debug("camera is read inside world rendering; ActiveRenderInfo is " + (filled ? "filled" : "EMPTY on this client"));
    }

    /** Called when OVson is uninjected. */
    public static void shutdown() {
        PacketHook.uninstall();
        HookManager.shutdown();
        Screen.shutdown();
        setWorldHookListener(null);
        worldHookField = null;
        worldHookTries = 30;  // no new lookups after uninject
    }

    // ------------------------------------------------------ entity render

    private static Hook entityHook;

    /** Minecraft's entity rendering is only hooked while a plugin listens to RenderEntityEvent. */
    private static void updateEntityHook() {
        boolean wanted = has(RenderEntityEvent.class);
        if (wanted == (entityHook != null)) return;
        if (wanted) {
            entityHook = HookManager.addInternal("net.minecraft.client.renderer.entity.RenderManager", "doRenderEntity",
                    "(Lnet/minecraft/entity/Entity;DDDFFZ)Z", ApiRuntime::onRenderEntity);
        } else {
            entityHook.remove();
            entityHook = null;
        }
    }

    private static void onRenderEntity(HookCall call) {
        Entity entity = Game.toApi(call.getArg(0));
        if (entity == null) return;
        RenderEntityEvent e = new RenderEntityEvent(entity);
        post(e);
        if (e.isCancelled()) call.cancel();
    }

    // ------------------------------------------------------- world render

    private static volatile boolean renderedInWorld;
    private static java.lang.reflect.Field worldHookField;
    /** When to look for the hook again; it may be defined after the API starts. */
    private static long worldHookNextTry;
    private static int worldHookTries;
    private static boolean reportedInWorld, reportedFallback;
    private static long fallbackSince;

    private static boolean wants3D() {
        return has(Render3DEvent.class) || has(PreRenderEntityEvent.class) || has(PostRenderEntityEvent.class);
    }

    private static void post3D(float pt) {
        if (has(Render3DEvent.class)) post(new Render3DEvent(pt));
        if (has(PreRenderEntityEvent.class) || has(PostRenderEntityEvent.class)) {
            for (Object e : Game.loadedEntities()) {
                Entity api = Game.toApi(e);
                if (api == null) continue;
                PreRenderEntityEvent pre = new PreRenderEntityEvent(api);
                post(pre);
                if (!pre.isCancelled()) post(new PostRenderEntityEvent(api));
            }
        }
    }

    /**
     * Connects to the WorldRenderHook OVson injected into EntityRenderer. The
     * hook class lives in Minecraft's class loader, so it is looked up there.
     */
    private static void installWorldHook() {
        if (worldHookField != null) return;
        long now = System.currentTimeMillis();
        // looked up again every 2 s for a minute: OVson may define the hook
        // after the API started
        if (now < worldHookNextTry || worldHookTries >= 30) return;
        worldHookNextTry = now + 2000;
        worldHookTries++;
        Class<?> er = Mc.cls("net.minecraft.client.renderer.EntityRenderer");
        if (er == null) {
            Mc.debug("world render hook: EntityRenderer not found yet");
            return;
        }
        try {
            Class<?> hook = Class.forName("net.ovson.api.hook.WorldRenderHook", true, er.getClassLoader());
            worldHookField = hook.getField("listener");
            setWorldHookListener((java.util.function.Consumer<Float>) ApiRuntime::onWorldRender);
            Mc.debug("world render hook connected (try " + worldHookTries + ")");
        } catch (Throwable t) {
            if (worldHookTries >= 30)
                Mc.debug("world render hook not available (3D falls back to end of frame, no depth): " + t);
        }
    }

    /** Hook calls so far, -1 when unknown. */
    private static long worldHookCalls() {
        try {
            return worldHookField == null ? -1 : worldHookField.getDeclaringClass().getField("calls").getLong(null);
        } catch (Throwable t) {
            return -1;
        }
    }

    /** Logs once when 3D keeps being drawn at the end of the frame (blocks do not hide it there). */
    private static void reportFallback() {
        long now = System.currentTimeMillis();
        if (fallbackSince == 0) fallbackSince = now;
        if (reportedFallback || now - fallbackSince < 5000) return;
        reportedFallback = true;
        Mc.debug("3D is drawn at the end of the frame, without the world's depth: hook "
                + (worldHookField != null ? "connected" : "not connected") + ", hook calls " + worldHookCalls());
    }

    private static void setWorldHookListener(java.util.function.Consumer<Float> l) {
        try {
            if (worldHookField != null) worldHookField.set(null, l);
        } catch (Throwable ignored) {}
    }

    /** Called by WorldRenderHook inside world rendering (depth buffer live). */
    private static void onWorldRender(Float partialTicks) {
        float pt = partialTicks == null ? Game.partialTicks() : partialTicks;
        Game.markMainThread();
        renderedInWorld = true;
        fallbackSince = 0;
        boolean draw = wants3D();
        if (!draw && !has(Render2DEvent.class) || Game.player() == null) return;
        if (draw && !reportedInWorld) {
            reportedInWorld = true;
            Mc.debug("3D is drawn inside world rendering (depth live)");
        }
        Object rm = Mc.call(Game.mc(), Game.MINECRAFT, "getRenderManager",
                "()Lnet/minecraft/client/renderer/entity/RenderManager;");
        String rmc = "net.minecraft.client.renderer.entity.RenderManager";
        if (NativeRender.begin3DWorld(Mc.getDouble(rm, rmc, "viewerPosX"), Mc.getDouble(rm, rmc, "viewerPosY"),
                Mc.getDouble(rm, rmc, "viewerPosZ"))) {
            cameraLive = true;
            try {
                if (draw) post3D(pt);
            } catch (Throwable t) {
                Mc.debug("Render3DEvent failed: " + t);
            } finally {
                NativeRender.end3D();
                GlCache.restore();
            }
        }
    }

    // ----------------------------------------------------------------- tick

    private static void onTick() {
        post(new TickEvent());
        net.ovson.api.util.Scheduler.tick();
        Object player = Game.player();
        if (player == null || Game.world() == null) return;

        if (has(WorldJoinEvent.class) || has(WorldLeaveEvent.class)) trackEntities();

        // input: plugins may read/adjust the movement input of this tick
        Object input = Game.movementInput();
        if (input != null && (has(PrePlayerInputEvent.class) || has(PostPlayerInputEvent.class))) {
            MovementInput mi = new MovementInput(
                    Mc.getFloat(input, Game.MOVEMENT_INPUT, "moveForward"),
                    Mc.getFloat(input, Game.MOVEMENT_INPUT, "moveStrafe"),
                    Mc.getBool(input, Game.MOVEMENT_INPUT, "jump"),
                    Mc.getBool(input, Game.MOVEMENT_INPUT, "sneak"));
            post(new PrePlayerInputEvent(mi));
            Mc.set(input, Game.MOVEMENT_INPUT, "moveForward", mi.forward);
            Mc.set(input, Game.MOVEMENT_INPUT, "moveStrafe", mi.strafe);
            Mc.set(input, Game.MOVEMENT_INPUT, "jump", mi.jump);
            Mc.set(input, Game.MOVEMENT_INPUT, "sneak", mi.sneak);
            post(new PostPlayerInputEvent());
        }

        // jump: left the ground with jump-like upward motion
        boolean ground = Mc.getBool(player, Game.ENTITY, "onGround");
        double my = Mc.getDouble(player, Game.ENTITY, "motionY");
        if (wasOnGround && !ground && my > 0.3 && has(JumpEvent.class)) {
            JumpEvent j = new JumpEvent((float) my);
            post(j);
            if (j.isCancelled()) {
                Mc.set(player, Game.ENTITY, "motionY", 0.0);
            } else if (j.getMotionY() != (float) my) {
                Mc.set(player, Game.ENTITY, "motionY", (double) j.getMotionY());
            }
        }
        wasOnGround = ground;

        if (has(PlayerMoveEvent.class)) {
            double mx = Mc.getDouble(player, Game.ENTITY, "motionX");
            double mz = Mc.getDouble(player, Game.ENTITY, "motionZ");
            double my2 = Mc.getDouble(player, Game.ENTITY, "motionY");
            PlayerMoveEvent m = new PlayerMoveEvent(mx, my2, mz);
            post(m);
            if (m.getMotionX() != mx) Mc.set(player, Game.ENTITY, "motionX", m.getMotionX());
            if (m.getMotionY() != my2) Mc.set(player, Game.ENTITY, "motionY", m.getMotionY());
            if (m.getMotionZ() != mz) Mc.set(player, Game.ENTITY, "motionZ", m.getMotionZ());
        }

        // health / food
        float health = Mc.getFloat0(Mc.call(player, Game.LIVING, "getHealth", "()F"));
        if (lastHealth >= 0 && health < lastHealth && has(DamageEvent.class)) {
            post(new DamageEvent(lastAttacker(player), lastHealth - health));
        }
        lastHealth = health;
        Object fs = Mc.call(player, Game.PLAYER, "getFoodStats", "()Lnet/minecraft/util/FoodStats;");
        int food = Mc.getInt0(Mc.call(fs, "net.minecraft.util.FoodStats", "getFoodLevel", "()I"));
        float sat = Mc.getFloat0(Mc.call(fs, "net.minecraft.util.FoodStats", "getSaturationLevel", "()F"));
        if (lastFood >= 0 && (food != lastFood || sat != lastSaturation) && has(FoodEvent.class)) {
            post(new FoodEvent(food, sat));
        }
        lastFood = food;
        lastSaturation = sat;

        if (has(ScoreboardEvent.class)) {
            List<String> lines = net.ovson.api.world.WorldAPI.getScoreboardLines();
            if (lines != null && !lines.equals(lastScoreboard)) {
                lastScoreboard = new ArrayList<>(lines);
                String title = "";
                try {
                    title = net.ovson.api.world.ScoreboardAPI.getObjectiveTitle();
                } catch (Throwable ignored) {}
                post(new ScoreboardEvent(title, new ArrayList<>(lines)));
            }
        }
    }

    /** Closest other player swinging within 6 blocks, as a best guess of who hit you. */
    private static Entity lastAttacker(Object self) {
        net.ovson.api.model.Vec3 me = Game.position(self);
        int selfId = Game.entityId(self);
        Object best = null;
        double bestD = 36.0;
        for (Object e : Game.playerEntities()) {
            if (Game.entityId(e) == selfId) continue;
            double d = Game.position(e).distanceToSq(me);
            if (d < bestD) {
                bestD = d;
                best = e;
            }
        }
        return Game.toApi(best);
    }

    private static void trackEntities() {
        Set<Integer> now = new HashSet<>();
        for (Object e : Game.loadedEntities()) {
            int id = Game.entityId(e);
            now.add(id);
            if (!knownEntities.contains(id) && has(WorldJoinEvent.class)) post(new WorldJoinEvent(new Entity(id)));
        }
        if (has(WorldLeaveEvent.class)) {
            for (int id : knownEntities) {
                if (!now.contains(id)) post(new WorldLeaveEvent(new Entity(id)));
            }
        }
        knownEntities.clear();
        knownEntities.addAll(now);
    }

    // --------------------------------------------------------- gui / world

    private static String screenName(Object screen) {
        if (screen == null) return "";
        String n = PacketNames.mcpClassName(screen.getClass());
        if (n == null) n = screen.getClass().getName();
        return n.substring(n.lastIndexOf('.') + 1);
    }

    private static void checkScreen(Object mc, float pt) {
        Object screen = Game.currentScreen();
        if (screen != lastScreen) {
            Object old = lastScreen;
            lastScreen = screen;
            if (old != null && has(GuiCloseEvent.class)) post(new GuiCloseEvent(screenName(old)));
            if (screen != null && has(GuiOpenEvent.class)) {
                GuiOpenEvent e = new GuiOpenEvent(screenName(screen), true);
                post(e);
                if (e.isCancelled()) {
                    Mc.call(mc, Game.MINECRAFT, "displayGuiScreen", "(Lnet/minecraft/client/gui/GuiScreen;)V", (Object) null);
                    lastScreen = null;
                    screen = null;
                }
            }
        }
        if (screen != null && has(ScreenRenderEvent.class)) {
            int[] m = net.ovson.api.input.KeybindAPI.getMousePosition();
            int scale = guiScale(mc);
            post(new ScreenRenderEvent(screenName(screen), m[0] / scale, m[1] / scale, pt));
        }
    }

    /** Minecraft's GUI scale factor (same rule as ScaledResolution). */
    private static int guiScale(Object mc) {
        int w = Mc.getInt(mc, Game.MINECRAFT, "displayWidth");
        int h = Mc.getInt(mc, Game.MINECRAFT, "displayHeight");
        Object gs = Game.settings();
        int setting = 0;
        try {
            java.lang.reflect.Field f = Mc.field(Game.GAME_SETTINGS, "guiScale");
            if (f != null) setting = f.getInt(gs);
        } catch (Throwable ignored) {}
        int max = setting == 0 ? 1000 : setting;
        int scale = 1;
        while (scale < max && w / (scale + 1) >= 320 && h / (scale + 1) >= 240) scale++;
        return Math.max(1, scale);
    }

    private static void checkWorld() {
        Object world = Game.world();
        if (world == lastWorld) return;
        Object old = lastWorld;
        lastWorld = world;
        knownEntities.clear();
        lastHealth = -1f;
        lastFood = -1;
        lastScoreboard = new ArrayList<>();
        if (old != null && world == null) {
            boolean fired = PacketHook.consumeDisconnectFlag();
            if (!fired && has(DisconnectEvent.class)) post(new DisconnectEvent(""));
        }
    }
}
