package net.ovson.api.clickgui;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

public final class CustomModule {
    /**
     * Categories with a place in the ClickGUI: PLUGINS (the Plugins tab),
     * VISUALS, UTILS and BEDWARS show the module in that tab; SCRIPTS shows it
     * in the Plugins tab too. Any other category falls back to PLUGINS.
     */
    public static final List<String> CATEGORIES =
            Arrays.asList("PLUGINS", "SCRIPTS", "VISUALS", "UTILS", "BEDWARS");

    private final String name;
    private final String category;
    private final String description;
    private boolean enabled;
    private final List<CustomSetting> settings = new ArrayList<>();
    private final ModuleCallback callback;
    private boolean persistent = true;
    /** Plugin jar that registered this module (set by ClickGUI.registerModule). */
    ClassLoader ownerLoader;

    public CustomModule(String name, String category, String description, boolean defaultEnabled, ModuleCallback callback) {
        this.name = name;
        this.category = checkCategory(name, category);
        this.description = description;
        this.enabled = defaultEnabled;
        this.callback = callback;
    }

    private static String checkCategory(String module, String category) {
        // Locale.ROOT: in a Turkish locale "visuals".toUpperCase() is "VİSUALS"
        String c = category == null ? "" : category.trim().toUpperCase(java.util.Locale.ROOT);
        if (c.equals("UTIL")) c = "UTILS";
        if (CATEGORIES.contains(c)) return c;
        net.ovson.api.internal.Mc.debug("module '" + module + "': unknown category '" + category
                + "', shown under PLUGINS (known: " + CATEGORIES + ")");
        return "PLUGINS";
    }

    public String getName() {
        return name;
    }

    /** One of {@link #CATEGORIES}. */
    public String getCategory() {
        return category;
    }

    public String getDescription() {
        return description;
    }

    public boolean isEnabled() {
        return enabled;
    }

    public void setEnabled(boolean enabled) {
        if (this.enabled != enabled) {
            this.enabled = enabled;
            if (callback != null) {
                callback.onToggle(enabled);
            }
            changed();
        }
    }

    public void addSetting(CustomSetting setting) {
        if (setting != null && !settings.contains(setting)) {
            settings.add(setting);
            setting.attach(this);
        }
    }

    public List<CustomSetting> getSettings() {
        return settings;
    }

    /**
     * Whether OVson saves this module's on/off state and settings and
     * restores them on the next start (default true). Turn it off before
     * {@link ClickGUI#registerModule} when the plugin stores them itself.
     */
    public CustomModule setPersistent(boolean persistent) {
        this.persistent = persistent;
        return this;
    }

    public boolean isPersistent() {
        return persistent;
    }

    /** Class loader of the plugin that registered the module (internal). */
    public ClassLoader getOwnerLoader() {
        return ownerLoader != null ? ownerLoader
                : callback != null ? callback.getClass().getClassLoader() : null;
    }

    /** Saves the module's state soon (internal; called on every change). */
    void changed() {
        net.ovson.api.internal.ModuleSettingsStore.changed(this);
    }

    /** The toggle callback (used to find which plugin owns the module). */
    Object getOwnerHint() {
        return callback;
    }
}
