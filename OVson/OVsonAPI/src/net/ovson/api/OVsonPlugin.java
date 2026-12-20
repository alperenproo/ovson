package net.ovson.api;

import java.util.logging.Logger;

/**
 * All OVson plugins must extend this class.
 */
public abstract class OVsonPlugin {
    private Logger logger;
    private boolean enabled = false;

    public abstract void onEnable();
    public abstract void onDisable();

    public final Logger getLogger() {
        if (logger == null) {
            logger = Logger.getLogger(getName());
        }
        return logger;
    }

    public final String getName() {
        PluginInfo info = getClass().getAnnotation(PluginInfo.class);
        if (info != null) {
            return info.name();
        }
        return getClass().getSimpleName();
    }

    public final String getVersion() {
        PluginInfo info = getClass().getAnnotation(PluginInfo.class);
        if (info != null) {
            return info.version();
        }
        return "1.0";
    }

    public final String getAuthor() {
        PluginInfo info = getClass().getAnnotation(PluginInfo.class);
        if (info != null) {
            return info.author();
        }
        return "Unknown";
    }

    public final boolean isEnabled() {
        return enabled;
    }

    /**
     * Turns the plugin on or off (used by the loader and the Plugins tab).
     * On disable every event listener, command, hook, open screen, HUD element, scheduled task,
     * WebSocket, Bridge listener and service and ClickGUI module that belongs to
     * this plugin is removed and a chat prefix it set is reset. If onEnable throws, the plugin
     * stays disabled and whatever it registered is removed again.
     */
    public final void setEnabled(boolean state) {
        if (this.enabled == state) return;
        // a user toggle (Plugins tab) is remembered for the next load
        boolean remember = !PluginManager.isBulkChange();
        if (state) {
            ClassLoader prev = PluginManager.enterLoader(getClass().getClassLoader());
            net.ovson.api.internal.Owned.start(getClass().getClassLoader());
            try {
                onEnable();
                this.enabled = true;
                if (remember) net.ovson.api.internal.PluginStates.save(getName(), true);
            } catch (Throwable t) {
                cleanup();
                throw t instanceof RuntimeException ? (RuntimeException) t : new RuntimeException(t);
            } finally {
                PluginManager.enterLoader(prev);
            }
        } else {
            this.enabled = false;
            if (remember) net.ovson.api.internal.PluginStates.save(getName(), false);
            try {
                onDisable();
            } finally {
                cleanup();
            }
        }
    }

    private void cleanup() {
        ClassLoader loader = getClass().getClassLoader();
        net.ovson.api.internal.Owned.stop(loader);
        net.ovson.api.event.EventBus.getInstance().unregisterAll(loader);
        try {
            net.ovson.api.clickgui.ClickGUI.removeModulesOf(loader);
        } catch (Throwable ignored) {}
        net.ovson.api.command.CommandAPI.unregisterAll(loader);
        try {
            net.ovson.api.hooks.HookManager.removeAll(loader);
        } catch (Throwable ignored) {}
        try {
            net.ovson.api.ui.Screen.closeOf(loader);
        } catch (Throwable ignored) {}
        try {
            net.ovson.api.chat.ChatAPI.resetPrefixOf(loader);
        } catch (Throwable ignored) {}
    }
}
