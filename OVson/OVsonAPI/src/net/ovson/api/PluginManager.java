package net.ovson.api;

import net.ovson.api.event.EventBus;

import java.io.File;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.net.URL;
import java.net.URLClassLoader;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Enumeration;
import java.util.IdentityHashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.jar.JarEntry;
import java.util.jar.JarFile;

/**
 * Loads plugin jars from %LOCALAPPDATA%\OVson\plugins. Problems are written
 * to plugins\plugin_debug.log (the Plugins tab shows them).
 *
 * A jar that changes while the game runs is loaded again by itself. The jars
 * are loaded from copies in plugin_cache, so that they can be overwritten.
 */
public final class PluginManager {
    private PluginManager() {}

    private static final List<OVsonPlugin> PLUGINS = new CopyOnWriteArrayList<>();

    /** A jar of the plugins folder as it was when it was last loaded. */
    private static final class Jar {
        final File file;
        long size, time;          // of the loaded version
        long newSize, newTime;    // seen by the watcher
        URLClassLoader loader;
        final List<OVsonPlugin> plugins = new ArrayList<>();
        String log = "";

        Jar(File file) {
            this.file = file;
        }
    }

    /** Every jar found at the last load, also those that failed. Guarded by itself. */
    private static final Map<String, Jar> JARS = new LinkedHashMap<>();
    private static ClassLoader parent;
    private static File folder;
    private static String scriptProblem = "";
    private static volatile Thread watcher;
    private static int copies;
    private static final Map<ClassLoader, OVsonPlugin> BY_LOADER = new IdentityHashMap<>();
    private static final ThreadLocal<ClassLoader> CURRENT = new ThreadLocal<>();
    // set while OVson itself enables/disables plugins (load, uninject); those
    // changes are not the user's and are not saved
    private static volatile int bulk;

    /** True while OVson loads or unloads plugins (internal). */
    static boolean isBulkChange() {
        return bulk > 0;
    }

    /** A plugin or script is turned on at load unless the user turned it off (internal). */
    public static void enableIfWanted(OVsonPlugin plugin) {
        if (!net.ovson.api.internal.PluginStates.isEnabled(plugin.getName())) return;
        setEnabledQuietly(plugin, true);
    }

    /** Turns a plugin on/off without saving it as the user's choice (internal: load/unload). */
    public static void setEnabledQuietly(OVsonPlugin plugin, boolean state) {
        bulk++;
        try {
            plugin.setEnabled(state);
        } finally {
            bulk--;
        }
    }

    static {
        EventBus.ownerNamer = listener -> {
            OVsonPlugin p;
            synchronized (BY_LOADER) {
                p = BY_LOADER.get(listener.getClass().getClassLoader());
            }
            return p == null ? null : p.getName();
        };
    }

    /** Loader of the plugin whose onEnable is running on this thread (internal). */
    public static ClassLoader currentLoader() {
        return CURRENT.get();
    }

    /** Sets the current plugin loader, returns the previous one (internal). */
    static ClassLoader enterLoader(ClassLoader loader) {
        ClassLoader prev = CURRENT.get();
        if (loader == null) CURRENT.remove();
        else CURRENT.set(loader);
        return prev;
    }

    public static void loadPlugins(String pluginsDirPath, ClassLoader parentLoader) {
        disablePlugins();
        folder = new File(pluginsDirPath);
        parent = parentLoader;
        if (!folder.exists()) folder.mkdirs();
        scriptProblem = "";
        try {
            net.ovson.api.script.ScriptManager.init(folder.getParentFile());
        } catch (Throwable t) {
            scriptProblem = "ERROR: ScriptManager.init failed: " + trace(t);
        }
        File[] old = cache().listFiles((dir, name) -> name.endsWith(".jar"));
        if (old != null) for (File f : old) f.delete();  // another game may still use one: it stays

        File[] files = folder.listFiles((dir, name) -> name.endsWith(".jar"));
        if (files != null) {
            for (File file : files) {
                Jar jar = new Jar(file);
                synchronized (JARS) {
                    JARS.put(file.getName(), jar);
                }
                load(jar);
            }
        }
        writeLog();
        watch();
    }

    private static File cache() {
        return new File(folder.getParentFile(), "plugin_cache");
    }

    private static String trace(Throwable t) {
        StringWriter w = new StringWriter();
        t.printStackTrace(new PrintWriter(w, true));
        return w.toString();
    }

    /** The problems of the jars as they are now; the Plugins tab shows them. */
    private static void writeLog() {
        try (PrintWriter pw = new PrintWriter(new FileWriter(new File(folder, "plugin_debug.log"), false))) {
            pw.println("=== Plugin load " + new java.util.Date() + " ===");
            if (!scriptProblem.isEmpty()) pw.println(scriptProblem);
            synchronized (JARS) {
                pw.println("Found " + JARS.size() + " jar file(s).");
                for (Jar j : JARS.values()) {
                    pw.println("Jar: " + j.file.getName());
                    pw.print(j.log);
                }
            }
            pw.println("=== Loaded " + PLUGINS.size() + " plugin(s) ===");
        } catch (Exception e) {
            e.printStackTrace();
        }
    }

    /** A copy of the jar to load; null when it is not a complete jar (it may still be written). */
    private static File copyOf(Jar jar) throws java.io.IOException {
        jar.size = jar.newSize = jar.file.length();
        jar.time = jar.newTime = jar.file.lastModified();
        File dir = cache();
        dir.mkdirs();
        String name = jar.file.getName();
        File copy = new File(dir, name.substring(0, name.length() - 4) + "-" + Long.toHexString(System.nanoTime()) + copies++ + ".jar");
        Files.copy(jar.file.toPath(), copy.toPath());
        try (JarFile test = new JarFile(copy)) {
            return copy;
        } catch (java.io.IOException e) {
            copy.delete();
            throw e;
        }
    }

    private static void load(Jar jar) {
        File copy;
        try {
            copy = copyOf(jar);
        } catch (Throwable t) {
            jar.log = "  ERROR: cannot read the jar: " + t + System.lineSeparator();
            return;
        }
        load(jar, copy);
    }

    private static void load(Jar jar, File copy) {
        StringWriter log = new StringWriter();
        PrintWriter pw = new PrintWriter(log, true);
        URLClassLoader classLoader;
        try {
            classLoader = new URLClassLoader(new URL[]{copy.toURI().toURL()}, parent);
        } catch (Exception e) {
            jar.log = "  ERROR: " + e + System.lineSeparator();
            return;
        }
        jar.loader = classLoader;
        int found = 0;
        try (JarFile file = new JarFile(copy)) {
            Enumeration<JarEntry> entries = file.entries();
            while (entries.hasMoreElements()) {
                String name = entries.nextElement().getName();
                if (!name.endsWith(".class") || name.contains("$")) continue;
                String className = name.replace('/', '.').substring(0, name.length() - 6);
                Class<?> cls;
                try {
                    cls = classLoader.loadClass(className);
                } catch (Throwable t) {
                    pw.println("  ERROR: cannot load " + className + ": " + t);
                    continue;
                }
                if (!OVsonPlugin.class.isAssignableFrom(cls) || !cls.isAnnotationPresent(PluginInfo.class)) continue;
                found++;
                String needs = cls.getAnnotation(PluginInfo.class).apiVersion();
                if (!OVsonAPI.isCompatible(needs)) {
                    pw.println("  ERROR: " + cls.getAnnotation(PluginInfo.class).name() + " needs plugin API " + needs
                            + ", this OVson has " + OVsonAPI.VERSION + " - not loaded (update "
                            + (needs.startsWith(OVsonAPI.VERSION_MAJOR + ".") ? "OVson" : "the plugin or OVson") + ")");
                    continue;
                }
                try {
                    OVsonPlugin plugin = cls.asSubclass(OVsonPlugin.class).getDeclaredConstructor().newInstance();
                    synchronized (BY_LOADER) {
                        BY_LOADER.put(classLoader, plugin);
                    }
                    enableIfWanted(plugin);
                    PLUGINS.add(plugin);
                    jar.plugins.add(plugin);
                    pw.println("  Loaded " + plugin.getName() + " " + plugin.getVersion() + " by " + plugin.getAuthor()
                            + (plugin.isEnabled() ? "" : " (off, as you left it)"));
                } catch (Throwable t) {
                    Throwable c = t.getCause() != null ? t.getCause() : t;
                    pw.println("  ERROR: " + className + " failed to enable: " + c);
                    c.printStackTrace(pw);
                }
            }
        } catch (Exception e) {
            pw.println("  ERROR: " + e);
            e.printStackTrace(pw);
        }
        if (found == 0) {
            pw.println("  ERROR: no class extends OVsonPlugin with @PluginInfo in this jar");
        }
        jar.log = log.toString();
    }

    private static void close(Jar jar) {
        URLClassLoader l = jar.loader;
        jar.loader = null;
        if (l == null) return;
        try {
            l.close();
        } catch (Throwable ignored) {}
        synchronized (BY_LOADER) {
            BY_LOADER.remove(l);
        }
    }

    // --------------------------------------------------------------- live reload

    /** Looks once a second whether a loaded jar changed and then stayed the same for a second. */
    private static void watch() {
        Thread t = new Thread(() -> {
            while (true) {
                try {
                    Thread.sleep(1000);
                } catch (InterruptedException e) {
                    return;
                }
                if (watcher != Thread.currentThread()) return;
                if (!NOTICES.isEmpty()) net.ovson.api.internal.Game.queueMain(PluginManager::showNotices);
                List<Jar> jars;
                synchronized (JARS) {
                    jars = new ArrayList<>(JARS.values());
                }
                for (Jar j : jars) {
                    long size = j.file.length(), time = j.file.lastModified();
                    boolean stable = size == j.newSize && time == j.newTime;
                    j.newSize = size;
                    j.newTime = time;
                    if (size == 0 || !stable || size == j.size && time == j.time) continue;
                    j.size = size;  // once per change
                    j.time = time;
                    net.ovson.api.internal.Game.queueMain(() -> reload(j));
                }
            }
        }, "OVson-plugin-watcher");
        t.setDaemon(true);
        watcher = t;
        t.start();
    }

    /** Replaces the plugins of a jar by those of its new version, on the client thread. */
    private static void reload(Jar jar) {
        synchronized (JARS) {
            if (JARS.get(jar.file.getName()) != jar) return;  // everything was reloaded meanwhile
        }
        String name = jar.file.getName();
        File copy;
        try {
            copy = copyOf(jar);
        } catch (Throwable t) {  // the old version keeps running
            net.ovson.api.internal.Mc.debug(name + " changed but cannot be read: " + t);
            notifyReload(false, name + " is not a complete jar, the old version keeps running");
            return;
        }
        net.ovson.api.internal.ModuleSettingsStore.flush();
        for (OVsonPlugin p : jar.plugins) {
            PLUGINS.remove(p);
            try {
                setEnabledQuietly(p, false);
            } catch (Throwable t) {
                net.ovson.api.internal.Mc.debug(p.getName() + ".onDisable threw " + t);
            }
        }
        jar.plugins.clear();
        close(jar);
        load(jar, copy);
        writeLog();
        boolean ok = !jar.log.contains("  ERROR: ");
        net.ovson.api.internal.Mc.debug("reloaded " + name + (ok ? "" : " with errors, see plugin_debug.log"));
        notifyReload(ok, ok ? name + " reloaded" : name + " has errors, see the Plugins tab");
    }

    /** Waiting until the game is in front: whoever copies a jar is in another window. Client thread adds and takes. */
    private static final java.util.Queue<Runnable> NOTICES = new java.util.concurrent.ConcurrentLinkedQueue<>();

    private static void notifyReload(boolean ok, String text) {
        NOTICES.add(() -> {
            if (ok) net.ovson.api.ui.NotificationAPI.success("Plugins", text);
            else net.ovson.api.ui.NotificationAPI.error("Plugins", text);
        });
        showNotices();
    }

    private static void showNotices() {
        if (!net.ovson.api.input.KeybindAPI.isWindowActive()) return;
        for (Runnable r; (r = NOTICES.poll()) != null; ) {
            try {
                r.run();
            } catch (Throwable t) {
                net.ovson.api.internal.Mc.debug("notification failed: " + t);
            }
        }
    }

    /** Name of the plugin loaded by `loader`, or null (internal). */
    public static String nameOf(ClassLoader loader) {
        if (loader == null) return null;
        synchronized (BY_LOADER) {
            OVsonPlugin p = BY_LOADER.get(loader);
            return p == null ? null : p.getName();
        }
    }

    /** Disables every plugin, removes their listeners/modules and releases the jars. */
    public static void disablePlugins() {
        watcher = null;
        NOTICES.clear();
        // settings changed in the last half second
        net.ovson.api.internal.ModuleSettingsStore.flush();
        List<OVsonPlugin> copy = new ArrayList<>(PLUGINS);
        PLUGINS.clear();
        bulk++;
        try {
            for (OVsonPlugin plugin : copy) {
                try {
                    plugin.setEnabled(false);
                } catch (Throwable e) {
                    e.printStackTrace();
                }
            }

            try {
                net.ovson.api.script.ScriptManager.unloadScripts();
            } catch (Throwable e) {
                e.printStackTrace();
            }
        } finally {
            bulk--;
        }
        try {
            net.ovson.api.clickgui.ClickGUI.clear();
        } catch (Throwable e) {
            e.printStackTrace();
        }
        try {
            EventBus.getInstance().clear();
        } catch (Throwable e) {
            e.printStackTrace();
        }

        // close the jar loaders so the copies can be deleted (Windows)
        synchronized (JARS) {
            for (Jar j : JARS.values()) close(j);
            JARS.clear();
        }
        synchronized (BY_LOADER) {
            BY_LOADER.clear();
        }
    }

    public static void registerPlugin(OVsonPlugin plugin) {
        if (plugin != null && !PLUGINS.contains(plugin)) {
            PLUGINS.add(plugin);
        }
    }

    public static void unregisterPlugin(OVsonPlugin plugin) {
        if (plugin != null) {
            PLUGINS.remove(plugin);
        }
    }

    public static List<OVsonPlugin> getPlugins() {
        return new ArrayList<>(PLUGINS);
    }

    /** Plugin that owns a listener/object (by its class loader), or null. */
    public static OVsonPlugin getOwner(Object obj) {
        if (obj == null) return null;
        synchronized (BY_LOADER) {
            return BY_LOADER.get(obj.getClass().getClassLoader());
        }
    }

    /** True when any plugin or script is loaded (OVson only produces events then). */
    public static boolean hasPlugins() {
        if (!PLUGINS.isEmpty()) return true;
        synchronized (JARS) {
            if (!JARS.isEmpty()) return true;  // one that failed may be replaced by a fixed one
        }
        try {
            return net.ovson.api.script.ScriptManager.hasScripts();
        } catch (Throwable t) {
            return false;
        }
    }
}
