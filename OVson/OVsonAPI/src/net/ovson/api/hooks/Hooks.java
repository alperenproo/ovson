package net.ovson.api.hooks;

import net.ovson.api.OVsonPlugin;

/**
 * Runs your code before or after any Minecraft method, whenever the game
 * calls it. Classes, methods and descriptors use MCP 1.8.9 names and work on
 * every client.
 *
 * <pre>
 * Hooks.before(this, "net.minecraft.client.renderer.entity.RenderManager", "doRenderEntity",
 *         "(Lnet/minecraft/entity/Entity;DDDFFZ)Z", call -&gt; {
 *     if (shouldHide(call.getArg(0))) call.cancel();
 * });
 * </pre>
 *
 * <ul>
 *   <li>The hook ends when the plugin is turned off.</li>
 *   <li>Name the class that declares the method. Subclasses that override it
 *       without calling super are not covered.</li>
 *   <li>Constructors, native and abstract methods cannot be hooked.</li>
 *   <li>The handler runs on the thread that calls the method and inside it:
 *       keep it short. A handler that throws is logged and the game goes on;
 *       after 10 errors it is turned off.</li>
 *   <li>When it cannot be installed, {@link Hook#getError()} and
 *       api_debug.log say why.</li>
 * </ul>
 *
 * Since API 1.4.
 */
public final class Hooks {
    private Hooks() {}

    /** Runs {@code handler} before the method: it can change arguments or cancel the call. */
    public static Hook before(OVsonPlugin plugin, String owner, String method, String desc, HookHandler handler) {
        return HookManager.add(loaderOf(plugin), owner, method, desc, true, handler);
    }

    /** Runs {@code handler} after the method returned: it can change the result. Not called when the method throws. */
    public static Hook after(OVsonPlugin plugin, String owner, String method, String desc, HookHandler handler) {
        return HookManager.add(loaderOf(plugin), owner, method, desc, false, handler);
    }

    private static ClassLoader loaderOf(OVsonPlugin plugin) {
        if (plugin == null) throw new IllegalArgumentException("plugin is null");
        return plugin.getClass().getClassLoader();
    }
}
