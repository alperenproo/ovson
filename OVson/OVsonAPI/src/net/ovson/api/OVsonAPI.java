package net.ovson.api;

import net.ovson.api.player.PlayerStats;

/** Access to OVson itself: its stats cache and its modules. */
public final class OVsonAPI {
    private OVsonAPI() {}

    /**
     * Version of the plugin API ("major.minor"). Minor versions only add
     * things; a new major version may remove or change them. A plugin states
     * the version it needs with {@code @PluginInfo(apiVersion = "1.1")}.
     */
    public static final String VERSION = "1.2";
    public static final int VERSION_MAJOR = 1;
    public static final int VERSION_MINOR = 2;

    /**
     * Whether this API can run a plugin built for {@code required}
     * ("major.minor"): same major version, same or newer minor version.
     * An empty string means no requirement.
     */
    public static boolean isCompatible(String required) {
        if (required == null || required.trim().isEmpty()) return true;
        String[] p = required.trim().split("[.]");
        try {
            int major = Integer.parseInt(p[0]);
            int minor = p.length > 1 ? Integer.parseInt(p[1]) : 0;
            return major == VERSION_MAJOR && minor <= VERSION_MINOR;
        } catch (NumberFormatException e) {
            return false;
        }
    }

    /**
     * Bedwars stats OVson already has for a player (from the stats overlay,
     * tab list or chat lookups). Name match is case-insensitive.
     * Returns null when OVson has not looked the player up yet.
     */
    public static native PlayerStats getPlayerStats(String name);

    /**
     * Whether an OVson module is on. Names are case- and space-insensitive
     * ("StatsOverlay", "stats overlay"); see {@link #getModuleNames()}.
     * Unknown names return false.
     */
    public static native boolean isModuleEnabled(String moduleName);

    /** Turns an OVson module on/off (saved to the config like a ClickGUI toggle). */
    public static native void setModuleEnabled(String moduleName, boolean enabled);

    /** Names accepted by isModuleEnabled / setModuleEnabled. */
    public static native String[] getModuleNames();
}
