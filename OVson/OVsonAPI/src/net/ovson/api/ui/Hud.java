package net.ovson.api.ui;

import net.ovson.api.OVsonPlugin;
import net.ovson.api.clickgui.ClickGUI;
import net.ovson.api.clickgui.CustomButton;
import net.ovson.api.clickgui.CustomKeybind;
import net.ovson.api.clickgui.CustomModule;
import net.ovson.api.command.CommandAPI;
import net.ovson.api.internal.Game;
import net.ovson.api.internal.HudStore;
import net.ovson.api.internal.Mc;
import net.ovson.api.internal.Owned;
import net.ovson.api.render.RenderAPI;

import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;

/**
 * Small displays on the screen while playing, which the player can drag, resize
 * and hide in an editor ({@code .hud}, or the module "HUD" in the ClickGUI):
 *
 * <pre>
 * Hud.add(this, "Ping", 60, 12, () -&gt;
 *         RenderAPI.drawString("Ping: " + PlayerAPI.getPing(), 2, 2, 0xFFFFFFFF))
 *     .position(Hud.Anchor.TOP_RIGHT, 5, 5);
 * </pre>
 *
 * You only draw, with {@link RenderAPI}, as if the element's top left corner was
 * 0, 0. The place the player chose is saved. Elements are hidden with F1 and
 * behind screens, and removed when the plugin is turned off. Since API 1.4.
 */
public final class Hud {
    private Hud() {}

    /** The edge or corner an element keeps its distance to when the window changes. */
    public enum Anchor {
        TOP_LEFT, TOP, TOP_RIGHT, LEFT, CENTER, RIGHT, BOTTOM_LEFT, BOTTOM, BOTTOM_RIGHT
    }

    private static final List<HudElement> ELEMENTS = new CopyOnWriteArrayList<>();
    private static CustomModule module;
    private static CustomKeybind key;
    private static boolean keyWasDown;

    /**
     * Adds an element, or replaces yours with the same name.
     *
     * @param name   shown in the editor; the place is saved under it
     * @param width  size in GUI units; can be changed at any time with {@link HudElement#setSize}
     * @param render draws it, every frame on the client thread
     */
    public static HudElement add(OVsonPlugin plugin, String name, float width, float height, Runnable render) {
        if (plugin == null || name == null || render == null) throw new IllegalArgumentException("plugin, name or render is null");
        ClassLoader owner = plugin.getClass().getClassLoader();
        for (HudElement e : ELEMENTS) if (e.owner == owner && e.name.equals(name)) e.remove();
        HudElement e = new HudElement(owner, plugin.getName(), name, width, height, render);
        if (Owned.add(owner, e, () -> drop(e))) {
            HudStore.restore(e);
            ELEMENTS.add(e);
            update();
        }
        return e;
    }

    /** Opens the editor. */
    public static void openEditor() {
        Game.queueMain(() -> {
            try {
                ClickGUI.close();
            } catch (Throwable ignored) {}
            new HudEditor().open();
        });
    }

    /** Whether the editor is open: draw an example when there is nothing to show. */
    public static boolean isEditing() {
        return HudEditor.isShown();
    }

    // --------------------------------------------------------------- internal

    static void drop(HudElement e) {
        if (ELEMENTS.remove(e)) update();
    }

    static List<HudElement> elements() {
        return ELEMENTS;
    }

    /** The command and the ClickGUI module exist while there are elements. */
    private static synchronized void update() {
        boolean wanted = !ELEMENTS.isEmpty();
        if (wanted == (module != null) && (module == null || ClickGUI.getCustomModules().contains(module))) return;
        CommandAPI.setInternal("hud", "move and resize the displays of plugins", wanted ? ctx -> openEditor() : null);
        if (module != null) ClickGUI.unregisterModule(module);
        module = null;
        key = null;
        if (!wanted) return;
        CustomModule m = new CustomModule("HUD", "PLUGINS", "Displays of your plugins: drag them, resize them, hide them.", true, null);
        CustomKeybind k = new CustomKeybind("Editor key");
        m.addSetting(new CustomButton("Edit HUD", Hud::openEditor));
        m.addSetting(k);
        ClickGUI.registerInternal(m);
        module = m;
        key = k;
    }

    /** Whether there is something to draw this frame (internal). */
    public static boolean wantsFrame() {
        if (ELEMENTS.isEmpty()) return false;
        CustomKeybind k = key;
        boolean down = k != null && k.isPressed();
        if (down && !keyWasDown && Game.currentScreen() == null) openEditor();
        keyWasDown = down;
        CustomModule m = module;
        if (m == null || !m.isEnabled() || isEditing()) return false;
        Object screen = Game.currentScreen();
        return Game.player() != null && !Mc.getBool(Game.settings(), Game.GAME_SETTINGS, "hideGUI")
                && (screen == null || Mc.isInstance("net.minecraft.client.gui.GuiChat", screen));
    }

    /** Draws the elements (internal). */
    public static void render() {
        for (HudElement e : ELEMENTS) if (e.isShown()) e.draw();
    }
}
