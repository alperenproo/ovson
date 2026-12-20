package net.ovson.api.clickgui;

import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;

public final class ClickGUI {
    private static final List<CustomModule> CUSTOM_MODULES = new CopyOnWriteArrayList<>();

    private ClickGUI() {}

    /**
     * Registers a custom module that will automatically appear in the specified category in ClickGUI.
     * @param module The CustomModule instance to register.
     */
    public static void registerModule(CustomModule module) {
        if (module != null && !CUSTOM_MODULES.contains(module)) {
            if (module.ownerLoader == null) module.ownerLoader = net.ovson.api.PluginManager.currentLoader();
            // saved on/off state and settings from the last session
            net.ovson.api.internal.ModuleSettingsStore.restore(module);
            CUSTOM_MODULES.add(module);
            registerModuleNative(module);
        }
    }

    /**
     * Retrieves all registered custom modules.
     */
    public static List<CustomModule> getCustomModules() {
        return CUSTOM_MODULES;
    }

    /**
     * Clears all registered custom modules. Called internally during plugin reload/shutdown.
     */
    public static void clear() {
        CUSTOM_MODULES.clear();
        notifyChanged();
    }

    /** Removes the modules registered by classes of the given loader (a plugin jar). */
    public static void removeModulesOf(ClassLoader loader) {
        if (loader == null) return;
        if (CUSTOM_MODULES.removeIf(m -> m.ownerLoader == loader || isOwnedBy(m, loader))) {
            notifyChanged();
        }
    }

    /** Modules created as plain CustomModule instances are matched by their callbacks' loader. */
    private static boolean isOwnedBy(CustomModule m, ClassLoader loader) {
        Object owner = m.getOwnerHint();
        return owner != null && owner.getClass().getClassLoader() == loader;
    }

    /** Tells OVson to re-read the module list. */
    private static void notifyChanged() {
        try {
            registerModuleNative(null);
        } catch (Throwable ignored) {}
    }

    private static native void registerModuleNative(CustomModule module);

    /** Closes OVson's menu when it is open. Call it on the client thread. Since API 1.4. */
    public static void close() {
        close0();
    }

    private static native void close0();

    /** Takes a module out of the menu. Since API 1.4. */
    public static void unregisterModule(CustomModule module) {
        if (CUSTOM_MODULES.remove(module)) notifyChanged();
    }

    /** A module of OVson itself: it does not go with the plugin being loaded (internal). */
    public static void registerInternal(CustomModule module) {
        module.ownerLoader = ClickGUI.class.getClassLoader();
        registerModule(module);
    }
}
