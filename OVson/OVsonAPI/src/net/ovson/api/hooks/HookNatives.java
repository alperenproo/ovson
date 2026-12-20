package net.ovson.api.hooks;

/** Implemented by OVson's JavaHook. Internal. */
final class HookNatives {
    private HookNatives() {}

    /** Runs the transformers on a loaded class again; a JVMTI error code, 0 = fine. */
    static native int retransform(Class<?> c);

    /** Defines a class in the class loader of {@code neighbour}; false when it exists there already. */
    static native boolean define(Class<?> neighbour, String slashedName, byte[] bytes);

    /** Whether this thread is retransforming exactly this class (not one of the same name in another loader). */
    static native boolean isRetransforming(Class<?> c);
}
