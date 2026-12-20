package net.ovson.api.internal;

import net.ovson.api.PluginManager;

import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.WeakHashMap;

/**
 * What a plugin has running (timers, connections, HUD elements, ...), so that
 * all of it ends when the plugin is turned off or reloaded. Internal.
 */
public final class Owned {
    private Owned() {}

    /** Plugin -> thing -> how to end it. Guarded by the class lock. */
    private static final Map<ClassLoader, Map<Object, Runnable>> THINGS = new HashMap<>();
    private static final Set<ClassLoader> STOPPED = Collections.newSetFromMap(new WeakHashMap<>());

    /** The plugin a callback belongs to, else the one that is calling; null when unknown. */
    public static ClassLoader ownerOf(Object callback) {
        ClassLoader api = Owned.class.getClassLoader();
        ClassLoader l = callback == null ? null : callback.getClass().getClassLoader();
        for (ClassLoader p = l; p != null; p = p.getParent()) {
            if (p != l && p == api) return l;
        }
        ClassLoader caller = Callers.pluginLoader();
        return caller != null ? caller : PluginManager.currentLoader();
    }

    /**
     * Remembers a thing of a plugin. False, with nothing remembered, when the
     * plugin was turned off: its threads may still be running.
     */
    public static synchronized boolean add(ClassLoader owner, Object thing, Runnable end) {
        if (STOPPED.contains(owner)) return false;
        THINGS.computeIfAbsent(owner, k -> new IdentityHashMap<>()).put(thing, end);
        return true;
    }

    /** It ended by itself. */
    public static synchronized void remove(ClassLoader owner, Object thing) {
        Map<Object, Runnable> m = THINGS.get(owner);
        if (m == null) return;
        m.remove(thing);
        if (m.isEmpty()) THINGS.remove(owner);
    }

    /** The plugin is being turned on. */
    public static synchronized void start(ClassLoader owner) {
        STOPPED.remove(owner);
    }

    /** The plugin was turned off. */
    public static void stop(ClassLoader owner) {
        List<Runnable> ends;
        synchronized (Owned.class) {
            STOPPED.add(owner);
            Map<Object, Runnable> m = THINGS.remove(owner);
            ends = m == null ? Collections.emptyList() : new ArrayList<>(m.values());
        }
        for (Runnable r : ends) {
            try {
                r.run();
            } catch (Throwable t) {
                Mc.debug("ending something of " + PluginManager.nameOf(owner) + " failed: " + t);
            }
        }
    }
}
