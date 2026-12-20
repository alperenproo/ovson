package net.ovson.api.util;

import net.ovson.api.PluginManager;
import net.ovson.api.internal.Mc;
import net.ovson.api.internal.Owned;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ConcurrentLinkedQueue;

/**
 * Runs things later or again and again, in game ticks (20 a second):
 *
 * <pre>
 * Scheduler.after(40, () -&gt; ChatAPI.showClientMessage("2 seconds later"));
 * Scheduler.Task t = Scheduler.every(20, this::onceASecond);
 * t.cancel();
 * </pre>
 *
 * Tasks run on the client thread, so they may use the whole API. They can be
 * started from any thread and end when the plugin is turned off. For slow work
 * (files, web) use {@link Async}. Since API 1.4.
 */
public final class Scheduler {
    private Scheduler() {}

    private static final int MAX_FAILURES = 10;

    private static final ConcurrentLinkedQueue<Task> NEW = new ConcurrentLinkedQueue<>();
    private static final List<Task> TASKS = new ArrayList<>();  // client thread only
    private static volatile long now;

    public static final class Task {
        private final ClassLoader owner;
        private final Runnable action;
        private final int interval;
        private long due;
        private int failures;
        private volatile boolean active = true;

        private Task(ClassLoader owner, Runnable action, int delay, int interval) {
            this.owner = owner;
            this.action = action;
            this.interval = interval;
            this.due = now + Math.max(1, delay);
        }

        public void cancel() {
            active = false;
            Owned.remove(owner, this);
        }

        /** Whether it will still run. */
        public boolean isActive() {
            return active;
        }
    }

    /** Runs {@code action} once, {@code ticks} ticks from now (at least one). */
    public static Task after(int ticks, Runnable action) {
        return add(ticks, 0, action);
    }

    /** Runs {@code action} every {@code ticks} ticks, first after that many, until it is cancelled. */
    public static Task every(int ticks, Runnable action) {
        return add(ticks, Math.max(1, ticks), action);
    }

    private static Task add(int delay, int interval, Runnable action) {
        if (action == null) throw new IllegalArgumentException("action is null");
        Task t = new Task(Owned.ownerOf(action), action, delay, interval);
        if (Owned.add(t.owner, t, () -> t.active = false)) NEW.add(t);
        else t.active = false;
        return t;
    }

    /** Every game tick (internal). */
    public static void tick() {
        now++;
        for (Task t; (t = NEW.poll()) != null; ) TASKS.add(t);
        if (TASKS.isEmpty()) return;
        for (int i = 0, n = TASKS.size(); i < n; i++) {
            Task t = TASKS.get(i);
            if (!t.active || now < t.due) continue;
            if (t.interval == 0) t.cancel();
            else t.due = now + t.interval;
            try {
                t.action.run();
                t.failures = 0;
            } catch (Throwable e) {
                StackTraceElement[] at = e.getStackTrace();
                Mc.debug("task of " + PluginManager.nameOf(t.owner) + " threw " + e + (at.length > 0 ? " at " + at[0] : ""));
                if (++t.failures == MAX_FAILURES) {
                    Mc.debug("the task failed " + MAX_FAILURES + " times in a row and was stopped");
                    t.cancel();
                }
            }
        }
        TASKS.removeIf(t -> !t.active);
    }
}
