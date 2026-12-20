package net.ovson.api.internal;

import java.lang.ref.PhantomReference;
import java.lang.ref.ReferenceQueue;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;

/**
 * Frees what an object keeps on the graphics card once nothing uses the object
 * any more, for example because its plugin was turned off. Internal.
 */
public final class Gpu {
    private Gpu() {}

    private static final ReferenceQueue<Object> QUEUE = new ReferenceQueue<>();
    private static final Set<Ref> REFS = ConcurrentHashMap.newKeySet();

    private static final class Ref extends PhantomReference<Object> {
        final Runnable free;

        Ref(Object owner, Runnable free) {
            super(owner, QUEUE);
            this.free = free;
        }
    }

    /** {@code free} runs on the render thread and must not refer to {@code owner}. */
    public static void track(Object owner, Runnable free) {
        REFS.add(new Ref(owner, free));
    }

    /** Every frame. */
    static void collect() {
        for (Object r; (r = QUEUE.poll()) != null; ) {
            if (REFS.remove(r)) ((Ref) r).free.run();
        }
    }
}
