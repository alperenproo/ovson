package net.ovson.api.ui;

import net.ovson.api.input.KeybindAPI;
import net.ovson.api.internal.Mc;
import net.ovson.api.render.RenderAPI;

import java.util.function.Consumer;

/**
 * One line of text to type in, with selecting (Shift, Ctrl+A) and the
 * clipboard (Ctrl+C, X, V). Since API 1.4.
 */
public class TextField extends Widget {
    private static final String GUI = "net.minecraft.client.gui.GuiScreen";

    private String text = "", hint = "";
    private int cursor, anchor, first, maxLength = 100;
    private Consumer<String> onChange, onEnter;
    private long moved;

    public TextField(float x, float y, float width, float height, String text) {
        super(x, y, width, height);
        setText(text);
    }

    public final String getText() {
        return text;
    }

    public final void setText(String text) {
        this.text = clean(text);
        if (this.text.length() > maxLength) this.text = this.text.substring(0, maxLength);
        cursor = anchor = this.text.length();
        first = 0;
    }

    /** Shown in grey while it is empty. */
    public final TextField setHint(String hint) {
        this.hint = hint == null ? "" : hint;
        return this;
    }

    /** 100 unless you change it. */
    public final TextField setMaxLength(int maxLength) {
        this.maxLength = Math.max(1, maxLength);
        return this;
    }

    /** Gets the text whenever the player changed it. */
    public final TextField onChange(Consumer<String> handler) {
        onChange = handler;
        return this;
    }

    /** Gets the text when Enter is pressed. */
    public final TextField onEnter(Consumer<String> handler) {
        onEnter = handler;
        return this;
    }

    private static String clean(String s) {
        StringBuilder b = new StringBuilder();
        for (char c : (s == null ? "" : s).toCharArray()) if (c >= ' ' && c != 127 && c != '\u00A7') b.append(c);
        return b.toString();
    }

    // one by one, so that "&a" is not taken for a color and the cursor is exact
    private float widthOf(int from, int to) {
        float w = 0;
        for (int i = from; i < to; i++) w += charWidth(text.charAt(i));
        return w;
    }

    private static float charWidth(char c) {
        return RenderAPI.getStringWidth(String.valueOf(c), 1);
    }

    @Override
    protected void render(int mouseX, int mouseY, float partialTicks) {
        box(isHovered(mouseX, mouseY), isFocused());
        float room = width - 8, left = x + 4, ty = textY();
        if (text.isEmpty()) RenderAPI.drawString(fit(hint, room), left, ty, DIM);
        if (cursor < first) first = cursor;
        while (widthOf(first, cursor) > room - 1) first++;
        int a = Math.min(cursor, anchor), b = Math.max(cursor, anchor);
        float at = left;
        for (int i = first; i <= text.length(); i++) {
            if (i == cursor && isFocused() && (System.currentTimeMillis() - moved) % 1000 < 500)
                RenderAPI.drawRect(at, y + 3, 0.5f, height - 6, TEXT);
            if (i == text.length()) break;
            float w = charWidth(text.charAt(i));
            if (at + w > left + room) break;
            if (i >= a && i < b && isFocused()) RenderAPI.drawRect(at, y + 3, w, height - 6, 0x805599FF);
            RenderAPI.drawString(String.valueOf(text.charAt(i)), at, ty, isEnabled() ? TEXT : DIM);
            at += w;
        }
    }

    private int indexAt(int mouseX) {
        float at = x + 4;
        int i = Math.min(first, text.length());
        for (; i < text.length(); i++) {
            float w = charWidth(text.charAt(i));
            if (mouseX < at + w / 2) break;
            at += w;
        }
        return i;
    }

    @Override
    protected void mouseClicked(int mouseX, int mouseY, int button) {
        if (button == 1) setAll("");
        else move(indexAt(mouseX), false);
    }

    @Override
    protected void mouseDragged(int mouseX, int mouseY, int button) {
        if (button == 0) move(indexAt(mouseX), true);
    }

    private void move(int to, boolean select) {
        cursor = Math.max(0, Math.min(text.length(), to));
        if (!select) anchor = cursor;
        moved = System.currentTimeMillis();
    }

    private void setAll(String s) {
        cursor = anchor = 0;
        replace(0, text.length(), s);
    }

    private void replace(int from, int to, String with) {
        with = clean(with);
        int room = maxLength - (text.length() - (to - from));
        if (with.length() > room) with = with.substring(0, Math.max(0, room));
        String before = text;
        text = text.substring(0, from) + with + text.substring(to);
        move(from + with.length(), false);
        if (!text.equals(before) && onChange != null) onChange.accept(text);
    }

    @Override
    protected boolean keyPressed(char typed, int key) {
        boolean ctrl = KeybindAPI.isKeyDown(29) || KeybindAPI.isKeyDown(157);
        boolean alt = KeybindAPI.isKeyDown(56) || KeybindAPI.isKeyDown(184);
        boolean shift = KeybindAPI.isKeyDown(42) || KeybindAPI.isKeyDown(54);
        int a = Math.min(cursor, anchor), b = Math.max(cursor, anchor);
        if (ctrl && !alt) {  // Ctrl+Alt types characters (AltGr)
            switch (key) {
                case 30:  // A
                    anchor = 0;
                    cursor = text.length();
                    return true;
                case 46:  // C
                case 45:  // X
                    if (a < b) {
                        Mc.callStatic(GUI, "setClipboardString", "(Ljava/lang/String;)V", text.substring(a, b));
                        if (key == 45) replace(a, b, "");
                    }
                    return true;
                case 47:  // V
                    Object clip = Mc.callStatic(GUI, "getClipboardString", "()Ljava/lang/String;");
                    if (clip != null) replace(a, b, clip.toString());
                    return true;
                default:
            }
        }
        switch (key) {
            case 14:  // backspace
                if (a == b && a > 0) a = ctrl ? word(a, -1) : a - 1;
                replace(a, b, "");
                return true;
            case 211:  // delete
                if (a == b && b < text.length()) b = ctrl ? word(b, 1) : b + 1;
                replace(a, b, "");
                return true;
            case 203: move(ctrl ? word(cursor, -1) : a != b && !shift ? a : cursor - 1, shift); return true;
            case 205: move(ctrl ? word(cursor, 1) : a != b && !shift ? b : cursor + 1, shift); return true;
            case 199: move(0, shift); return true;
            case 207: move(text.length(), shift); return true;
            case 28:
            case 156:
                if (onEnter != null) onEnter.accept(text);
                return true;
            default:
        }
        if (typed < ' ' || typed == 127 || ctrl && !alt) return false;
        replace(a, b, String.valueOf(typed));
        return true;
    }

    private int word(int i, int way) {
        if (way < 0) {
            while (i > 0 && text.charAt(i - 1) == ' ') i--;
            while (i > 0 && text.charAt(i - 1) != ' ') i--;
        } else {
            while (i < text.length() && text.charAt(i) != ' ') i++;
            while (i < text.length() && text.charAt(i) == ' ') i++;
        }
        return i;
    }
}
