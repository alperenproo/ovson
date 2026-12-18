package net.ovson.api;

import net.ovson.api.event.EventBus;

import java.io.File;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.net.URL;
import java.net.URLClassLoader;
import java.util.ArrayList;
import java.util.Enumeration;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.jar.JarEntry;
import java.util.jar.JarFile;

/**
 * Loads plugin jars from %LOCALAPPDATA%\OVson\plugins. Problems are written
 * to plugins\plugin_debug.log (the Plugins tab shows them).
 */
public final class PluginManager {
    private PluginManager() {}

    private static final List<OVsonPlugin> PLUGINS = new CopyOnWriteArrayList<>();
    private static final List<URLClassLoader> LOADERS = new ArrayList<>();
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
        File pluginsDir = new File(pluginsDirPath);
        File logFile = new File(pluginsDir, "plugin_debug.log");
        if (!pluginsDir.exists()) pluginsDir.mkdirs();
        // fresh log per load so the Plugins tab only shows current problems
        try (PrintWriter pw = new PrintWriter(new FileWriter(logFile, false))) {
            pw.println("=== Plugin load " + new java.util.Date() + " ===");
            try {
                net.ovson.api.script.ScriptManager.init(pluginsDir.getParentFile());
            } catch (Throwable t) {
                pw.println("ScriptManager.init failed: " + t);
                t.printStackTrace(pw);
            }

            File[] files = pluginsDir.listFiles((dir, name) -> name.endsWith(".jar"));
            if (files == null) {
                pw.println("Could not list " + pluginsDir);
                return;
            }
            pw.println("Found " + files.length + " jar file(s).");

            for (File file : files) {
                loadJar(file, parentLoader, pw);
            }
            pw.println("=== Loaded " + PLUGINS.size() + " plugin(s) ===");
        } catch (Exception e) {
            e.printStackTrace();
        }
    }

    private static void loadJar(File file, ClassLoader parentLoader, PrintWriter pw) {
        pw.println("Jar: " + file.getName());
        URLClassLoader classLoader;
        try {
            classLoader = new URLClassLoader(new URL[]{file.toURI().toURL()}, parentLoader);
        } catch (Exception e) {
            pw.println("  ERROR: " + e);
            return;
        }
        int found = 0;
        try (JarFile jar = new JarFile(file)) {
            Enumeration<JarEntry> entries = jar.entries();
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
        synchronized (LOADERS) {
            LOADERS.add(classLoader);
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

        // close the jar loaders so the files are no longer locked (Windows)
        List<URLClassLoader> loaders;
        synchronized (LOADERS) {
            loaders = new ArrayList<>(LOADERS);
            LOADERS.clear();
        }
        for (URLClassLoader l : loaders) {
            try {
                l.close();
            } catch (Throwable ignored) {}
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
        try {
            return net.ovson.api.script.ScriptManager.hasScripts();
        } catch (Throwable t) {
            return false;
        }
    }
}
