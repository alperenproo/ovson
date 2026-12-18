package net.ovson.api.internal;

import net.ovson.api.PluginManager;
import net.ovson.api.clickgui.CustomChoice;
import net.ovson.api.clickgui.CustomColor;
import net.ovson.api.clickgui.CustomGroup;
import net.ovson.api.clickgui.CustomInput;
import net.ovson.api.clickgui.CustomKeybind;
import net.ovson.api.clickgui.CustomModule;
import net.ovson.api.clickgui.CustomSetting;
import net.ovson.api.clickgui.CustomSlider;
import net.ovson.api.clickgui.CustomToggle;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.util.HashMap;
import java.util.Map;
import java.util.Properties;
import java.util.Timer;
import java.util.TimerTask;

/**
 * Saves and restores plugin ClickGUI modules: on/off state and every
 * setting, per plugin, in %LOCALAPPDATA%\OVson\plugin_settings\<plugin>.properties.
 *
 * Keys: "<module>#enabled" and "<module>/<setting>" ("<module>/<group>/<setting>"
 * inside a CustomGroup). Restored when the module is registered; saved half a
 * second after the last change. Modules with setPersistent(false) are skipped.
 * Internal.
 */
public final class ModuleSettingsStore {
    private ModuleSettingsStore() {}

    private static final Map<String, Properties> FILES = new HashMap<>();  // plugin name -> values
    private static final Map<String, Boolean> DIRTY = new HashMap<>();
    private static Timer timer;
    private static boolean restoring;

    /** Applies saved values to a module being registered. */
    public static synchronized void restore(CustomModule module) {
        if (module == null || !module.isPersistent()) return;
        Properties p = load(pluginOf(module));
        restoring = true;
        try {
            String en = p.getProperty(module.getName() + "#enabled");
            if (en != null) module.setEnabled(Boolean.parseBoolean(en));
            restoreSettings(p, module.getName(), module.getSettings());
        } catch (Throwable t) {
            Mc.debug("could not restore settings of module " + module.getName() + ": " + t);
        } finally {
            restoring = false;
        }
    }

    /** A module or one of its settings changed: save soon. */
    public static synchronized void changed(CustomModule module) {
        if (restoring || module == null || !module.isPersistent()) return;
        String plugin = pluginOf(module);
        Properties p = load(plugin);
        p.setProperty(module.getName() + "#enabled", Boolean.toString(module.isEnabled()));
        storeSettings(p, module.getName(), module.getSettings());
        DIRTY.put(plugin, Boolean.TRUE);
        if (timer == null) timer = new Timer("OVson-plugin-settings", true);
        timer.schedule(new TimerTask() {
            @Override
            public void run() {
                flush();
            }
        }, 500);
    }

    /** Writes every changed file now. */
    public static synchronized void flush() {
        for (Map.Entry<String, Boolean> e : DIRTY.entrySet()) {
            if (!e.getValue()) continue;
            File f = fileOf(e.getKey());
            try {
                f.getParentFile().mkdirs();
                File tmp = new File(f.getPath() + ".tmp");
                try (FileOutputStream out = new FileOutputStream(tmp)) {
                    FILES.get(e.getKey()).store(out, "OVson plugin module settings (saved automatically)");
                }
                if (!tmp.renameTo(f)) {
                    f.delete();
                    tmp.renameTo(f);
                }
                e.setValue(Boolean.FALSE);
            } catch (Throwable t) {
                Mc.debug("could not save " + f + ": " + t);
            }
        }
    }

    // ---------------------------------------------------------------- values

    private static void restoreSettings(Properties p, String prefix, Iterable<CustomSetting> settings) {
        for (CustomSetting s : settings) {
            String key = prefix + "/" + s.getName();
            if (s instanceof CustomGroup) {
                restoreSettings(p, key, ((CustomGroup) s).getChildren());
                continue;
            }
            String v = p.getProperty(key);
            if (v == null) continue;
            try {
                if (s instanceof CustomToggle) {
                    ((CustomToggle) s).setValue(Boolean.parseBoolean(v));
                } else if (s instanceof CustomSlider) {
                    CustomSlider sl = (CustomSlider) s;
                    float f = Float.parseFloat(v);
                    sl.setValue(Math.max(sl.getMin(), Math.min(sl.getMax(), f)));
                } else if (s instanceof CustomChoice) {
                    CustomChoice c = (CustomChoice) s;
                    for (String option : c.getChoices()) {
                        if (option.equals(v)) {
                            c.setValue(v);
                            break;
                        }
                    }
                } else if (s instanceof CustomInput) {
                    ((CustomInput) s).setValue(v);
                } else if (s instanceof CustomColor) {
                    ((CustomColor) s).setARGB((int) Long.parseLong(v));
                } else if (s instanceof CustomKeybind) {
                    ((CustomKeybind) s).setValue(Integer.parseInt(v));
                }
            } catch (RuntimeException bad) {
                // a value from an older plugin version: keep the default
            }
        }
    }

    private static void storeSettings(Properties p, String prefix, Iterable<CustomSetting> settings) {
        for (CustomSetting s : settings) {
            String key = prefix + "/" + s.getName();
            if (s instanceof CustomGroup) {
                storeSettings(p, key, ((CustomGroup) s).getChildren());
            } else if (s instanceof CustomToggle) {
                p.setProperty(key, Boolean.toString(((CustomToggle) s).getValue()));
            } else if (s instanceof CustomSlider) {
                p.setProperty(key, Float.toString(((CustomSlider) s).getValue()));
            } else if (s instanceof CustomChoice) {
                String v = ((CustomChoice) s).getValue();
                if (v != null) p.setProperty(key, v);
            } else if (s instanceof CustomInput) {
                String v = ((CustomInput) s).getValue();
                if (v != null) p.setProperty(key, v);
            } else if (s instanceof CustomColor) {
                p.setProperty(key, Long.toString(((CustomColor) s).getARGB() & 0xFFFFFFFFL));
            } else if (s instanceof CustomKeybind) {
                p.setProperty(key, Integer.toString(((CustomKeybind) s).getValue()));
            }
        }
    }

    // ------------------------------------------------------------------ files

    private static String pluginOf(CustomModule module) {
        String name = PluginManager.nameOf(module.getOwnerLoader());
        return name != null ? name : "scripts";
    }

    private static File fileOf(String plugin) {
        String safe = plugin.replaceAll("[^A-Za-z0-9._ -]", "_").trim();
        if (safe.isEmpty()) safe = "plugin";
        return new File(System.getenv("LOCALAPPDATA") + File.separator + "OVson" + File.separator
                + "plugin_settings" + File.separator + safe + ".properties");
    }

    private static Properties load(String plugin) {
        Properties p = FILES.get(plugin);
        if (p != null) return p;
        p = new Properties();
        File f = fileOf(plugin);
        if (f.isFile()) {
            try (FileInputStream in = new FileInputStream(f)) {
                p.load(in);
            } catch (Throwable t) {
                Mc.debug("could not read " + f + ": " + t);
            }
        }
        FILES.put(plugin, p);
        return p;
    }
}
