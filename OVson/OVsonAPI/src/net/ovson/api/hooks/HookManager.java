package net.ovson.api.hooks;

import net.ovson.api.PluginManager;
import net.ovson.api.hook.TransformerRegistry;
import net.ovson.api.internal.Mc;
import org.objectweb.asm.Type;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.function.ObjIntConsumer;

/** Installs and runs the hooks of {@link Hooks}. Internal. */
public final class HookManager {
    private HookManager() {}

    private static final int MAX_FAILURES = 10;
    private static final String BRIDGE = "net.ovson.api.hook.HookBridge";
    private static final Hook[] NONE = {};

    /** One hooked method. */
    static final class Target {
        final int id;
        final Method method;
        final Class<?> owner;
        final String desc;
        final Class<?>[] params;
        final Class<?> result;
        volatile Hook[] before = NONE, after = NONE;
        volatile String error;
        volatile boolean hasBefore, hasAfter;  // the calls in the game's code right now

        Target(int id, Method m) {
            this.id = id;
            this.method = m;
            this.owner = m.getDeclaringClass();
            this.desc = Type.getMethodDescriptor(m);
            this.params = m.getParameterTypes();
            this.result = m.getReturnType();
        }

        boolean isInstalled(Hook h) {
            return (h.before ? hasBefore : hasAfter) && Arrays.asList(h.before ? before : after).contains(h);
        }

        boolean upToDate() {
            return hasBefore == before.length > 0 && hasAfter == after.length > 0;
        }
    }

    // Changes are made under the class lock. The transformer and dispatch()
    // run on any thread, also while classes load: they only read the volatile
    // and concurrent fields and never take the lock.
    private static volatile Target[] targets = {};
    private static final Map<Method, Target> BY_METHOD = new HashMap<>();
    /** Runtime class name -> its targets, for the transformer. */
    private static final Map<String, List<Target>> BY_CLASS = new ConcurrentHashMap<>();
    private static final Set<ClassLoader> BRIDGED = new HashSet<>();
    private static final Set<Field> HANDLERS = new HashSet<>();
    private static boolean ready;

    /** Called by OVson when classes can be changed: installs the hooks made before that. */
    public static synchronized void ready() {
        if (ready) return;
        TransformerRegistry.register(HookManager::transform);
        ready = true;
        Set<Class<?>> classes = new LinkedHashSet<>();
        for (Target t : targets) classes.add(t.owner);
        for (Class<?> c : classes) update(c);
    }

    /** A before hook of OVson itself. */
    public static Hook addInternal(String cls, String name, String desc, HookHandler handler) {
        return add(HookManager.class.getClassLoader(), cls, name, desc, true, handler);
    }

    static synchronized Hook add(ClassLoader owner, String cls, String name, String desc, boolean before,
                                 HookHandler handler) {
        if (handler == null) throw new IllegalArgumentException("handler is null");
        Class<?> c = Mc.cls(cls);
        Method m = null;
        String problem = null;
        if (c == null) {
            problem = "class not found";
        } else if (c.getClassLoader() == null || c.getName().startsWith("net.ovson.")) {
            problem = "classes of Java and OVson cannot be hooked";
        } else if ((m = Mc.method(cls, name, desc)) == null) {
            problem = "method not found";
        } else if (m.getDeclaringClass() != c) {
            String d = Mc.mcpName(m.getDeclaringClass().getName());
            problem = "the method is inherited, hook it in " + (d != null ? d : m.getDeclaringClass().getName());
        } else if (Modifier.isAbstract(m.getModifiers()) || Modifier.isNative(m.getModifiers())) {
            problem = "abstract and native methods have no code to hook";
        }
        if (problem != null) {
            Mc.debug("hook " + cls + "#" + name + desc + " of " + nameOf(owner) + ": " + problem);
            return new Hook(owner, null, before, handler, problem);
        }
        Target t = BY_METHOD.get(m);
        if (t == null) {
            t = new Target(targets.length, m);
            BY_METHOD.put(m, t);
            Target[] more = Arrays.copyOf(targets, targets.length + 1);
            more[t.id] = t;
            targets = more;
            List<Target> list = new ArrayList<>(BY_CLASS.getOrDefault(c.getName(), new ArrayList<>()));
            list.add(t);
            BY_CLASS.put(c.getName(), list);
        }
        Hook hook = new Hook(owner, t, before, handler, null);
        Hook[] old = before ? t.before : t.after;
        Hook[] now = Arrays.copyOf(old, old.length + 1);
        now[old.length] = hook;
        if (before) t.before = now;
        else t.after = now;
        if (ready) update(c);
        return hook;
    }

    /** Removes every hook of a plugin. */
    public static synchronized void removeAll(ClassLoader owner) {
        List<Hook> list = new ArrayList<>();
        for (Target t : targets) {
            for (Hook h : t.before) if (h.owner == owner) list.add(h);
            for (Hook h : t.after) if (h.owner == owner) list.add(h);
        }
        remove(list);
    }

    static synchronized void remove(List<Hook> hooks) {
        Set<Class<?>> classes = new LinkedHashSet<>();
        for (Hook h : hooks) {
            h.target.before = without(h.target.before, h);
            h.target.after = without(h.target.after, h);
            classes.add(h.target.owner);
        }
        if (ready) for (Class<?> c : classes) update(c);
    }

    private static Hook[] without(Hook[] list, Hook h) {
        List<Hook> l = new ArrayList<>(Arrays.asList(list));
        return l.remove(h) ? l.toArray(NONE) : list;
    }

    /** Puts the calls the hooks of this class need into the game's code and takes out the others. */
    private static void update(Class<?> c) {
        List<Target> list = new ArrayList<>();
        boolean needed = false, change = false;
        for (Target t : BY_CLASS.get(c.getName())) {
            if (t.owner != c) continue;
            list.add(t);
            needed |= t.before.length > 0 || t.after.length > 0;
            change |= !t.upToDate();
        }
        if (!change) return;
        String error = null;
        try {
            if (needed) connectBridge(c);
            injectError.remove();
            int code = HookNatives.retransform(c);
            if (code != 0) error = "the game refused the changed class (JVMTI error " + code + ")";
            else error = injectError.get();
        } catch (Throwable t) {
            error = String.valueOf(t);
        } finally {
            injectError.remove();
        }
        if (error != null) Mc.debug("hooks in " + c.getName() + ": " + error);
        for (Target t : list) {
            t.error = error;
            if (error == null) {
                t.hasBefore = t.before.length > 0;
                t.hasAfter = t.after.length > 0;
            }
        }
    }

    /** Minecraft's classes cannot see the API: the bridge class next to them calls dispatch(). */
    private static void connectBridge(Class<?> c) throws Exception {
        ClassLoader loader = c.getClassLoader();
        if (BRIDGED.contains(loader)) return;
        String path = BRIDGE.replace('.', '/');
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        try (InputStream in = HookManager.class.getResourceAsStream("/" + path + ".class")) {
            byte[] buf = new byte[4096];
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
        }
        HookNatives.define(c, path, out.toByteArray());
        Field f = Class.forName(BRIDGE, true, loader).getField("handler");
        f.set(null, (ObjIntConsumer<Object[]>) HookManager::dispatch);
        HANDLERS.add(f);
        BRIDGED.add(loader);
    }

    /** Uninject: takes every hook out; a call still in the game's code does nothing from now on. */
    public static synchronized void shutdown() {
        Set<Class<?>> classes = new LinkedHashSet<>();
        for (Target t : targets) {
            t.before = t.after = NONE;
            classes.add(t.owner);
        }
        if (ready) for (Class<?> c : classes) update(c);
        ready = false;
        for (Field f : HANDLERS) {
            try {
                f.set(null, null);
            } catch (Throwable ignored) {}
        }
        HANDLERS.clear();
        BRIDGED.clear();
    }

    // ------------------------------------------------------------- transform

    /** Why the last inject() on this thread failed (the transformer cannot tell its caller). */
    private static final ThreadLocal<String> injectError = new ThreadLocal<>();

    private static byte[] transform(String className, byte[] bytes) {
        List<Target> all = BY_CLASS.get(className.replace('/', '.'));
        if (all == null) return null;
        List<HookInjector.Site> sites = new ArrayList<>();
        for (Target t : all) {
            boolean b = t.before.length > 0, a = t.after.length > 0;
            if ((b || a) && HookNatives.isRetransforming(t.owner)) {
                sites.add(new HookInjector.Site(t.id, t.method.getName(), t.desc, b, a));
            }
        }
        if (sites.isEmpty()) return null;
        try {
            return HookInjector.inject(bytes, sites);
        } catch (Throwable t) {
            injectError.set("could not change the class: " + t);
            return null;
        }
    }

    // -------------------------------------------------------------- dispatch

    private static void dispatch(Object[] ctx, int code) {
        boolean before = code >= 0;
        int id = before ? code : ~code;
        Target[] all = targets;
        if (id >= all.length) return;
        Target t = all[id];
        HookCall call = null;
        for (Hook h : before ? t.before : t.after) {
            if (h.running.get() != null) continue;
            if (call == null) call = new HookCall(ctx, t, before);
            h.running.set(Boolean.TRUE);
            try {
                h.handler.onCall(call);
            } catch (Throwable e) {
                failed(h, e);
            } finally {
                h.running.remove();
            }
            if (before && call.isCancelled()) return;
        }
    }

    private static void failed(Hook h, Throwable e) {
        Target t = h.target;
        String what = "hook " + t.owner.getName() + "#" + t.method.getName() + " of " + nameOf(h.owner);
        StackTraceElement[] at = e.getStackTrace();
        Mc.debug(what + " threw " + e + (at.length > 0 ? " at " + at[0] : ""));
        if (h.failures.incrementAndGet() != MAX_FAILURES) return;
        Mc.debug(what + " failed " + MAX_FAILURES + " times and was turned off");
        synchronized (HookManager.class) {
            // the call stays in the game's code: this thread is inside that method
            t.before = without(t.before, h);
            t.after = without(t.after, h);
        }
    }

    private static String nameOf(ClassLoader owner) {
        String n = PluginManager.nameOf(owner);
        return n != null ? n : "a script";
    }
}
