package net.ovson.api.event;

import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;
import net.ovson.api.util.Json;

import java.util.List;
import java.util.ListIterator;
import java.util.Map;

/**
 * A chat message from the server, before it is shown. Cancel it to hide it,
 * or change it with {@link #replace}, {@link #setMessage} or {@link #setJson}
 * (since API 1.3). Only what the player sees changes: OVson's own features
 * still read the original. Runs on the network thread.
 */
public final class ChatReceivedEvent extends Event implements Cancellable {
    private static final String COMPONENT = "net.minecraft.util.IChatComponent";
    private static final String SERIALIZER = COMPONENT + "$Serializer";

    private final String message;
    private String json;
    private boolean modified = false;
    private boolean cancelled = false;

    public ChatReceivedEvent(String message) {
        this(message, null);
    }

    public ChatReceivedEvent(String message, String json) {
        this.message = message;
        this.json = json == null || json.isEmpty() ? textJson(message) : json;
    }

    /** The original text without colour codes; changes made by plugins are not in it. */
    public String getMessage() {
        return message;
    }

    /** The text with &sect; colour codes, with the changes made so far. */
    public String getFormattedMessage() {
        Object component = component(json);
        return component == null ? message : Game.chatText(component, true);
    }

    /** The message as a chat component in JSON, with the changes made so far. */
    public String getJson() {
        return json;
    }

    /**
     * Replaces the whole message. &sect; colour codes work. Hover texts and click
     * actions are lost; use {@link #replace} to keep them.
     */
    public void setMessage(String text) {
        json = textJson(text);
        modified = true;
    }

    /**
     * Replaces the whole message with a chat component in JSON, e.g. from
     * {@code ChatBuilder.toJson()}.
     *
     * @throws IllegalArgumentException when Minecraft cannot read it
     */
    public void setJson(String json) {
        if (Json.parse(json).getValue() == null || (Mc.cls(SERIALIZER) != null && component(json) == null)) {
            throw new IllegalArgumentException("not a chat component: " + json);
        }
        this.json = json;
        this.modified = true;
    }

    /**
     * Replaces every {@code target} in the message and keeps colours, hover
     * texts and click actions. A server message is made of parts, usually one
     * per colour; a target that spans two parts is not found.
     *
     * @return whether something was replaced
     */
    public boolean replace(String target, String replacement) {
        if (target == null || target.isEmpty() || replacement == null) return false;
        Object root = Json.parse(json).getValue();
        boolean[] found = {false};
        root = replaceIn(root, target, replacement, found);
        if (found[0]) {
            json = new Json(root).toJson();
            modified = true;
        }
        return found[0];
    }

    /** Whether a plugin changed the message. */
    public boolean isModified() {
        return modified;
    }

    @Override
    public boolean isCancelled() {
        return cancelled;
    }

    @Override
    public void setCancelled(boolean cancel) {
        this.cancelled = cancel;
    }

    private static String textJson(String text) {
        return Json.object().put("text", text == null ? "" : text).toJson();
    }

    private static Object component(String json) {
        return Mc.callStatic(SERIALIZER, "jsonToComponent", "(Ljava/lang/String;)Lnet/minecraft/util/IChatComponent;", json);
    }

    /** Only the visible texts: not hoverEvent, clickEvent, colours... */
    @SuppressWarnings("unchecked")
    private static Object replaceIn(Object part, String target, String replacement, boolean[] found) {
        if (part instanceof String) {
            String s = (String) part;
            if (!s.contains(target)) return s;
            found[0] = true;
            return s.replace(target, replacement);
        }
        if (part instanceof List) {
            ListIterator<Object> it = ((List<Object>) part).listIterator();
            while (it.hasNext()) it.set(replaceIn(it.next(), target, replacement, found));
        } else if (part instanceof Map) {
            for (Map.Entry<String, Object> e : ((Map<String, Object>) part).entrySet()) {
                String k = e.getKey();
                if (k.equals("text") || k.equals("extra") || k.equals("with")) {
                    e.setValue(replaceIn(e.getValue(), target, replacement, found));
                }
            }
        }
        return part;
    }
}
