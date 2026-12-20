package net.ovson.api.ui;

import net.ovson.api.internal.HudStore;
import net.ovson.api.render.RenderAPI;

/** Drag, resize and hide the HUD elements. Opened with {@link Hud#openEditor}. */
final class HudEditor extends Screen {
    private static final float SNAP = 4;
    private static HudEditor shown;

    private HudElement dragged;
    private float grabX, grabY;
    private float lineX = -1, lineY = -1;  // what it snapped to

    static boolean isShown() {
        HudEditor e = shown;
        return e != null && e.isOpen();
    }

    @Override
    protected void onOpen() {
        shown = this;
    }

    @Override
    protected void onClose() {
        if (shown == this) shown = null;
    }

    @Override
    protected void render(int mouseX, int mouseY, float partialTicks) {
        RenderAPI.drawRect(0, 0, getWidth(), getHeight(), 0x70101010);
        HudElement over = dragged != null ? dragged : at(mouseX, mouseY);
        for (HudElement e : Hud.elements()) {
            float x = e.getX(), y = e.getY(), w = e.shownWidth(), h = e.shownHeight();
            RenderAPI.drawRect(x, y, w, h, e.isHidden() ? 0x50FF3030 : e == over ? 0x405599FF : 0x30FFFFFF);
            e.draw();
            RenderAPI.drawOutline(x, y, w, h, 0.5f, e.isHidden() ? 0xFFFF5555 : e == over ? 0xFF5599FF : 0xA0FFFFFF);
        }
        if (dragged != null) {
            if (lineX >= 0) RenderAPI.drawRect(lineX - 0.25f, 0, 0.5f, getHeight(), 0xFFFF55FF);
            if (lineY >= 0) RenderAPI.drawRect(0, lineY - 0.25f, getWidth(), 0.5f, 0xFFFF55FF);
        }
        if (over != null) {
            String text = over.name + "  " + Math.round(over.getScale() * 100) + "%" + (over.isHidden() ? "  (hidden)" : "");
            float tw = RenderAPI.getStringWidth(text, 1) + 6;
            float tx = Math.max(0, Math.min(getWidth() - tw, over.getX()));
            float ty = over.getY() >= 14 ? over.getY() - 13 : over.getY() + over.shownHeight() + 2;
            RenderAPI.drawRoundedRect(tx, ty, tw, 12, 2, 0xE0202024);
            RenderAPI.drawString(text, tx + 3, ty + 2.5f, 0xFFFFFFFF);
        }
        String help = Hud.elements().isEmpty() ? "No plugin has a HUD element"
                : "Drag: move   Wheel: size   Right click: hide / show   R: reset   Esc: done";
        RenderAPI.drawCenteredString(help, getWidth() / 2f, getHeight() / 2f - 4, 0xFFFFFFFF);
    }

    /** The topmost element there. */
    private static HudElement at(int mx, int my) {
        HudElement found = null;
        for (HudElement e : Hud.elements()) {
            float x = e.getX(), y = e.getY();
            if (mx >= x && mx < x + e.shownWidth() && my >= y && my < y + e.shownHeight()) found = e;
        }
        return found;
    }

    @Override
    protected void mouseClicked(int mx, int my, int button) {
        HudElement e = at(mx, my);
        if (e == null) return;
        if (button == 1) {
            e.setHidden(!e.isHidden());
        } else if (button == 0) {
            dragged = e;
            grabX = mx - e.getX();
            grabY = my - e.getY();
            lineX = lineY = -1;
        }
    }

    @Override
    protected void mouseDragged(int mx, int my, int button) {
        if (dragged == null) return;
        float w = dragged.shownWidth(), h = dragged.shownHeight();
        float[] x = snap(mx - grabX, w, getWidth(), true), y = snap(my - grabY, h, getHeight(), false);
        lineX = x[1];
        lineY = y[1];
        dragged.moveTo(x[0], y[0]);
    }

    /** {position, line or -1}: to the edges and the middle of the screen and the edges of the others. */
    private float[] snap(float at, float size, float screen, boolean horizontal) {
        float best = SNAP, to = at, line = -1;
        float[] lines = new float[2 + Hud.elements().size() * 2];
        int n = 0;
        lines[n++] = 0;
        lines[n++] = screen;
        for (HudElement e : Hud.elements()) {
            if (e == dragged) continue;
            lines[n++] = horizontal ? e.getX() : e.getY();
            lines[n++] = horizontal ? e.getX() + e.shownWidth() : e.getY() + e.shownHeight();
        }
        for (int i = 0; i < n; i++) {
            for (float edge : new float[]{0, size}) {
                float d = Math.abs(at + edge - lines[i]);
                if (d < best) {
                    best = d;
                    to = lines[i] - edge;
                    line = lines[i];
                }
            }
        }
        if (Math.abs(at + size / 2 - screen / 2) < best) return new float[]{screen / 2 - size / 2, screen / 2};
        return new float[]{to, line};
    }

    @Override
    protected void mouseReleased(int mx, int my, int button) {
        if (dragged != null && button == 0) {
            HudStore.save(dragged);
            dragged = null;
        }
    }

    @Override
    protected void mouseScrolled(int mx, int my, int amount) {
        HudElement e = dragged != null ? dragged : at(mx, my);
        if (e == null) return;
        e.setScale(e.getScale() + amount * 0.1f);
        e.moveTo(e.getX(), e.getY());
        HudStore.save(e);
    }

    @Override
    protected void keyPressed(char typed, int keyCode) {
        if (keyCode != 19) return;  // R
        int[] m = net.ovson.api.input.KeybindAPI.getMousePosition();
        int s = RenderAPI.getScaleFactor();
        HudElement e = at(m[0] / s, m[1] / s);
        if (e == null) return;
        e.reset();
        HudStore.save(e);
    }
}
