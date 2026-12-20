package net.ovson.api.ui;

import net.ovson.api.hooks.ScreenFactory;
import net.ovson.api.input.KeybindAPI;
import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;
import net.ovson.api.render.RenderAPI;

/**
 * A screen of your own, like Minecraft's inventory or options: the mouse is
 * free and the player does not move while it is open.
 *
 * <pre>
 * class MyScreen extends Screen {
 *     protected void render(int mouseX, int mouseY, float partialTicks) {
 *         drawBackground();
 *         RenderAPI.drawCenteredString("Hello", getWidth() / 2f, 40, 0xFFFFFFFF);
 *     }
 *     protected void mouseClicked(int x, int y, int button) { close(); }
 * }
 * new MyScreen().open();
 * </pre>
 *
 * Ready-made parts, added in {@code onOpen}:
 *
 * <pre>
 * protected void onOpen() {
 *     add(new Button(20, 20, 100, 20, "Close", this::close));
 *     add(new TextField(20, 50, 100, 18, "").setHint("name"));
 * }
 * </pre>
 *
 * They are drawn over what {@link #render} draws and get the mouse and the keys
 * first; the methods below get what they do not use.
 *
 * Positions are GUI units, the same as in {@link RenderAPI}. Everything runs
 * on the client thread. It closes when the plugin is turned off. Since API 1.4.
 */
public abstract class Screen {
    private static final String OPEN = "displayGuiScreen", OPEN_DESC = "(Lnet/minecraft/client/gui/GuiScreen;)V";
    private static final int MAX_FAILURES = 10;

    /** The screen being shown; only used on the client thread. */
    private static volatile Screen current;
    private static volatile boolean uninjected;

    private Object gui;
    private int failures;

    private final java.util.List<Widget> widgets = new java.util.concurrent.CopyOnWriteArrayList<>();
    Widget focused;
    private Widget held;
    private int lastWidth, lastHeight;

    // ------------------------------------------------------------- to override

    /** Draws the screen, every frame. Use {@link RenderAPI}. */
    protected abstract void render(int mouseX, int mouseY, float partialTicks);

    /** Add your widgets here; those of the last time are gone. */
    protected void onOpen() {}

    /** The window or the GUI scale changed while it is open: move the widgets. Since API 1.4. */
    protected void onResize() {}

    /** Closed by the player, by {@link #close} or because another screen opened. */
    protected void onClose() {}

    /** 20 times a second while it is open. */
    protected void onTick() {}

    /** @param button 0 left, 1 right, 2 middle */
    protected void mouseClicked(int mouseX, int mouseY, int button) {}

    protected void mouseReleased(int mouseX, int mouseY, int button) {}

    /** The mouse moved while a button is held. */
    protected void mouseDragged(int mouseX, int mouseY, int button) {}

    /** @param amount 1 up, -1 down */
    protected void mouseScrolled(int mouseX, int mouseY, int amount) {}

    /**
     * @param typed   the character, 0 when the key has none
     * @param keyCode LWJGL key code, as in {@link KeybindAPI#isKeyDown}
     */
    protected void keyPressed(char typed, int keyCode) {}

    /** Whether Esc closes the screen. When false it only arrives in {@link #keyPressed}. */
    protected boolean closesOnEscape() {
        return true;
    }

    // ---------------------------------------------------------------- to call

    /** Shows the screen from the next frame on. Can be called from any thread, also in a command. */
    public final void open() {
        Game.queueMain(() -> {
            if (uninjected || gui != null && gui == Game.currentScreen()) return;
            Object g = ScreenFactory.create(this::call);
            if (g == null) return;
            show(g);
            if (Game.currentScreen() != g) return;  // the client refused it
            gui = g;
            current = this;
            failures = 0;
            clearWidgets();
            lastWidth = getWidth();
            lastHeight = getHeight();
            KeybindAPI.setRepeat(true);  // a held key types on
            guard("onOpen", this::onOpen);
        });
    }

    /** Closes it when it is open. */
    public final void close() {
        Game.runOnMain(() -> {
            if (isOpen()) show(null);
        });
    }

    public final boolean isOpen() {
        return gui != null && gui == Game.currentScreen();
    }

    /** Width of the window in GUI units. */
    public final int getWidth() {
        return RenderAPI.getDisplayWidth();
    }

    public final int getHeight() {
        return RenderAPI.getDisplayHeight();
    }

    /** Adds a button, text field, ...; the last one added is on top. Since API 1.4. */
    protected final <T extends Widget> T add(T widget) {
        widget.screen = this;
        if (!widgets.contains(widget)) widgets.add(widget);
        return widget;
    }

    /** Since API 1.4. */
    protected final void remove(Widget widget) {
        widgets.remove(widget);
        if (focused == widget) focused = null;
        if (held == widget) held = null;
    }

    /** Since API 1.4. */
    protected final void clearWidgets() {
        widgets.clear();
        focused = held = null;
    }

    /** Darkens the game behind the screen. */
    protected final void drawBackground() {
        RenderAPI.drawRect(0, 0, getWidth(), getHeight(), 0xA0101010);
    }

    // --------------------------------------------------------------- internal

    private static void show(Object screen) {
        Mc.call(Game.mc(), Game.MINECRAFT, OPEN, OPEN_DESC, screen);
    }

    /** Whether a plugin's screen is open (internal). */
    public static boolean anyOpen() {
        Screen s = current;
        return s != null && s.isOpen();
    }

    /** Draws the open screen; called at the end of the frame (internal). */
    public static void renderCurrent(int mouseX, int mouseY, float partialTicks) {
        Screen s = current;
        if (s == null) return;
        if (s.lastWidth != s.getWidth() || s.lastHeight != s.getHeight()) {
            s.lastWidth = s.getWidth();
            s.lastHeight = s.getHeight();
            s.guard("onResize", s::onResize);
        }
        s.guard("render", () -> s.render(mouseX, mouseY, partialTicks));
        for (Widget w : s.widgets) if (w.isVisible()) s.guard("widget", () -> w.render(mouseX, mouseY, partialTicks));
    }

    /** The plugin was turned off (internal). */
    public static void closeOf(ClassLoader owner) {
        Screen s = current;
        if (s != null && s.getClass().getClassLoader() == owner) s.close();
    }

    /** Uninject: an open screen stays empty until Esc, as this may not be the client thread (internal). */
    public static void shutdown() {
        uninjected = true;
        current = null;
    }

    private void call(Object[] a, int code) {
        if (uninjected) {
            if (code == ScreenFactory.KEY && (Integer) a[1] == 1) show(null);
            return;
        }
        switch (code) {
            case ScreenFactory.KEY:
                int key = (Integer) a[1];
                if (key == 1 && closesOnEscape()) close();
                else guard("keyPressed", () -> {
                    if (!usable(focused) || !focused.keyPressed((Character) a[0], key)) keyPressed((Character) a[0], key);
                });
                break;
            case ScreenFactory.CLICK:
                guard("mouseClicked", () -> {
                    Widget w = at((Integer) a[0], (Integer) a[1]);
                    focused = held = w;
                    if (w == null) mouseClicked((Integer) a[0], (Integer) a[1], (Integer) a[2]);
                    else if (w.isEnabled()) w.mouseClicked((Integer) a[0], (Integer) a[1], (Integer) a[2]);
                });
                break;
            case ScreenFactory.RELEASE:
                guard("mouseReleased", () -> {
                    Widget w = held;
                    held = null;
                    if (w == null) mouseReleased((Integer) a[0], (Integer) a[1], (Integer) a[2]);
                    else if (w.isEnabled()) w.mouseReleased((Integer) a[0], (Integer) a[1], (Integer) a[2]);
                });
                break;
            case ScreenFactory.DRAG:
                guard("mouseDragged", () -> {
                    if (held == null) mouseDragged((Integer) a[0], (Integer) a[1], (Integer) a[2]);
                    else if (held.isEnabled()) held.mouseDragged((Integer) a[0], (Integer) a[1], (Integer) a[2]);
                });
                break;
            case ScreenFactory.TICK:
                guard("onTick", this::onTick);
                break;
            case ScreenFactory.CLOSED:
                if (current == this) current = null;
                if (gui == null) break;
                gui = null;
                KeybindAPI.setRepeat(false);
                guard("onClose", this::onClose);
                break;
            case ScreenFactory.WHEEL:
                int wheel = KeybindAPI.getEventWheel();
                if (wheel == 0) break;
                int[] m = KeybindAPI.getMousePosition();
                int scale = RenderAPI.getScaleFactor();
                guard("mouseScrolled", () -> {
                    Widget w = at(m[0] / scale, m[1] / scale);
                    if (!usable(w) || !w.mouseScrolled(m[0] / scale, m[1] / scale, wheel > 0 ? 1 : -1))
                        mouseScrolled(m[0] / scale, m[1] / scale, wheel > 0 ? 1 : -1);
                });
                break;
            default:  // DRAW: drawn at the end of the frame, see renderCurrent
        }
    }

    private static boolean usable(Widget w) {
        return w != null && w.isVisible() && w.isEnabled();
    }

    /** The topmost widget under the mouse. */
    private Widget at(int mouseX, int mouseY) {
        for (int i = widgets.size() - 1; i >= 0; i--) {
            if (widgets.get(i).isHovered(mouseX, mouseY)) return widgets.get(i);
        }
        return null;
    }

    /** A screen that keeps failing is closed, so that the player is never stuck in it. */
    private void guard(String what, Runnable r) {
        try {
            r.run();
        } catch (Throwable t) {
            StackTraceElement[] at = t.getStackTrace();
            Mc.debug("screen " + getClass().getName() + "." + what + " threw " + t + (at.length > 0 ? " at " + at[0] : ""));
            if (++failures == MAX_FAILURES) {
                Mc.debug("screen " + getClass().getName() + " failed " + MAX_FAILURES + " times and was closed");
                close();
            }
        }
    }
}
