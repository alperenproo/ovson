package net.ovson.api.internal;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.util.Properties;

/**
 * Remembers which plugins (and scripts) the user turned off, in
 * %LOCALAPPDATA%\OVson\plugin_settings\_plugins.properties, so they load in
 * the same state after an uninject or a restart. Only user toggles are saved;
 * turning everything off on uninject is not. Internal.
 */
public final class PluginStates {
    private PluginStates() {}

    private static Properties props;

    /** Saved state of a plugin; true (on) when it was never toggled. */
    public static synchronized boolean isEnabled(String plugin) {
        String v = load().getProperty(plugin);
        return v == null || Boolean.parseBoolean(v);
    }

    public static synchronized void save(String plugin, boolean enabled) {
        Properties p = load();
        if (Boolean.toString(enabled).equals(p.getProperty(plugin))) return;
        p.setProperty(plugin, Boolean.toString(enabled));
        File f = file();
        try {
            f.getParentFile().mkdirs();
            File tmp = new File(f.getPath() + ".tmp");
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                p.store(out, "OVson plugin on/off states (saved automatically)");
            }
            if (!tmp.renameTo(f)) {
                f.delete();
                tmp.renameTo(f);
            }
        } catch (Throwable t) {
            Mc.debug("could not save " + f + ": " + t);
        }
    }

    private static File file() {
        return new File(System.getenv("LOCALAPPDATA") + File.separator + "OVson" + File.separator
                + "plugin_settings" + File.separator + "_plugins.properties");
    }

    private static Properties load() {
        if (props != null) return props;
        props = new Properties();
        File f = file();
        if (f.isFile()) {
            try (FileInputStream in = new FileInputStream(f)) {
                props.load(in);
            } catch (Throwable t) {
                Mc.debug("could not read " + f + ": " + t);
            }
        }
        return props;
    }
}
