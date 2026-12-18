package net.ovson.api.internal;

/**
 * GL drawing implemented in OVson (C++). Internal: use RenderAPI.
 *
 * 2D coordinates are Minecraft GUI units (window pixels / GUI scale),
 * origin top-left. 3D coordinates are world coordinates.
 */
public final class NativeRender {
    private NativeRender() {}

    // ---- frame setup (called by ApiRuntime) ----
    /**
     * Camera of the last world frame: model-view and projection (4x4, column-major) and camera position.
     * Null matrices keep the camera that begin3DWorld took and only update the window size and GUI scale.
     */
    static native void setCamera(float[] modelView, float[] projection, double camX, double camY, double camZ, int guiScale);
    static native boolean begin3D(float partialTicks);
    /** 3D inside world rendering: keeps Minecraft's live camera matrices; camera position given. */
    static native boolean begin3DWorld(double camX, double camY, double camZ);
    static native void end3D();
    static native void begin2D(int guiScale);
    static native void end2D();

    // ---- 2D ----
    public static native void rect(float x, float y, float w, float h, int color);
    public static native void roundedRect(float x, float y, float w, float h, float radius, int color);
    public static native void outline(float x, float y, float w, float h, float thickness, int color);
    public static native void roundedOutline(float x, float y, float w, float h, float radius, float thickness, int color);
    public static native void glow(float x, float y, float w, float h, float radius, int color, float intensity);
    public static native void gradientRect(float x, float y, float w, float h, int top, int bottom);
    public static native void line2D(float x1, float y1, float x2, float y2, float width, int color);
    public static native void circle(float x, float y, float radius, int color);
    public static native void image(int textureId, float x, float y, float w, float h);
    public static native void text(String text, float x, float y, int color, float scale, boolean shadow);
    public static native float textWidth(String text, float scale);
    public static native void scissor(float x, float y, float w, float h);
    public static native void noScissor();
    public static native void blur(float x, float y, float w, float h, int radius, float strength);
    public static native boolean beginBloom();
    public static native void applyBloom(int radius, float strength);
    public static native boolean beginItem(float x, float y, float scale);
    public static native void endItem();

    // ---- 3D (world coordinates) ----
    public static native void line3D(double x1, double y1, double z1, double x2, double y2, double z2, float width, int color);
    public static native void box3D(double minX, double minY, double minZ, double maxX, double maxY, double maxZ,
                                    int color, boolean filled, boolean outlined);
    public static native void plane3D(double x, double y, double z, float radius, int color);
    public static native void text3D(String text, double x, double y, double z, float scale, boolean centered,
                                     boolean background, int color);

    /** World -> window pixels {x, y, depth}, or null when behind the camera. */
    public static native float[] project(double x, double y, double z);
    /** Window pixels + depth (0 near .. 1 far) -> world {x, y, z}. */
    public static native double[] unproject(float x, float y, float depth);
}
