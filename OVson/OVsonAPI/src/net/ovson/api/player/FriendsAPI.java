package net.ovson.api.player;

import net.ovson.api.internal.Mc;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.util.Collections;
import java.util.Locale;
import java.util.Properties;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;

/**
 * Friend and enemy lists shared by all plugins. Since API 1.3 they are saved
 * in %LOCALAPPDATA%\OVson\plugin_settings\_friends.properties on every change.
 */
public class FriendsAPI {

    private static final Set<String> friends = ConcurrentHashMap.newKeySet();
    private static final Set<String> enemies = ConcurrentHashMap.newKeySet();

    static {
        load();
    }

    public static boolean addFriend(String name) {
        return change(friends, name, true);
    }

    public static boolean removeFriend(String name) {
        return change(friends, name, false);
    }

    public static boolean isFriend(String name) {
        return name != null && friends.contains(key(name));
    }

    public static Set<String> getFriends() {
        return Collections.unmodifiableSet(friends);
    }

    public static boolean addEnemy(String name) {
        return change(enemies, name, true);
    }

    public static boolean removeEnemy(String name) {
        return change(enemies, name, false);
    }

    public static boolean isEnemy(String name) {
        return name != null && enemies.contains(key(name));
    }

    public static Set<String> getEnemies() {
        return Collections.unmodifiableSet(enemies);
    }

    /** Empties both lists, also the saved ones. */
    public static synchronized void clear() {
        if (friends.isEmpty() && enemies.isEmpty()) return;
        friends.clear();
        enemies.clear();
        save();
    }

    private static String key(String name) {
        return name.toLowerCase(Locale.ROOT);
    }

    private static synchronized boolean change(Set<String> list, String name, boolean add) {
        if (name == null || name.isEmpty()) return false;
        boolean changed = add ? list.add(key(name)) : list.remove(key(name));
        if (changed) save();
        return changed;
    }

    // ------------------------------------------------------------------ file

    private static File file() {
        return new File(System.getenv("LOCALAPPDATA") + File.separator + "OVson" + File.separator
                + "plugin_settings" + File.separator + "_friends.properties");
    }

    private static void load() {
        File f = file();
        if (!f.isFile()) return;
        Properties p = new Properties();
        try (FileInputStream in = new FileInputStream(f)) {
            p.load(in);
        } catch (Throwable t) {
            Mc.debug("could not read " + f + ": " + t);
            return;
        }
        for (String name : p.stringPropertyNames()) {
            String v = p.getProperty(name);
            if (v.contains("friend")) friends.add(name);
            if (v.contains("enemy")) enemies.add(name);
        }
    }

    private static void save() {
        Properties p = new Properties();
        for (String n : friends) p.setProperty(n, "friend");
        for (String n : enemies) p.setProperty(n, friends.contains(n) ? "friend,enemy" : "enemy");
        File f = file();
        try {
            f.getParentFile().mkdirs();
            File tmp = new File(f.getPath() + ".tmp");
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                p.store(out, "OVson friends and enemies (saved automatically)");
            }
            if (!tmp.renameTo(f)) {
                f.delete();
                tmp.renameTo(f);
            }
        } catch (Throwable t) {
            Mc.debug("could not save " + f + ": " + t);
        }
    }
}
