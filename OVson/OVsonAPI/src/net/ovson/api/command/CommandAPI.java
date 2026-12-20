package net.ovson.api.command;

import net.ovson.api.OVsonPlugin;
import net.ovson.api.chat.ChatAPI;
import net.ovson.api.internal.Mc;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * Client-side chat commands. They use OVson's command prefix ("." unless the
 * player changed it), are never sent to the server, are listed by
 * {@code .help} and are removed when the plugin is turned off.
 *
 * <pre>
 * CommandAPI.register(this, "ping", "shows your ping",
 *         ctx -&gt; ctx.reply("Ping: " + PlayerAPI.getPing() + " ms"));
 * </pre>
 *
 * Handlers run on the client thread. Since API 1.3.
 */
public final class CommandAPI {
    private CommandAPI() {}

    private static final class Entry {
        final ClassLoader owner;
        final String name;
        final String description;
        final CommandHandler handler;

        Entry(ClassLoader owner, String name, String description, CommandHandler handler) {
            this.owner = owner;
            this.name = name;
            this.description = description;
            this.handler = handler;
        }
    }

    /** Name or alias -> command. Guarded by the class lock. */
    private static final Map<String, Entry> COMMANDS = new LinkedHashMap<>();

    /**
     * Adds a command. Upper and lower case do not matter when it is typed.
     * Registering a name of your own again replaces it.
     *
     * @param plugin      your plugin ({@code this})
     * @param name        the name without the prefix, no spaces
     * @param description shown by {@code .help}; may be null
     * @param aliases     other names; one that is already taken is skipped
     * @return false when OVson or another plugin already has a command with this name
     */
    public static synchronized boolean register(OVsonPlugin plugin, String name, String description,
                                                CommandHandler handler, String... aliases) {
        if (plugin == null) throw new IllegalArgumentException("plugin is null");
        if (handler == null) throw new IllegalArgumentException("handler is null");
        ClassLoader owner = plugin.getClass().getClassLoader();
        String key = normalize(name);
        if (!isFree(key, owner)) {
            Mc.debug("command " + key + " of " + plugin.getName() + " is already taken, not registered");
            return false;
        }
        // the old aliases of a command that is registered again
        COMMANDS.values().removeIf(e -> e.owner == owner && e.name.equals(key));
        Entry entry = new Entry(owner, key, description == null ? "" : description, handler);
        COMMANDS.put(key, entry);
        if (aliases != null) {
            for (String a : aliases) {
                String alias = normalize(a);
                if (isFree(alias, owner)) COMMANDS.put(alias, entry);
                else Mc.debug("command alias " + alias + " of " + plugin.getName() + " is already taken, skipped");
            }
        }
        return true;
    }

    /** Removes a command of this plugin, with its aliases. */
    public static synchronized boolean unregister(OVsonPlugin plugin, String name) {
        if (plugin == null || name == null) return false;
        ClassLoader owner = plugin.getClass().getClassLoader();
        String key = name.trim().toLowerCase(Locale.ROOT);
        return COMMANDS.values().removeIf(e -> e.owner == owner && e.name.equals(key));
    }

    /** OVson's command prefix, "." unless the player changed it. */
    public static native String getPrefix();

    /** Whether OVson has a command of its own with this name. */
    private static native boolean isBuiltIn0(String name);

    // -------------------------------------------------------------- internal

    /** A command of the API itself; a null handler removes it. A plugin's command of that name wins (internal). */
    public static synchronized void setInternal(String name, String description, CommandHandler handler) {
        ClassLoader owner = CommandAPI.class.getClassLoader();
        COMMANDS.values().removeIf(e -> e.owner == owner && e.name.equals(name));
        if (handler != null) COMMANDS.putIfAbsent(name, new Entry(owner, name, description, handler));
    }

    /** Removes every command of a plugin (internal). */
    public static synchronized void unregisterAll(ClassLoader owner) {
        COMMANDS.values().removeIf(e -> e.owner == owner);
    }

    /** Runs the command in a typed message; false when no plugin has it (internal). */
    public static boolean dispatch(String message, String prefix) {
        if (message == null || prefix == null || !message.startsWith(prefix)) return false;
        String[] parts = message.substring(prefix.length()).split("\\s+", 2);
        String name = parts[0].toLowerCase(Locale.ROOT);
        Entry entry;
        synchronized (CommandAPI.class) {
            entry = COMMANDS.get(name);
        }
        if (entry == null) return false;
        try {
            entry.handler.onCommand(new CommandContext(name, parts.length > 1 ? parts[1] : ""));
        } catch (Throwable t) {
            System.err.println("[OVson] Command " + name + " failed: " + t);
            t.printStackTrace();
            Mc.debug("command " + name + " of " + net.ovson.api.PluginManager.nameOf(entry.owner) + " threw " + t);
            ChatAPI.showPrefixedMessage("\u00A7cThe command " + prefix + name + " failed: " + t);
        }
        return true;
    }

    /** One line per plugin command for {@code .help} (internal). */
    public static String[] help(String prefix) {
        List<String> out = new ArrayList<>();
        synchronized (CommandAPI.class) {
            for (Map.Entry<String, Entry> e : COMMANDS.entrySet()) {
                Entry c = e.getValue();
                if (!e.getKey().equals(c.name)) continue;  // an alias
                out.add("\u00A7f" + prefix + c.name + (c.description.isEmpty() ? "" : " \u00A77- " + c.description));
            }
        }
        return out.toArray(new String[0]);
    }

    /** Every plugin command and alias, for tab completion (internal). */
    public static synchronized String[] names() {
        return COMMANDS.keySet().toArray(new String[0]);
    }

    private static String normalize(String name) {
        String n = name == null ? "" : name.trim().toLowerCase(Locale.ROOT);
        if (n.isEmpty() || n.length() > 32 || n.matches("(?s).*\\s.*")) {
            throw new IllegalArgumentException("a command name is 1-32 characters without spaces: " + name);
        }
        return n;
    }

    private static boolean isFree(String name, ClassLoader owner) {
        Entry e = COMMANDS.get(name);
        return (e == null || e.owner == owner || e.owner == CommandAPI.class.getClassLoader()) && !isBuiltIn0(name);
    }
}
