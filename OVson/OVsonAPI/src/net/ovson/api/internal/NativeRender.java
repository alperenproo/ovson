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

    /** Modes as in Render3D.Mode; one colour or one per point; uv only with a texture. */
    public static native void mesh3D(int mode, double[] points, int[] colors, int count, float width, int texture, float[] uv);
    public static native void depth3D(boolean on);
    public static native void additive3D(boolean on);
    public static native boolean pushSpace(double x, double y, double z, float yaw, float pitch, float scale);
    public static native void popSpace();
    public static native boolean beginPanel(double x, double y, double z, float yaw, float pitch, float scale, boolean faceCamera);
    public static native void endPanel();
    /** Ends with endItem. */
    public static native boolean beginItem3D(double x, double y, double z, float yaw, float scale);
    /** 2D drawing until popElement is moved and scaled. */
    public static native boolean pushElement(float x, float y, float scale);
    public static native void popElement();
    /** box: min x, y, z, max x, y, z. What is drawn until endEntity gets the outline and fill. */
    public static native boolean beginEntity(double[] box, boolean visibleOnly, int pad);
    public static native void endEntity(float width, boolean soft, int lineColor, int fillColor);
    public static native boolean beginGlow3D();
    public static native void endGlow3D(int radius, float strength);
    public static native boolean beginSolid();
    public static native void endSolid();
    public static native boolean beginBlock3D(double x, double y, double z, int tint);
    public static native void endBlock3D();
    public static native int listBegin();
    public static native void listEnd();
    public static native void listDraw(int id);
    public static native void listDelete(int id);
    public static native int shaderCompile(String vertex, String fragment, String[] error);
    public static native int shaderBegin(int id);
    public static native void shaderEnd(int previous);
    public static native void shaderUniform(int id, String name, float[] value);
    public static native void shaderTexture(int id, String name, int unit, int texture);
    public static native void shaderDelete(int id);
    /** Right x, y, z, up x, y, z of the screen in the world. */
    public static native void cameraAxes(float[] out);
    /** Puts the 3D state back to the defaults. */
    public static native void reset3D();

    /** World -> window pixels {x, y, depth}, or null when behind the camera. */
    public static native float[] project(double x, double y, double z);
    /** Window pixels + depth (0 near .. 1 far) -> world {x, y, z}. */
    public static native double[] unproject(float x, float y, float depth);
}
