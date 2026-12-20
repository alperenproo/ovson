package net.ovson.api.input;

import net.ovson.api.internal.ApiRuntime;
import net.ovson.api.internal.Game;
import net.ovson.api.internal.Mc;

import java.lang.reflect.Method;

/**
 * Keyboard / mouse state and Minecraft key bindings.
 *
 * Key codes are LWJGL codes (the ones Minecraft uses, e.g. 57 = SPACE,
 * 42 = LSHIFT); see org.lwjgl.input.Keyboard. Mouse buttons: 0 left,
 * 1 right, 2 middle.
 *
 * Binding names are Minecraft's descriptions ("key.jump", "key.attack",
 * "key.sneak", ...); the "key." prefix may be left out ("jump").
 */
public final class KeybindAPI {
    private KeybindAPI() {}

    private static Method keyboardIsKeyDown;
    private static Method mouseIsButtonDown;
    private static Method mouseGetX;
    private static Method mouseGetY;

    private static Method lwjgl(String cls, String name, Class<?>... params) {
        try {
            Class<?> c = Class.forName(cls, false, KeybindAPI.class.getClassLoader());
            return c.getMethod(name, params);
        } catch (Throwable t) {
            Mc.debug("LWJGL method missing: " + cls + "." + name);
            return null;
        }
    }

    private static Object invoke(Method m, Object... args) {
        try {
            return m == null ? null : m.invoke(null, args);
        } catch (Throwable t) {
            return null;
        }
    }

    /** True while the key (LWJGL code) is physically held. */
    public static boolean isKeyDown(int key) {
        if (key <= 0) return false;
        if (keyboardIsKeyDown == null) keyboardIsKeyDown = lwjgl("org.lwjgl.input.Keyboard", "isKeyDown", int.class);
        return Mc.getBool0(invoke(keyboardIsKeyDown, key));
    }

    private static Method mouseEventWheel;

    /** Wheel movement of the mouse event being handled (internal). */
    public static int getEventWheel() {
        if (mouseEventWheel == null) mouseEventWheel = lwjgl("org.lwjgl.input.Mouse", "getEventDWheel");
        return Mc.getInt0(invoke(mouseEventWheel));
    }

    private static Method displayActive;

    /** Whether the game window is in front; true when that is unknown (internal). */
    public static boolean isWindowActive() {
        if (displayActive == null) displayActive = lwjgl("org.lwjgl.opengl.Display", "isActive");
        return !Boolean.FALSE.equals(invoke(displayActive));
    }

    private static Method enableRepeat;

    /** Whether a held key sends key events again and again (internal). */
    public static void setRepeat(boolean on) {
        if (enableRepeat == null) enableRepeat = lwjgl("org.lwjgl.input.Keyboard", "enableRepeatEvents", boolean.class);
        invoke(enableRepeat, on);
    }

    public static boolean isMouseDown(int button) {
        if (mouseIsButtonDown == null) mouseIsButtonDown = lwjgl("org.lwjgl.input.Mouse", "isButtonDown", int.class);
        return Mc.getBool0(invoke(mouseIsButtonDown, button));
    }

    /** The KeyBinding object for a description, or null. */
    private static Object binding(String bindName) {
        if (bindName == null) return null;
        String want = bindName.startsWith("key.") ? bindName : "key." + bindName;
        Object arr = Mc.get(Game.settings(), Game.GAME_SETTINGS, "keyBindings");
        if (!(arr instanceof Object[])) return null;
        for (Object kb : (Object[]) arr) {
            Object d = Mc.call(kb, Game.KEY_BINDING, "getKeyDescription", "()Ljava/lang/String;");
            if (d != null && (d.toString().equalsIgnoreCase(want) || d.toString().equalsIgnoreCase(bindName))) return kb;
        }
        return null;
    }

    /** Whether the binding is held (physically or via setPressed). */
    public static boolean isPressed(String bindName) {
        return Mc.getBool0(Mc.call(binding(bindName), Game.KEY_BINDING, "isKeyDown", "()Z"));
    }

    /**
     * Holds or releases a binding as if its key were pressed. Pressing also
     * counts one key press (so e.g. "attack" clicks once).
     */
    public static void setPressed(String bindName, boolean pressed) {
        Object kb = binding(bindName);
        if (kb == null) return;
        Mc.set(kb, Game.KEY_BINDING, "pressed", pressed);
        if (pressed) {
            Mc.set(kb, Game.KEY_BINDING, "pressTime", Mc.getInt(kb, Game.KEY_BINDING, "pressTime") + 1);
        }
    }

    /** LWJGL key code the binding is set to (negative = mouse button - 100). */
    public static int getKeyCode(String bindName) {
        return Mc.getInt0(Mc.call(binding(bindName), Game.KEY_BINDING, "getKeyCode", "()I"));
    }

    /** One left click (attack / break), like pressing the mouse button. */
    public static void leftClick() {
        Game.runOnMain(() -> {
            Mc.set(Game.mc(), Game.MINECRAFT, "leftClickCounter", 0);
            Mc.call(Game.mc(), Game.MINECRAFT, "clickMouse", "()V");
        });
    }

    /** One right click (use / place). */
    public static void rightClick() {
        Game.runOnMain(() -> Mc.call(Game.mc(), Game.MINECRAFT, "rightClickMouse", "()V"));
    }

    /** Mouse wheel movement since the last call (positive = up). */
    public static int getScroll() {
        return ApiRuntime.takeScroll();
    }

    /** {x, y} of the cursor in window pixels, origin top-left. */
    public static int[] getMousePosition() {
        if (mouseGetX == null) mouseGetX = lwjgl("org.lwjgl.input.Mouse", "getX");
        if (mouseGetY == null) mouseGetY = lwjgl("org.lwjgl.input.Mouse", "getY");
        int x = Mc.getInt0(invoke(mouseGetX));
        int y = Mc.getInt0(invoke(mouseGetY));
        int h = Mc.getInt(Game.mc(), Game.MINECRAFT, "displayHeight");
        return new int[]{x, h > 0 ? h - y - 1 : y};
    }
}
