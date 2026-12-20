package net.ovson.api.ui;

import net.ovson.api.render.RenderAPI;

/**
 * A part of a {@link Screen}, such as a {@link Button}. Add it with
 * {@link Screen#add}; extend this class for parts of your own. Positions are
 * GUI units on the screen. Since API 1.4.
 */
public abstract class Widget {
    protected float x, y, width, height;
    private boolean visible = true, enabled = true;
    Screen screen;

    protected Widget(float x, float y, float width, float height) {
        this.x = x;
        this.y = y;
        this.width = width;
        this.height = height;
    }

    // ------------------------------------------------------------- to override

    protected abstract void render(int mouseX, int mouseY, float partialTicks);

    /** Pressed on the widget. It then gets the moves and the release of that button too. */
    protected void mouseClicked(int mouseX, int mouseY, int button) {}

    protected void mouseDragged(int mouseX, int mouseY, int button) {}

    protected void mouseReleased(int mouseX, int mouseY, int button) {}

    /** @return whether the widget used it; otherwise the screen gets it */
    protected boolean mouseScrolled(int mouseX, int mouseY, int amount) {
        return false;
    }

    /** Only while it has the focus (it was the last one clicked). Returns like {@link #mouseScrolled}. */
    protected boolean keyPressed(char typed, int keyCode) {
        return false;
    }

    // ---------------------------------------------------------------- to call

    public final boolean isHovered(int mouseX, int mouseY) {
        return visible && mouseX >= x && mouseX < x + width && mouseY >= y && mouseY < y + height;
    }

    public final boolean isFocused() {
        return screen != null && screen.focused == this;
    }

    public final void setFocused(boolean focused) {
        if (screen == null) return;
        if (focused) screen.focused = this;
        else if (screen.focused == this) screen.focused = null;
    }

    public final void setBounds(float x, float y, float width, float height) {
        this.x = x;
        this.y = y;
        this.width = width;
        this.height = height;
    }

    public final float getX() { return x; }
    public final float getY() { return y; }
    public final float getWidth() { return width; }
    public final float getHeight() { return height; }

    public final boolean isVisible() {
        return visible;
    }

    public final void setVisible(boolean visible) {
        this.visible = visible;
    }

    /** A widget that is not enabled is drawn darker and cannot be used. */
    public final boolean isEnabled() {
        return enabled;
    }

    public final void setEnabled(boolean enabled) {
        this.enabled = enabled;
    }

    // ------------------------------------------------------------------ looks

    static final int BACK = 0xE0202024, HOVER = 0xE0303036, EDGE = 0xFF45454D, ACCENT = 0xFF5599FF,
            TEXT = 0xFFF0F0F0, DIM = 0xFF808088;

    final void box(boolean lit, boolean active) {
        RenderAPI.drawRoundedRect(x, y, width, height, 3, lit && enabled ? HOVER : BACK);
        RenderAPI.drawRoundedOutline(x, y, width, height, 3, 0.5f, active ? ACCENT : EDGE);
    }

    /** y of a line of text in the middle of the widget. */
    final float textY() {
        return y + height / 2 - 3.5f;
    }

    /** The text, cut off with ".." when it is wider than {@code max}. */
    static String fit(String text, float max) {
        if (text == null) return "";
        if (RenderAPI.getStringWidth(text, 1) <= max) return text;
        int n = text.length();
        while (n > 0 && RenderAPI.getStringWidth(text.substring(0, n) + "..", 1) > max) n--;
        return text.substring(0, n) + "..";
    }
}
