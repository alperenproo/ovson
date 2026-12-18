package net.ovson.api.internal;

import net.ovson.api.event.ChatSendEvent;
import net.ovson.api.event.ChatTabCompleteEvent;
import net.ovson.api.event.DisconnectEvent;
import net.ovson.api.event.EventBus;
import net.ovson.api.event.PlayerJoinEvent;
import net.ovson.api.event.ServerSwitchEvent;
import net.ovson.api.event.network.PacketReceiveEvent;
import net.ovson.api.event.network.PacketSendEvent;
import net.ovson.api.event.player.*;
import net.ovson.api.event.world.ExplosionEvent;
import net.ovson.api.event.world.SoundEvent;
import net.ovson.api.event.world.TitleEvent;
import net.ovson.api.model.PlayerState;
import net.ovson.api.model.Vec3;
import net.ovson.api.player.PlayerAPI;

import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;

/**
 * Netty handler placed in front of Minecraft's "packet_handler" that turns
 * packets into API events. Built as a dynamic proxy so the API does not
 * need netty at compile time.
 *
 * Packet events run on the <b>network thread</b>. Use
 * Async.runOnMainThread for game changes from them.
 */
public final class PacketHook {
    private PacketHook() {}

    static final String NAME = "ovson_api";
    private static final String CL = "net.minecraft.network.play.client.";
    private static final String SV = "net.minecraft.network.play.server.";

    private static final Set<Object> SKIP = Collections.synchronizedSet(Collections.newSetFromMap(new IdentityHashMap<>()));
    private static volatile Object installedChannel;
    private static volatile boolean disconnectFired;

    // ---- fake lag (SpoofAPI) ----
    private static volatile int fakeLagMs;
    private static final java.util.concurrent.atomic.AtomicInteger choked = new java.util.concurrent.atomic.AtomicInteger();

    public static void setFakeLag(int ms) {
        fakeLagMs = Math.max(0, Math.min(5000, ms));
    }

    public static int getFakeLag() {
        return fakeLagMs;
    }

    public static int chokedCount() {
        return choked.get();
    }

    /** The next send of this exact packet object fires no events. */
    public static void skipNext(Object packet) {
        if (packet != null) SKIP.add(packet);
    }

    static boolean consumeDisconnectFlag() {
        boolean f = disconnectFired;
        disconnectFired = false;
        return f;
    }

    // ------------------------------------------------------------- install

    private static Object channel() {
        return Mc.get(Game.networkManager(), Game.NETWORK_MANAGER, "channel");
    }

    private static Object call(Object target, String name, Class<?>[] types, Object... args) {
        try {
            Method m = findPublic(target.getClass(), name, types);
            return m == null ? null : m.invoke(target, args);
        } catch (Throwable t) {
            return null;
        }
    }

    private static Method findPublic(Class<?> c, String name, Class<?>[] types) {
        for (Class<?> i : allInterfaces(c)) {
            try {
                return i.getMethod(name, types);
            } catch (Throwable ignored) {}
        }
        return null;
    }

    private static java.util.List<Class<?>> allInterfaces(Class<?> c) {
        java.util.List<Class<?>> out = new java.util.ArrayList<>();
        for (Class<?> k = c; k != null; k = k.getSuperclass()) {
            for (Class<?> i : k.getInterfaces()) collect(i, out);
        }
        return out;
    }

    private static void collect(Class<?> i, java.util.List<Class<?>> out) {
        if (out.contains(i)) return;
        out.add(i);
        for (Class<?> p : i.getInterfaces()) collect(p, out);
    }

    /** Puts the handler into the current connection (cheap when already there). */
    static void ensureInstalled() {
        Object ch = channel();
        if (ch == null || ch == installedChannel) return;
        try {
            Object pipeline = call(ch, "pipeline", new Class<?>[0]);
            if (pipeline == null) return;
            Object existing = call(pipeline, "get", new Class<?>[]{String.class}, NAME);
            if (existing != null) {
                if (isOurs(existing)) {
                    installedChannel = ch;
                    return;
                }
                // left behind by an earlier injection into the same game: it feeds that
                // (dead) API copy, so replace it with ours
                call(pipeline, "remove", new Class<?>[]{String.class}, NAME);
                Mc.debug("packet hook: replaced a stale handler from an earlier injection");
            }
            if (call(pipeline, "get", new Class<?>[]{String.class}, "packet_handler") == null) {
                Mc.debug("packet hook: no 'packet_handler' in pipeline");
                return;
            }
            ClassLoader nettyLoader = pipeline.getClass().getClassLoader();
            Class<?> handlerI = Class.forName("io.netty.channel.ChannelHandler", false, nettyLoader);
            Class<?> inI = Class.forName("io.netty.channel.ChannelInboundHandler", false, nettyLoader);
            Class<?> outI = Class.forName("io.netty.channel.ChannelOutboundHandler", false, nettyLoader);
            Object handler = Proxy.newProxyInstance(nettyLoader, new Class<?>[]{inI, outI}, new Handler());
            // through the public ChannelPipeline interface: on Lunar the pipeline's own class is not accessible
            Method addBefore = findPublic(pipeline.getClass(), "addBefore", new Class<?>[]{String.class, String.class, handlerI});
            if (addBefore == null) {
                Mc.debug("packet hook: ChannelPipeline.addBefore not found");
                return;
            }
            addBefore.invoke(pipeline, "packet_handler", NAME, handler);
            installedChannel = ch;
        } catch (Throwable t) {
            Mc.debug("packet hook install failed: " + t);
        }
    }

    /** Whether the handler in the pipeline was made by this copy of the API (not an earlier injection's). */
    private static boolean isOurs(Object handler) {
        try {
            return Proxy.isProxyClass(handler.getClass()) && Proxy.getInvocationHandler(handler) instanceof Handler;
        } catch (Throwable t) {
            return false;
        }
    }

    /** Removes the handler (on uninject). */
    static void uninstall() {
        Object ch = installedChannel;
        installedChannel = null;
        if (ch == null) return;
        try {
            Object pipeline = call(ch, "pipeline", new Class<?>[0]);
            if (pipeline != null && call(pipeline, "get", new Class<?>[]{String.class}, NAME) != null) {
                call(pipeline, "remove", new Class<?>[]{String.class}, NAME);
            }
        } catch (Throwable t) {
            Mc.debug("packet hook uninstall failed: " + t);
        }
    }

    // ------------------------------------------------------------- handler

    private static final class Handler implements InvocationHandler {
        private final Map<String, Method> ctxMethods = new ConcurrentHashMap<>();

        private Method ctxMethod(Object ctx, String name, int argc) {
            String key = name + "/" + argc;
            Method m = ctxMethods.get(key);
            if (m == null) {
                for (Class<?> i : allInterfaces(ctx.getClass())) {
                    for (Method cand : i.getMethods()) {
                        if (cand.getName().equals(name) && cand.getParameterCount() == argc) {
                            m = cand;
                            break;
                        }
                    }
                    if (m != null) break;
                }
                if (m != null) ctxMethods.put(key, m);
            }
            return m;
        }

        /** Sends the packet `lag` ms later on the channel's event loop (keeps order). */
        private boolean delay(Object ctx, Object msg, Object promise, int lag) {
            Object exec = call(ctx, "executor", new Class<?>[0]);
            if (exec == null) return false;
            Method schedule = findPublic(exec.getClass(), "schedule",
                    new Class<?>[]{Runnable.class, long.class, java.util.concurrent.TimeUnit.class});
            if (schedule == null) return false;
            choked.incrementAndGet();
            Runnable send = () -> {
                choked.decrementAndGet();
                try {
                    forward(ctx, "write", new Object[]{ctx, msg, promise});
                    forward(ctx, "flush", new Object[]{ctx});
                    afterSend(msg);
                } catch (Throwable t) {
                    Mc.debug("fake lag send failed: " + t);
                }
            };
            try {
                schedule.invoke(exec, send, (long) lag, java.util.concurrent.TimeUnit.MILLISECONDS);
                return true;
            } catch (Throwable t) {
                choked.decrementAndGet();
                return false;
            }
        }

        private Object forward(Object ctx, String name, Object[] args) throws Throwable {
            Object[] rest = new Object[args.length - 1];
            System.arraycopy(args, 1, rest, 0, rest.length);
            Method m = ctxMethod(ctx, name, rest.length);
            return m == null ? null : m.invoke(ctx, rest);
        }

        @Override
        public Object invoke(Object proxy, Method method, Object[] args) throws Throwable {
            String n = method.getName();
            if (method.getDeclaringClass() == Object.class) {
                switch (n) {
                    case "equals": return proxy == args[0];
                    case "hashCode": return System.identityHashCode(proxy);
                    default: return "OVsonApiPacketHook";
                }
            }
            if (args == null || args.length == 0) return null;
            Object ctx = args[0];
            switch (n) {
                case "handlerAdded":
                case "handlerRemoved":
                    return null;
                case "channelRead": {
                    Object msg = args[1];
                    boolean keep = true;
                    try {
                        keep = onReceive(msg);
                    } catch (Throwable t) {
                        Mc.debug("receive hook error: " + t);
                    }
                    return keep ? forward(ctx, "fireChannelRead", args) : null;
                }
                case "write": {
                    Object msg = args[1];
                    Object[] out = {msg};
                    boolean keep = true;
                    try {
                        keep = onSend(out);
                    } catch (Throwable t) {
                        Mc.debug("send hook error: " + t);
                    }
                    if (!keep) {
                        call(args[2], "trySuccess", new Class<?>[0]);
                        return null;
                    }
                    args[1] = out[0];
                    final int lag = fakeLagMs;
                    if (lag > 0 && delay(ctx, out[0], args[2], lag)) return null;
                    Object r = forward(ctx, "write", args);
                    try {
                        afterSend(out[0]);
                    } catch (Throwable t) {
                        Mc.debug("post-send hook error: " + t);
                    }
                    return r;
                }
                case "channelRegistered": return forward(ctx, "fireChannelRegistered", args);
                case "channelUnregistered": return forward(ctx, "fireChannelUnregistered", args);
                case "channelActive": return forward(ctx, "fireChannelActive", args);
                case "channelInactive": return forward(ctx, "fireChannelInactive", args);
                case "channelReadComplete": return forward(ctx, "fireChannelReadComplete", args);
                case "userEventTriggered": return forward(ctx, "fireUserEventTriggered", args);
                case "channelWritabilityChanged": return forward(ctx, "fireChannelWritabilityChanged", args);
                case "exceptionCaught": return forward(ctx, "fireExceptionCaught", args);
                default: return forward(ctx, n, args);  // bind, connect, disconnect, close, deregister, read, flush
            }
        }
    }

    private static boolean has(Class<? extends net.ovson.api.event.Event> c) {
        return EventBus.getInstance().hasListeners(c);
    }

    // ------------------------------------------------------------- inbound

    @SuppressWarnings("unchecked")
    private static boolean onReceive(Object packet) {
        if (packet == null) return true;
        EventBus bus = EventBus.getInstance();
        String name = PacketNames.name(packet);
        if (has(PacketReceiveEvent.class)) {
            PacketReceiveEvent e = new PacketReceiveEvent(packet, name);
            bus.post(e);
            if (e.isCancelled()) return false;
        }
        switch (name) {
            case "S45PacketTitle": {
                if (!has(TitleEvent.class)) break;
                Object type = Mc.get(packet, SV + "S45PacketTitle", "type");
                String text = Game.chatText(Mc.get(packet, SV + "S45PacketTitle", "message"), true);
                String t = type instanceof Enum ? ((Enum<?>) type).name() : "";
                if (!t.equals("TITLE") && !t.equals("SUBTITLE")) break;
                TitleEvent e = t.equals("TITLE") ? new TitleEvent(text, null) : new TitleEvent(null, text);
                bus.post(e);
                if (e.isCancelled()) return false;
                break;
            }
            case "S29PacketSoundEffect": {
                if (!has(SoundEvent.class)) break;
                String s = SV + "S29PacketSoundEffect";
                Object sn = Mc.get(packet, s, "soundName");
                SoundEvent e = new SoundEvent(sn == null ? "" : sn.toString(),
                        new Vec3(Mc.getInt(packet, s, "posX") / 8.0, Mc.getInt(packet, s, "posY") / 8.0,
                                Mc.getInt(packet, s, "posZ") / 8.0),
                        Mc.getFloat(packet, s, "soundVolume"), Mc.getInt(packet, s, "soundPitch") / 63.0f);
                bus.post(e);
                if (e.isCancelled()) return false;
                break;
            }
            case "S27PacketExplosion": {
                if (!has(ExplosionEvent.class)) break;
                String s = SV + "S27PacketExplosion";
                bus.post(new ExplosionEvent(new Vec3(Mc.getDouble(packet, s, "posX"), Mc.getDouble(packet, s, "posY"),
                        Mc.getDouble(packet, s, "posZ")), Mc.getFloat(packet, s, "strength")));
                break;
            }
            case "S3APacketTabComplete": {
                if (!has(ChatTabCompleteEvent.class)) break;
                Object m = Mc.get(packet, SV + "S3APacketTabComplete", "matches");
                bus.post(new ChatTabCompleteEvent(m instanceof String[] ? (String[]) m : new String[0]));
                break;
            }
            case "S38PacketPlayerListItem": {
                if (!has(PlayerJoinEvent.class)) break;
                Object action = Mc.get(packet, SV + "S38PacketPlayerListItem", "action");
                if (!(action instanceof Enum) || !((Enum<?>) action).name().equals("ADD_PLAYER")) break;
                Object players = Mc.get(packet, SV + "S38PacketPlayerListItem", "players");
                if (!(players instanceof List)) break;
                for (Object data : (List<Object>) players) {
                    Object profile = Mc.call(data, SV + "S38PacketPlayerListItem$AddPlayerData", "getProfile",
                            "()Lcom/mojang/authlib/GameProfile;");
                    try {
                        Object pn = profile == null ? null : profile.getClass().getMethod("getName").invoke(profile);
                        if (pn != null) bus.post(new PlayerJoinEvent(pn.toString()));
                    } catch (Throwable ignored) {}
                }
                break;
            }
            case "S01PacketJoinGame": {
                if (has(ServerSwitchEvent.class)) bus.post(new ServerSwitchEvent(PlayerAPI.getServerIP()));
                break;
            }
            case "S40PacketDisconnect": {
                disconnectFired = true;
                if (has(DisconnectEvent.class)) {
                    bus.post(new DisconnectEvent(Game.chatText(Mc.get(packet, SV + "S40PacketDisconnect", "reason"), false)));
                }
                break;
            }
            default:
                break;
        }
        return true;
    }

    // ------------------------------------------------------------ outbound

    private static boolean onSend(Object[] holder) {
        Object packet = holder[0];
        if (packet == null) return true;
        if (SKIP.remove(packet)) return true;
        EventBus bus = EventBus.getInstance();
        String name = PacketNames.name(packet);
        if (has(PacketSendEvent.class)) {
            PacketSendEvent e = new PacketSendEvent(packet, name);
            bus.post(e);
            if (e.isCancelled()) return false;
        }

        if (name.equals("C01PacketChatMessage")) {
            if (has(ChatSendEvent.class)) {
                Object m = Mc.get(packet, CL + "C01PacketChatMessage", "message");
                ChatSendEvent e = new ChatSendEvent(m == null ? "" : m.toString());
                bus.post(e);
                if (e.isCancelled()) return false;
            }
        } else if (name.equals("C02PacketUseEntity")) {
            Object action = Mc.get(packet, CL + "C02PacketUseEntity", "action");
            if (action instanceof Enum && ((Enum<?>) action).name().equals("ATTACK")) {
                if (has(PreAttackEvent.class)) {
                    PreAttackEvent pre = new PreAttackEvent();
                    bus.post(pre);
                    if (pre.isCancelled()) return false;
                }
                if (has(AttackEvent.class)) {
                    AttackEvent e = new AttackEvent(Mc.getInt(packet, CL + "C02PacketUseEntity", "entityId"));
                    bus.post(e);
                    if (e.isCancelled()) return false;
                }
            }
        } else if (name.startsWith("C03PacketPlayer")) {
            return onMotion(holder);
        } else if (name.equals("C08PacketPlayerBlockPlacement")) {
            String c = CL + "C08PacketPlayerBlockPlacement";
            int dir = Mc.getInt(packet, c, "placedBlockDirection");
            if (dir == 255) {
                if (has(ItemUseEvent.class)) {
                    ItemUseEvent e = new ItemUseEvent(Game.toApiStack(Mc.get(packet, c, "stack")));
                    bus.post(e);
                    if (e.isCancelled()) return false;
                }
            } else if (has(BlockInteractEvent.class)) {
                Object face = Mc.callStatic(Game.FACING, "getFront", "(I)Lnet/minecraft/util/EnumFacing;", dir);
                BlockInteractEvent e = new BlockInteractEvent(Game.fromBlockPos(Mc.get(packet, c, "position")), Game.facingName(face));
                bus.post(e);
                if (e.isCancelled()) return false;
            }
        } else if (name.equals("C07PacketPlayerDigging")) {
            String c = CL + "C07PacketPlayerDigging";
            Object status = Mc.get(packet, c, "status");
            if (status instanceof Enum && ((Enum<?>) status).name().equals("START_DESTROY_BLOCK") && has(BlockInteractEvent.class)) {
                BlockInteractEvent e = new BlockInteractEvent(Game.fromBlockPos(Mc.get(packet, c, "position")),
                        Game.facingName(Mc.get(packet, c, "facing")));
                bus.post(e);
                if (e.isCancelled()) return false;
            }
        } else if (name.equals("C0BPacketEntityAction")) {
            Object action = Mc.get(packet, CL + "C0BPacketEntityAction", "action");
            String a = action instanceof Enum ? ((Enum<?>) action).name() : "";
            if ((a.equals("START_SNEAKING") || a.equals("STOP_SNEAKING")) && has(SneakEvent.class)) {
                SneakEvent e = new SneakEvent(a.startsWith("START"));
                bus.post(e);
                if (e.isCancelled()) return false;
            } else if ((a.equals("START_SPRINTING") || a.equals("STOP_SPRINTING")) && has(SprintEvent.class)) {
                SprintEvent e = new SprintEvent(a.startsWith("START"));
                bus.post(e);
                if (e.isCancelled()) return false;
            }
        }
        return true;
    }

    private static boolean onMotion(Object[] holder) {
        Object packet = holder[0];
        String c = CL + "C03PacketPlayer";
        EventBus bus = EventBus.getInstance();
        boolean moving = Mc.getBool(packet, c, "moving");
        boolean rotating = Mc.getBool(packet, c, "rotating");
        Object player = Game.player();
        double x = moving ? Mc.getDouble(packet, c, "x") : Mc.getDouble(player, Game.ENTITY, "posX");
        double y = moving ? Mc.getDouble(packet, c, "y") : Mc.getDouble(player, Game.ENTITY, "posY");
        double z = moving ? Mc.getDouble(packet, c, "z") : Mc.getDouble(player, Game.ENTITY, "posZ");
        float yaw = rotating ? Mc.getFloat(packet, c, "yaw") : Mc.getFloat(player, Game.PLAYER_SP, "lastReportedYaw");
        float pitch = rotating ? Mc.getFloat(packet, c, "pitch") : Mc.getFloat(player, Game.PLAYER_SP, "lastReportedPitch");
        boolean ground = Mc.getBool(packet, c, "onGround");

        // UpdateEvent (pre): yaw / pitch / onGround a handler changes are sent,
        // exactly like changes made in PreMotionEvent (which runs after it).
        float sendYaw = yaw, sendPitch = pitch;
        boolean sendGround = ground;
        if (has(UpdateEvent.class)) {
            UpdateEvent u = new UpdateEvent(true, yaw, pitch, ground);
            bus.post(u);
            if (u.isCancelled()) return false;
            sendYaw = u.yaw;
            sendPitch = u.pitch;
            sendGround = u.onGround;
        }
        boolean updateChanged = sendYaw != yaw || sendPitch != pitch || sendGround != ground;
        if (!has(PreMotionEvent.class) && !updateChanged) return true;

        PlayerState st = new PlayerState(x, y, z, sendYaw, sendPitch, sendGround,
                Mc.getBool0(Mc.call(player, Game.ENTITY, "isSprinting", "()Z")),
                Mc.getBool0(Mc.call(player, Game.ENTITY, "isSneaking", "()Z")));
        if (has(PreMotionEvent.class)) bus.post(new PreMotionEvent(st));

        boolean posChanged = st.x != x || st.y != y || st.z != z;
        boolean rotChanged = st.yaw != yaw || st.pitch != pitch;
        boolean needPos = moving || posChanged;
        boolean needRot = rotating || rotChanged;
        if ((posChanged && !moving) || (rotChanged && !rotating)) {
            // the packet kind cannot carry the change: send the matching kind
            Object replacement;
            if (needPos && needRot) {
                replacement = Mc.construct(c + "$C06PacketPlayerPosLook", "(DDDFFZ)V", st.x, st.y, st.z, st.yaw, st.pitch, st.onGround);
            } else if (needPos) {
                replacement = Mc.construct(c + "$C04PacketPlayerPosition", "(DDDZ)V", st.x, st.y, st.z, st.onGround);
            } else {
                replacement = Mc.construct(c + "$C05PacketPlayerLook", "(FFZ)V", st.yaw, st.pitch, st.onGround);
            }
            if (replacement != null) holder[0] = replacement;
        } else {
            if (moving) {
                Mc.set(packet, c, "x", st.x);
                Mc.set(packet, c, "y", st.y);
                Mc.set(packet, c, "z", st.z);
            }
            if (rotating) {
                Mc.set(packet, c, "yaw", st.yaw);
                Mc.set(packet, c, "pitch", st.pitch);
            }
            Mc.set(packet, c, "onGround", st.onGround);
        }
        return true;
    }

    private static void afterSend(Object packet) {
        if (packet == null) return;
        String name = PacketNames.name(packet);
        EventBus bus = EventBus.getInstance();
        if (name.startsWith("C03PacketPlayer")) {
            if (has(PostMotionEvent.class)) bus.post(new PostMotionEvent());
            if (has(UpdateEvent.class)) {
                String c = CL + "C03PacketPlayer";
                bus.post(new UpdateEvent(false, Mc.getFloat(packet, c, "yaw"), Mc.getFloat(packet, c, "pitch"),
                        Mc.getBool(packet, c, "onGround")));
            }
        } else if (name.equals("C02PacketUseEntity") && has(PostAttackEvent.class)) {
            Object action = Mc.get(packet, CL + "C02PacketUseEntity", "action");
            if (action instanceof Enum && ((Enum<?>) action).name().equals("ATTACK")) {
                int id = Mc.getInt(packet, CL + "C02PacketUseEntity", "entityId");
                bus.post(new PostAttackEvent(new net.ovson.api.model.Entity(id)));
            }
        }
    }
}
