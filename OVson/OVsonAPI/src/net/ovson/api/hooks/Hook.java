package net.ovson.api.hooks;

import java.util.Collections;
import java.util.concurrent.atomic.AtomicInteger;

/** A hook made with {@link Hooks}. It ends with the plugin; {@link #remove} ends it earlier. */
public final class Hook {
    final ClassLoader owner;
    final HookManager.Target target;  // null when the method cannot be hooked
    final boolean before;
    final HookHandler handler;
    private final String error;
    /** Set while the handler runs on a thread: calls it makes itself are not hooked again. */
    final ThreadLocal<Boolean> running = new ThreadLocal<>();
    final AtomicInteger failures = new AtomicInteger();

    Hook(ClassLoader owner, HookManager.Target target, boolean before, HookHandler handler, String error) {
        this.owner = owner;
        this.target = target;
        this.before = before;
        this.handler = handler;
        this.error = error;
    }

    /**
     * Whether the hook is in the game. While OVson is being injected,
     * onEnable runs a moment before hooks can be installed: it is false then
     * and becomes true shortly after.
     */
    public boolean isActive() {
        return target != null && target.isInstalled(this);
    }

    /** Why the hook could not be installed, or null. */
    public String getError() {
        return target == null ? error : target.error;
    }

    public void remove() {
        if (target != null) HookManager.remove(Collections.singletonList(this));
    }
}
