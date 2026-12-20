package net.ovson.api.hook;

/**
 * Called from Minecraft methods that a plugin hooked (see
 * net.ovson.api.hooks.Hooks). OVson defines this class into Minecraft's class
 * loader, so it must only use JDK types. A copy from an earlier injection
 * stays in the game: never change these members. Internal.
 *
 * ctx = {this or null, arguments..., result, TRUE when cancelled}
 */
public final class HookBridge {
    private HookBridge() {}

    /** Gets ctx and the hook id; ~id after the method ran. Null = do nothing. */
    public static volatile java.util.function.ObjIntConsumer<Object[]> handler;

    /** Returns whether the method must not run. */
    public static boolean before(Object[] ctx, int id) {
        java.util.function.ObjIntConsumer<Object[]> h = handler;
        if (h == null) return false;
        try {
            h.accept(ctx, id);
        } catch (Throwable ignored) {
            // never break the game
        }
        return ctx[ctx.length - 1] != null;
    }

    public static void after(Object[] ctx, int id) {
        java.util.function.ObjIntConsumer<Object[]> h = handler;
        if (h == null) return;
        try {
            h.accept(ctx, ~id);
        } catch (Throwable ignored) {
        }
    }
}
