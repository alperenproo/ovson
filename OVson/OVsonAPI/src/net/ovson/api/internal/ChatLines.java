package net.ovson.api.internal;

import java.util.List;
import java.util.function.UnaryOperator;

/**
 * Edits chat lines that are already on screen. Only the copies the game draws
 * are changed (drawnChatLines), not the history OVson and other mods read. Internal.
 */
public final class ChatLines {
    private ChatLines() {}

    private static final String GUI = "net.minecraft.client.gui.GuiNewChat";
    private static final String LINE = "net.minecraft.client.gui.ChatLine";
    private static final String COMPONENT = "net.minecraft.util.IChatComponent";
    private static final String TEXT = "net.minecraft.util.ChatComponentText";
    /** More lines than any chat window shows at once. */
    private static final int VISIBLE = 60;

    public static int edit(UnaryOperator<String> editor) {
        Object ingame = Mc.get(Game.mc(), Game.MINECRAFT, "ingameGUI");
        return edit(Mc.call(ingame, "net.minecraft.client.gui.GuiIngame", "getChatGUI",
                "()Lnet/minecraft/client/gui/GuiNewChat;"), editor);
    }

    static int edit(Object chat, UnaryOperator<String> editor) {
        Object lines = Mc.get(chat, GUI, "drawnChatLines");
        if (!(lines instanceof List)) return 0;
        List<?> list = (List<?>) lines;
        int from = Math.max(0, Mc.getInt(chat, GUI, "scrollPos"));
        int to = Math.min(list.size(), from + VISIBLE);
        int changed = 0;
        for (int i = from; i < to; i++) {
            if (editComponent(Mc.get(list.get(i), LINE, "lineString"), editor, 0)) changed++;
        }
        return changed;
    }

    private static boolean editComponent(Object c, UnaryOperator<String> editor, int depth) {
        if (c == null || depth > 8) return false;
        boolean changed = false;
        if (Mc.isInstance(TEXT, c)) {
            Object text = Mc.get(c, TEXT, "text");
            if (text instanceof String && !((String) text).isEmpty()) {
                String now = editor.apply((String) text);
                if (now != null && !now.equals(text)) changed = Mc.set(c, TEXT, "text", now);
            }
        }
        Object siblings = Mc.call(c, COMPONENT, "getSiblings", "()Ljava/util/List;");
        if (siblings instanceof List) {
            for (Object s : (List<?>) siblings) changed |= editComponent(s, editor, depth + 1);
        }
        return changed;
    }
}
