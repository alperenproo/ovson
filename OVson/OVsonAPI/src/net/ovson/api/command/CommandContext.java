package net.ovson.api.command;

import net.ovson.api.chat.ChatAPI;

/** What the player typed. {@code .bl add Steve cheats a lot}: 5 arguments, the first is "add". */
public final class CommandContext {
    private final String name;
    private final String text;
    private final String[] args;

    CommandContext(String name, String text) {
        this.name = name;
        this.text = text.trim();
        this.args = this.text.isEmpty() ? new String[0] : this.text.split("\\s+");
    }

    /** The command or alias that was typed, lower case, without the prefix. */
    public String getName() {
        return name;
    }

    /** Everything after the command name, as typed ("" when nothing). */
    public String getText() {
        return text;
    }

    /** The arguments, split at spaces. */
    public String[] getArgs() {
        return args.clone();
    }

    public int size() {
        return args.length;
    }

    /** Argument {@code index} (0 = first), or "" when it was not typed. */
    public String get(int index) {
        return index >= 0 && index < args.length ? args[index] : "";
    }

    /** Argument {@code index} and everything after it, as typed ("" when not typed). */
    public String getFrom(int index) {
        if (index < 0 || index >= args.length) return "";
        return text.split("\\s+", index + 1)[index];
    }

    /** Prints a message with OVson's prefix that only the player sees. */
    public void reply(String message) {
        ChatAPI.showPrefixedMessage(message);
    }
}
