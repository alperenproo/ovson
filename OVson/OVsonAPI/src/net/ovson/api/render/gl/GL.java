package net.ovson.api.render.gl;
public final class GL {
    private GL() {}
    public static final int POINTS = 0;
    public static final int LINES = 1;
    public static final int LINE_STRIP = 3;
    public static final int TRIANGLES = 4;
    public static final int TRIANGLE_FAN = 6;
    public static final int QUADS = 7;
    public static final int POLYGON = 9;

    public static native void push();
    public static native void pop();
    public static native void translate(double x, double y, double z);
    public static native void rotate(float angle, float x, float y, float z);
    public static native void scale(double x, double y, double z);
    
    public static native void blend(boolean enabled);
    public static final int ZERO = 0, ONE = 1, SRC_ALPHA = 0x0302, ONE_MINUS_SRC_ALPHA = 0x0303;
    /**
     * Blend factors. blendFunc(SRC_ALPHA, ONE) adds light (glow, neon, lasers);
     * set it back with blendFunc(SRC_ALPHA, ONE_MINUS_SRC_ALPHA).
     */
    public static native void blendFunc(int src, int dst);
    public static native void alpha(boolean enabled);
    public static native void depth(boolean enabled);
    public static native void depthMask(boolean enabled);
    public static native void depthFunc(int func);
    /**
     * Maps depth to [near, far] (default 0, 1). depthRange(1, 1) with
     * depthFunc(GL_LEQUAL = 0x0203) draws only where nothing was drawn yet,
     * e.g. only in the sky. Set it back with depthRange(0, 1).
     */
    public static native void depthRange(double near, double far);
    public static native void cull(boolean enabled);
    public static native void lighting(boolean enabled);
    public static native void texture2d(boolean enabled);
    public static native void lineSmooth(boolean enabled);
    public static native void lineWidth(float width);
    public static native void polygonSmooth(boolean enabled);
    
    public static native void begin(int mode);
    public static native void end();
    public static native void vertex2(float x, float y);
    public static native void vertex3(double x, double y, double z);
    public static native void color4f(float r, float g, float b, float a);
    public static native void color(int hexColor);
    public static native void resetColor();
    public static native void colorMask(boolean r, boolean g, boolean b, boolean a);
    public static native void texCoord2(float u, float v);
    public static native void normal(float x, float y, float z);
    
    public static native void bindTexture(int id);
    public static native int getBoundTexture();
    /** Loads an image file (PNG/JPG/BMP/TGA) into a smooth, mipmapped texture. 0 on failure. */
    public static native int loadTexture(String path);

    /**
     * Loads image bytes into a texture, e.g. a PNG inside your plugin jar:
     * {@code GL.loadTextureBytes(readResource("/my/skin.png"), false)}.
     * smooth=false keeps pixel art sharp (Minecraft-style skins). 0 on failure.
     */
    public static native int loadTextureBytes(byte[] imageData, boolean smooth);

    public static native void deleteTexture(int id);

    // ---- display lists: record geometry once, replay it every frame ----
    /** Reserves a display list id (0 on failure). */
    public static native int genList();
    /** Starts recording GL calls into the list (they are not drawn now). */
    public static native void newList(int id);
    public static native void endList();
    /** Draws a recorded list (fast: one call instead of thousands). */
    public static native void callList(int id);
    public static native void deleteList(int id);
}
