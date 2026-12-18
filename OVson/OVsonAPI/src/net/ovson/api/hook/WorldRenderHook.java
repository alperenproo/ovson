package net.ovson.api.hook;

/**
 * Called from Minecraft's EntityRenderer.renderWorldPass (injected by
 * {@link WorldRenderTransformer}) right before the hand is drawn - the same
 * place Forge fires RenderWorldLastEvent - and right after it. The world's
 * depth buffer and camera matrices are live at that point.
 *
 * This class is defined into Minecraft's class loader by OVson, so it must
 * only use JDK types. Internal.
 */
public final class WorldRenderHook {
    private WorldRenderHook() {}

    /** Set by the API runtime; receives partialTicks. Null = do nothing. */
    public static volatile java.util.function.Consumer<Float> listener;

    /** Frames in which the hook ran (lets the runtime know it is active). */
    public static volatile long calls;

    /**
     * Set by OVson once its motion blur natives are bound to this class
     * (a copy left by an older injection may not have them).
     */
    public static volatile boolean blurBound;

    public static void onRenderWorldLast(float partialTicks) {
        calls++;
        java.util.function.Consumer<Float> l = listener;
        if (l != null) {
            try {
                l.accept(partialTicks);
            } catch (Throwable ignored) {
                // never break Minecraft's render loop
            }
        }
        if (blurBound) {
            try {
                beforeHand();
            } catch (Throwable ignored) {
            }
        }
    }

    /** Right after the hand (held item) has been drawn. */
    public static void onAfterHand(float partialTicks) {
        if (!blurBound) return;
        try {
            afterHand();
        } catch (Throwable ignored) {
        }
    }

    /** Motion blur of the world, before the hand is drawn over it. */
    private static native void beforeHand();

    /** Motion blur of the hand, given its own strength. */
    private static native void afterHand();
}
