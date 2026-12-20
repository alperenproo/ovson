package net.ovson.api.internal;

import net.ovson.api.ui.HudElement;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.util.Properties;

/**
 * Where the player put the HUD elements, in
 * %LOCALAPPDATA%\OVson\plugin_settings\_hud.properties. Internal.
 */
public final class HudStore {
    private HudStore() {}

    private static Properties props;

    public static synchronized void restore(HudElement e) {
        String saved = load().getProperty(e.key());
        if (saved == null) return;
        try {
            e.load(saved);
        } catch (RuntimeException bad) {
            Mc.debug("HUD place of " + e.key() + " is unreadable: " + saved);
        }
    }

    public static synchronized void save(HudElement e) {
        Properties p = load();
        String value = e.save();
        if (value == null ? p.remove(e.key()) == null : value.equals(p.setProperty(e.key(), value))) return;
        File f = file();
        try {
            f.getParentFile().mkdirs();
            File tmp = new File(f.getPath() + ".tmp");
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                p.store(out, "OVson places of plugin HUD elements (saved automatically)");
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
                + "plugin_settings" + File.separator + "_hud.properties");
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
