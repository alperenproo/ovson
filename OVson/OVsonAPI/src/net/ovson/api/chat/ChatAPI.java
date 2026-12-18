package net.ovson.api.chat;

public final class ChatAPI {
    private ChatAPI() {}

    /**
     * Sends a chat message or command (/cmd) on behalf of the player to the server.
     */
    public static native void sendChatMessage(String message);

    /**
     * Prints a local client-side text message to the player's chat.
     */
    public static native void showClientMessage(String message);

    /**
     * Prints a local client-side message with OVson's prefix ("[OVson]" unless
     * a plugin changed it with {@link #setPrefix}).
     */
    public static native void showPrefixedMessage(String message);

    private static final int MAX_PREFIX = 64;
    private static ClassLoader prefixOwner;

    /**
     * Changes the prefix of OVson's own chat messages. {@code §} colour codes
     * work; end it with a space. One prefix is active at a time (the last one
     * set), and OVson's own comes back when the plugin that set it is turned off.
     *
     * @param plugin your plugin ({@code this})
     * @param prefix at most 64 characters, e.g. {@code "§b[My Client]§r "};
     *               null or blank restores OVson's prefix
     */
    public static synchronized void setPrefix(net.ovson.api.OVsonPlugin plugin, String prefix) {
        if (plugin == null) throw new IllegalArgumentException("plugin is null");
        String p = prefix == null ? "" : prefix.replace('\n', ' ').replace('\r', ' ');
        if (p.length() > MAX_PREFIX) {
            throw new IllegalArgumentException("prefix is longer than " + MAX_PREFIX + " characters");
        }
        boolean blank = p.replaceAll("\u00A7.?", "").trim().isEmpty();
        prefixOwner = blank ? null : plugin.getClass().getClassLoader();
        setPrefix0(blank ? "" : p);
    }

    /** Restores OVson's own prefix. */
    public static synchronized void resetPrefix() {
        prefixOwner = null;
        setPrefix0("");
    }

    /** Restores OVson's prefix if a plugin of this loader changed it (internal). */
    public static synchronized void resetPrefixOf(ClassLoader loader) {
        if (prefixOwner != null && prefixOwner == loader) resetPrefix();
    }

    /** The current prefix, with colour codes. */
    public static native String getPrefix();

    private static native void setPrefix0(String prefix);

    /**
     * Prints a local client-side raw JSON component message to the player's chat.
     * @param json The JSON string representation of an IChatComponent.
     * @param fallback The fallback text message to show if JSON parsing fails.
     */
    public static native void showJsonMessage(String json, String fallback);

    /**
     * Shows a message on the action bar (above the hotbar).
     */
    public static native void showActionBar(String message);

    /**
     * Shows a large title and subtitle on the screen.
     */
    public static native void showTitle(String title, String subtitle, int fadeIn, int stay, int fadeOut);

    /**
     * Clears all chat messages from the chat GUI.
     */
    public static native void clearChat();

    /**
     * Retrieves the history of received chat messages.
     * @param maxCount The maximum number of messages to retrieve (0 for all).
     * @return A list of chat messages.
     */
    public static native java.util.List<String> getChatHistory(int maxCount);

    /**
     * Retrieves the history of sent messages.
     * @param maxCount The maximum number of messages to retrieve (0 for all).
     * @return A list of sent messages.
     */
    public static native java.util.List<String> getSentHistory(int maxCount);

    /**
     * Retrieves the single latest chat message rendered in the chat HUD.
     * @return The latest unformatted chat message string, or empty if none.
     */
    public static native String getLatestChatMessage();

    /**
     * Retrieves all newly arrived chat messages since the last call in chronological order.
     * Guaranteed zero duplicates and 100% realtime from the chat HUD.
     * @return A list of new chat messages.
     */
    public static native java.util.List<String> getNewMessages();
}
