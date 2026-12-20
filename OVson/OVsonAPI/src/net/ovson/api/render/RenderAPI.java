package net.ovson.api.render;

import net.ovson.api.internal.ApiRuntime;
import net.ovson.api.internal.Game;
import net.ovson.api.internal.GlCache;
import net.ovson.api.internal.Mc;
import net.ovson.api.internal.NativeRender;
import net.ovson.api.model.*;

/**
 * Drawing for plugins.
 *
 * <p><b>2D</b> (inside {@code Render2DEvent}): coordinates are Minecraft GUI
 * units like the vanilla HUD (window pixels / GUI scale), origin top-left.
 * Colors are ARGB ints (0xAARRGGBB; alpha 0 = invisible).</p>
 *
 * <p><b>3D</b> (inside {@code Render3DEvent}): world coordinates. Shapes are
 * drawn through walls (no depth test). More shapes, also ones that blocks
 * hide: {@link Render3D}.</p>
 *
 * <p>Calls outside those events do nothing.</p>
 */
public final class RenderAPI {
    private RenderAPI() {}

    // ------------------------------------------------------------------ 2D

    public static void drawRect(float x, float y, float width, float height, int color) {
        NativeRender.rect(x, y, width, height, color);
    }

    public static void drawRoundedRect(float x, float y, float width, float height, float radius, int color) {
        NativeRender.roundedRect(x, y, width, height, radius, color);
    }

    /** Rectangle border of the given thickness. */
    public static void drawOutline(float x, float y, float width, float height, float thickness, int color) {
        NativeRender.outline(x, y, width, height, thickness, color);
    }

    public static void drawRoundedOutline(float x, float y, float width, float height, float radius, float thickness, int color) {
        NativeRender.roundedOutline(x, y, width, height, radius, thickness, color);
    }

    /** Soft glow around a rounded rect (intensity ~0.1 - 1). */
    public static void drawGlow(float x, float y, float width, float height, float radius, int color, float intensity) {
        NativeRender.glow(x, y, width, height, radius, color, intensity);
    }

    /** Text in OVson's UI font, roughly Minecraft's text size. Supports §-colour codes. */
    public static void drawString(String text, float x, float y, int color) {
        NativeRender.text(text, x, y, color, 1.0f, false);
    }

    /** Text at a size multiplier (1 = normal) with an optional shadow. */
    public static void drawString(String text, float x, float y, int color, float scale, boolean shadow) {
        NativeRender.text(text, x, y, color, scale, shadow);
    }

    public static void drawCenteredString(String text, float centerX, float y, int color) {
        NativeRender.text(text, centerX - NativeRender.textWidth(text, 1.0f) / 2f, y, color, 1.0f, false);
    }

    /** Width of the text at normal size, in GUI units (rounded up). */
    public static int getStringWidth(String text) {
        return (int) Math.ceil(NativeRender.textWidth(text, 1.0f));
    }

    public static float getStringWidth(String text, float scale) {
        return NativeRender.textWidth(text, scale);
    }

    /** Line height of normal-size text in GUI units. */
    public static int getFontHeight() {
        return 9;
    }

    /** Vertical gradient from color1 (top) to color2 (bottom). */
    public static void drawGradientRect(float x, float y, float width, float height, int color1, int color2) {
        NativeRender.gradientRect(x, y, width, height, color1, color2);
    }

    public static void drawLine2D(float x1, float y1, float x2, float y2, float width, int color) {
        NativeRender.line2D(x1, y1, x2, y2, width, color);
    }

    public static void drawCircle(float x, float y, float radius, int color) {
        NativeRender.circle(x, y, radius, color);
    }

    /** Draws an OpenGL texture (e.g. from {@link Image}). */
    public static void drawImage(int textureId, float x, float y, float width, float height) {
        NativeRender.image(textureId, x, y, width, height);
    }

    /**
     * Draws an item icon (16x16 GUI units at scale 1). {@code item} is an
     * API {@link ItemStack} (from InventoryAPI / Entity) or a Minecraft ItemStack.
     */
    public static void drawItem(Object item, float x, float y, float scale) {
        Object stack = item instanceof ItemStack ? ApiRuntime.handleOf((ItemStack) item) : item;
        if (stack == null || !Mc.isInstance(Game.ITEM_STACK, stack)) return;
        if (!NativeRender.beginItem(x, y, scale)) return;
        try {
            GlCache.beforeItem();
            Object ri = Mc.call(Game.mc(), Game.MINECRAFT, "getRenderItem",
                    "()Lnet/minecraft/client/renderer/entity/RenderItem;");
            Mc.callStatic("net.minecraft.client.renderer.RenderHelper", "enableGUIStandardItemLighting", "()V");
            Mc.call(ri, "net.minecraft.client.renderer.entity.RenderItem", "renderItemAndEffectIntoGUI",
                    "(Lnet/minecraft/item/ItemStack;II)V", stack, 0, 0);
            Mc.callStatic("net.minecraft.client.renderer.RenderHelper", "disableStandardItemLighting", "()V");
        } finally {
            NativeRender.endItem();
        }
    }

    /** Screen size in GUI units. */
    public static int getDisplayWidth() {
        return (int) Math.ceil(Mc.getInt(Game.mc(), Game.MINECRAFT, "displayWidth") / (double) getScaleFactor());
    }

    public static int getDisplayHeight() {
        return (int) Math.ceil(Mc.getInt(Game.mc(), Game.MINECRAFT, "displayHeight") / (double) getScaleFactor());
    }

    /** Minecraft's GUI scale (window pixels per GUI unit). */
    public static int getScaleFactor() {
        return ApiRuntime.guiScale();
    }

    // ------------------------------------------------------------------ 3D

    /**
     * Camera (eye) position used by 3D rendering this frame. In
     * Render3DEvent the GL origin is this point: to draw something at world
     * position P with your own GL calls, translate by P - getCameraPosition().
     */
    public static Vec3 getCameraPosition(float partialTicks) {
        Object rm = Mc.call(Game.mc(), Game.MINECRAFT, "getRenderManager",
                "()Lnet/minecraft/client/renderer/entity/RenderManager;");
        String c = "net.minecraft.client.renderer.entity.RenderManager";
        if (rm != null) {
            return new Vec3(Mc.getDouble(rm, c, "viewerPosX"), Mc.getDouble(rm, c, "viewerPosY"), Mc.getDouble(rm, c, "viewerPosZ"));
        }
        Object view = Game.player();
        return view == null ? new Vec3(0, 0, 0) : new Entity(Game.entityId(view)).getRenderPosition(partialTicks);
    }

    public static void drawLine3D(Vec3 start, Vec3 end, float width, int color) {
        if (start == null || end == null) return;
        NativeRender.line3D(start.x, start.y, start.z, end.x, end.y, end.z, width, color);
    }

    /** The block at pos (any coordinates inside it). */
    public static void drawBlock(Vec3 pos, int color, boolean filled, boolean outlined) {
        if (pos == null) return;
        drawBlock((int) Math.floor(pos.x), (int) Math.floor(pos.y), (int) Math.floor(pos.z), color, filled, outlined);
    }

    public static void drawBlock(int x, int y, int z, int color, boolean filled, boolean outlined) {
        NativeRender.box3D(x, y, z, x + 1, y + 1, z + 1, color, filled, outlined);
    }

    /** The entity's hitbox at its interpolated render position. */
    public static void drawEntityBox(Entity entity, int color, float partialTicks, boolean filled, boolean outlined) {
        Object e = Game.toMc(entity);
        if (e == null) return;
        Object bb = Mc.call(e, Game.ENTITY, "getEntityBoundingBox", "()Lnet/minecraft/util/AxisAlignedBB;");
        if (bb == null) return;
        Vec3 now = Game.position(e);
        Vec3 render = entity.getRenderPosition(partialTicks);
        double ox = render.x - now.x, oy = render.y - now.y, oz = render.z - now.z;
        NativeRender.box3D(Mc.getDouble(bb, Game.AABB, "minX") + ox, Mc.getDouble(bb, Game.AABB, "minY") + oy,
                Mc.getDouble(bb, Game.AABB, "minZ") + oz, Mc.getDouble(bb, Game.AABB, "maxX") + ox,
                Mc.getDouble(bb, Game.AABB, "maxY") + oy, Mc.getDouble(bb, Game.AABB, "maxZ") + oz,
                color, filled, outlined);
    }

    /** Line from the centre of your view to the entity's body. */
    public static void drawTracer(Entity entity, float partialTicks, int color, float lineWidth) {
        Object e = Game.toMc(entity);
        Object self = Game.player();
        if (e == null || self == null) return;
        Vec3 target = entity.getRenderPosition(partialTicks);
        if (target == null) return;
        float h = Mc.getFloat(e, Game.ENTITY, "height");
        Vec3 eye = new Entity(Game.entityId(self)).getRenderPosition(partialTicks)
                .add(0, Mc.getFloat0(Mc.call(self, Game.ENTITY, "getEyeHeight", "()F")), 0);
        Vec3 look = Vec3.fromYawPitch(Mc.getFloat(self, Game.ENTITY, "rotationYaw"),
                Mc.getFloat(self, Game.ENTITY, "rotationPitch"));
        Vec3 from = eye.add(look.multiply(0.5));
        NativeRender.line3D(from.x, from.y, from.z, target.x, target.y + h / 2.0, target.z, lineWidth, color);
    }

    public static void drawFilledBox(Vec3 min, Vec3 max, int color) {
        if (min == null || max == null) return;
        NativeRender.box3D(min.x, min.y, min.z, max.x, max.y, max.z, color, true, false);
    }

    /** Flat filled circle on the ground at pos. */
    public static void drawPlane(Vec3 pos, float radius, int color) {
        if (pos == null) return;
        NativeRender.plane3D(pos.x, pos.y, pos.z, radius, color);
    }

    /** Thin vertical column (waypoint beam) from pos upward. */
    public static void drawBeam(Vec3 pos, float height, int color) {
        if (pos == null) return;
        NativeRender.box3D(pos.x - 0.1, pos.y, pos.z - 0.1, pos.x + 0.1, pos.y + height, pos.z + 0.1, color, true, false);
    }

    /** Text that faces the camera at a world position (scale 1 ~ nametag size). */
    public static void drawString3D(String text, Vec3 pos, float scale, boolean centered, boolean background, int color) {
        if (text == null || pos == null) return;
        NativeRender.text3D(text, pos.x, pos.y, pos.z, scale, centered, background, color);
    }

    /**
     * World position -> 2D coordinates {x, y, z=depth} for drawing in
     * Render2DEvent, or null when the point is behind you. {@code scale} is
     * the 2D unit you draw in: 0 = GUI units (RenderAPI default), 1 = pixels.
     * {@code partialTicks} is unused (the camera is already interpolated).
     */
    public static Vec3 worldToScreen(double x, double y, double z, float partialTicks, float scale) {
        float[] p = NativeRender.project(x, y, z);
        if (p == null) return null;
        float div = scale <= 0 ? getScaleFactor() : scale;
        return new Vec3(p[0] / div, p[1] / div, p[2]);
    }

    /** GUI coordinates + depth (0 near .. 1 far) -> world position. */
    public static Vec3 screenToWorld(int x, int y, float depth) {
        int s = getScaleFactor();
        double[] w = NativeRender.unproject(x * (float) s, y * (float) s, depth);
        return w == null ? null : new Vec3(w[0], w[1], w[2]);
    }

    // ------------------------------------------------------------- effects

    /** Kept for compatibility; blur needs no begin call. */
    public static void beginBlur() {}

    /** Blurs everything already drawn on the whole screen (draw your panels afterwards). */
    public static void applyBlur(int radius, float strength) {
        NativeRender.blur(0, 0, getDisplayWidth(), getDisplayHeight(), radius, strength);
    }

    /** Blurs what is behind the rectangle (frosted glass panel). */
    public static void blurRect(float x, float y, float width, float height, int radius, float strength) {
        NativeRender.blur(x, y, width, height, radius, strength);
    }

    /** Starts capturing drawing for a bloom (glow) effect; finish with applyBloom. */
    public static void beginBloom() {
        NativeRender.beginBloom();
    }

    /** Draws what was captured since beginBloom, plus a blurred glow of it. */
    public static void applyBloom(int radius, float strength) {
        NativeRender.applyBloom(radius, strength);
    }

    /** Clips 2D drawing to a rectangle in GUI units, top-left origin (same units as drawRect). */
    public static void enableScissor(int x, int y, int width, int height) {
        NativeRender.scissor(x, y, width, height);
    }

    public static void disableScissor() {
        NativeRender.noScissor();
    }

    // -------------------------------------------------------------- colors

    public static int rgba(int r, int g, int b, int a) {
        return ((a & 0xFF) << 24) | ((r & 0xFF) << 16) | ((g & 0xFF) << 8) | (b & 0xFF);
    }

    public static int rgb(int r, int g, int b) {
        return rgba(r, g, b, 255);
    }

    public static int rainbow(float offset, int speed) {
        if (speed <= 0) speed = 1;  // 0 would divide by zero
        float hue = ((System.currentTimeMillis() + (long) offset) % speed) / (float) speed;
        return java.awt.Color.HSBtoRGB(hue, 1.0f, 1.0f);
    }

    public static int lerpColor(int c1, int c2, float t) {
        int a1 = (c1 >> 24) & 0xFF; int r1 = (c1 >> 16) & 0xFF; int g1 = (c1 >> 8) & 0xFF; int b1 = c1 & 0xFF;
        int a2 = (c2 >> 24) & 0xFF; int r2 = (c2 >> 16) & 0xFF; int g2 = (c2 >> 8) & 0xFF; int b2 = c2 & 0xFF;
        int a = (int) (a1 + (a2 - a1) * t);
        int r = (int) (r1 + (r2 - r1) * t);
        int g = (int) (g1 + (g2 - g1) * t);
        int b = (int) (b1 + (b2 - b1) * t);
        return rgba(r, g, b, a);
    }
}
