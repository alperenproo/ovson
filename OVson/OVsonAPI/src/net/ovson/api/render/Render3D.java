package net.ovson.api.render;

import net.ovson.api.internal.ApiRuntime;
import net.ovson.api.internal.Game;
import net.ovson.api.internal.GlCache;
import net.ovson.api.internal.Mc;
import net.ovson.api.internal.NativeRender;
import net.ovson.api.model.Entity;
import net.ovson.api.model.ItemStack;
import net.ovson.api.model.Vec3;

import java.util.List;

/**
 * Shapes in the world, for {@code Render3DEvent}; calls outside it do nothing.
 * Positions are world coordinates, sizes are blocks, line widths are pixels,
 * colors are ARGB.
 *
 * <pre>
 * Render3D.throughWalls(false);                        // blocks hide what follows
 * Render3D.sphere(pos, 1.5, 0x4000AAFF);
 * Render3D.panel(pos.add(0, 3, 0), 1f, () -&gt; {         // any 2D drawing, in the world
 *     RenderAPI.drawRoundedRect(-40, 0, 80, 20, 4, 0xA0000000);
 *     RenderAPI.drawCenteredString("Base", 0, 6, 0xFFFFFFFF);
 * });
 * </pre>
 *
 * {@link #throughWalls} and {@link #additive} go back to their defaults after
 * every event handler. Since API 1.4.
 */
public final class Render3D {
    private Render3D() {}

    /** How {@link #mesh} connects its points. */
    public enum Mode { LINES, LINE_STRIP, TRIANGLES, TRIANGLE_STRIP, TRIANGLE_FAN, QUADS }

    /** Steps around a circle. */
    private static final int ROUND = 48;

    // ------------------------------------------------------------------ state

    /**
     * Whether what follows is visible through blocks and entities (the
     * default). This also applies to the 3D methods of {@link RenderAPI}.
     */
    public static void throughWalls(boolean on) {
        NativeRender.depth3D(!on);
    }

    /** Adds the colors to the picture behind them, so that overlapping shapes glow. Default: off. */
    public static void additive(boolean on) {
        NativeRender.additive3D(on);
    }

    /**
     * Draws with {@code pos} as the origin, turned and scaled around it. In
     * {@code drawing}, positions are relative: {@code new Vec3(0, 1, 0)} is one
     * block above pos. Can be nested.
     *
     * @param yaw   degrees like a player's: 0 leaves +z to the south, 90 turns it to the west
     * @param pitch degrees, positive looks down
     */
    public static void at(Vec3 pos, float yaw, float pitch, float scale, Runnable drawing) {
        if (pos == null || drawing == null) return;
        if (!NativeRender.pushSpace(pos.x, pos.y, pos.z, yaw, pitch, scale)) return;
        try {
            drawing.run();
        } finally {
            NativeRender.popSpace();
        }
    }

    /**
     * Draws with the 2D methods of {@link RenderAPI} on a panel that faces the
     * camera. (0, 0) is {@code pos}, x goes right, y goes down; at scale 1, 40
     * units are one block and text has the size of a name tag. Blur, bloom,
     * scissor and drawItem do not work on a panel.
     */
    public static void panel(Vec3 pos, float scale, Runnable drawing) {
        panel(pos, 0, 0, scale, true, drawing);
    }

    /** A panel that stays turned to yaw/pitch, like a sign: its front looks in that direction. */
    public static void panel(Vec3 pos, float yaw, float pitch, float scale, Runnable drawing) {
        panel(pos, yaw, pitch, scale, false, drawing);
    }

    private static void panel(Vec3 pos, float yaw, float pitch, float scale, boolean faceCamera, Runnable drawing) {
        if (pos == null || drawing == null) return;
        if (!NativeRender.beginPanel(pos.x, pos.y, pos.z, yaw, pitch, scale, faceCamera)) return;
        try {
            drawing.run();
        } finally {
            NativeRender.endPanel();
        }
    }

    /**
     * Everything drawn in {@code drawing} also glows.
     *
     * @param radius   how far the glow reaches, in pixels (up to 64)
     * @param strength 1 is normal, up to 4
     */
    public static void bloom(int radius, float strength, Runnable drawing) {
        if (drawing == null) return;
        boolean on = NativeRender.beginGlow3D();
        try {
            drawing.run();
        } finally {
            if (on) NativeRender.endGlow3D(radius, strength);
        }
    }

    /**
     * For closed, opaque shapes: their front hides their back and each other,
     * whatever the order. {@link #throughWalls} must be set before it.
     */
    public static void solid(Runnable drawing) {
        if (drawing == null) return;
        boolean on = NativeRender.beginSolid();
        try {
            drawing.run();
        } finally {
            if (on) NativeRender.endSolid();
        }
    }

    // --------------------------------------------------------------- entities

    /**
     * A line around an entity's real shape, with its armor and held item. Only
     * the parts you can see: walls hide the rest.
     *
     * @param width pixels, up to 32
     */
    public static void entityOutline(Entity entity, float partialTicks, float width, int color) {
        entity(entity, partialTicks, width, false, color, 0, false);
    }

    /** Like {@link #entityOutline}, but the line fades out: a glow of that color. */
    public static void entityGlow(Entity entity, float partialTicks, float width, int color) {
        entity(entity, partialTicks, width, true, color, 0, false);
    }

    /** Paints an entity's visible shape in one color; a transparent color tints it. */
    public static void entityFill(Entity entity, float partialTicks, int color) {
        entity(entity, partialTicks, 0, false, 0, color, false);
    }

    /**
     * Outline and fill together, with every choice.
     *
     * @param soft         the outline fades out
     * @param outlineColor 0 for none
     * @param fillColor    0 for none
     * @param throughWalls also draws the parts behind blocks. Seeing players through
     *                     walls is cheating on Hypixel and most servers and gets you banned
     */
    public static void entity(Entity entity, float partialTicks, float width, boolean soft, int outlineColor,
                              int fillColor, boolean throughWalls) {
        net.ovson.api.internal.EntityShape.draw(entity, partialTicks, width, soft, outlineColor, fillColor, throughWalls);
    }

    // ------------------------------------------------------------------ lines

    public static void line(Vec3 from, Vec3 to, float width, int color) {
        line(from, to, width, color, color);
    }

    /** A line that changes from one color to the other. */
    public static void line(Vec3 from, Vec3 to, float width, int fromColor, int toColor) {
        if (from == null || to == null) return;
        new Points(2).add(from, fromColor).add(to, toColor).draw(Mode.LINES, width);
    }

    /** Connected lines through all points. */
    public static void path(List<Vec3> points, float width, int color) {
        path(points, width, color, color);
    }

    /** The color changes along the path; a transparent {@code startColor} makes a fading trail. */
    public static void path(List<Vec3> points, float width, int startColor, int endColor) {
        if (points == null || points.size() < 2) return;
        Points p = new Points(points.size());
        int i = 0;
        for (Vec3 v : points) {
            float t = i++ / (float) (points.size() - 1);
            if (v != null) p.add(v, RenderAPI.lerpColor(startColor, endColor, t));
        }
        p.draw(Mode.LINE_STRIP, width);
    }

    /** A curve between two points that rises {@code height} blocks above their middle. */
    public static void arc(Vec3 from, Vec3 to, double height, float width, int color) {
        if (from == null || to == null) return;
        Points p = new Points(ROUND + 1);
        for (int i = 0; i <= ROUND; i++) {
            double t = i / (double) ROUND;
            p.add(from.lerp(to, t).add(0, 4 * height * t * (1 - t), 0), color);
        }
        p.draw(Mode.LINE_STRIP, width);
    }

    /** A line with a head at {@code to}. */
    public static void arrow(Vec3 from, Vec3 to, float width, int color) {
        if (from == null || to == null) return;
        Vec3 dir = to.subtract(from);
        double length = dir.length();
        if (length == 0) return;
        dir = dir.multiply(1 / length);
        double head = Math.min(0.4, length * 0.4), radius = head * 0.35;
        Vec3 neck = to.subtract(dir.multiply(head));
        line(from, neck, width, color);
        Vec3 side = dir.cross(Math.abs(dir.y) > 0.99 ? new Vec3(1, 0, 0) : new Vec3(0, 1, 0)).normalize();
        Vec3 up = side.cross(dir);
        Points p = new Points(14).add(to, color);
        for (int i = 0; i <= 12; i++) {
            double a = Math.PI * 2 * i / 12;
            p.add(neck.add(side.multiply(Math.cos(a) * radius)).add(up.multiply(Math.sin(a) * radius)), color);
        }
        p.draw(Mode.TRIANGLE_FAN, 1);
    }

    // ------------------------------------------------------------------ boxes

    public static void box(Vec3 min, Vec3 max, int color) {
        gradientBox(min, max, color, color);
    }

    /** A filled box that changes color from the bottom to the top. */
    public static void gradientBox(Vec3 min, Vec3 max, int bottomColor, int topColor) {
        if (min == null || max == null) return;
        Points p = new Points(24);
        double[] x = {min.x, max.x, max.x, min.x}, z = {min.z, min.z, max.z, max.z};
        for (int i = 0; i < 4; i++) p.add(x[i], min.y, z[i], bottomColor);
        for (int i = 0; i < 4; i++) p.add(x[i], max.y, z[i], topColor);
        for (int i = 0; i < 4; i++) {
            int n = (i + 1) % 4;
            p.add(x[i], min.y, z[i], bottomColor).add(x[n], min.y, z[n], bottomColor)
                    .add(x[n], max.y, z[n], topColor).add(x[i], max.y, z[i], topColor);
        }
        p.draw(Mode.QUADS, 1);
    }

    public static void boxOutline(Vec3 min, Vec3 max, float width, int color) {
        if (min == null || max == null) return;
        Points p = new Points(24);
        for (int i = 0; i < 4; i++) {
            boolean a = (i & 1) == 0, b = (i & 2) == 0;
            double x = a ? min.x : max.x, y = a ? min.y : max.y, y2 = b ? min.y : max.y, z = b ? min.z : max.z;
            p.add(min.x, y, z, color).add(max.x, y, z, color);
            p.add(x, min.y, z, color).add(x, max.y, z, color);
            p.add(x, y2, min.z, color).add(x, y2, max.z, color);
        }
        p.draw(Mode.LINES, width);
    }

    /**
     * Only the corners of a box outline.
     *
     * @param part how much of every edge is drawn from each end: 0.25 leaves the middle half open
     */
    public static void cornerBox(Vec3 min, Vec3 max, double part, float width, int color) {
        if (min == null || max == null) return;
        double f = Math.max(0, Math.min(0.5, part));
        double dx = (max.x - min.x) * f, dy = (max.y - min.y) * f, dz = (max.z - min.z) * f;
        Points p = new Points(48);
        for (int i = 0; i < 8; i++) {
            boolean left = (i & 1) == 0, low = (i & 2) == 0, front = (i & 4) == 0;
            double x = left ? min.x : max.x, y = low ? min.y : max.y, z = front ? min.z : max.z;
            p.add(x, y, z, color).add(left ? x + dx : x - dx, y, z, color);
            p.add(x, y, z, color).add(x, low ? y + dy : y - dy, z, color);
            p.add(x, y, z, color).add(x, y, front ? z + dz : z - dz, color);
        }
        p.draw(Mode.LINES, width);
    }

    /** {min, max} of the entity's hitbox where it is drawn now, for the box methods; null when it is gone. */
    public static Vec3[] entityBox(Entity entity, float partialTicks) {
        Object e = entity == null ? null : Game.toMc(entity);
        Object bb = e == null ? null : Mc.call(e, Game.ENTITY, "getEntityBoundingBox", "()Lnet/minecraft/util/AxisAlignedBB;");
        if (bb == null) return null;
        Vec3 offset = entity.getRenderPosition(partialTicks).subtract(Game.position(e));
        Vec3[] box = corners(bb);
        return new Vec3[]{box[0].add(offset), box[1].add(offset)};
    }

    /** {min, max} of the block's real shape (slab, bed, chest, ...); null for air and when not in a world. */
    public static Vec3[] blockBox(int x, int y, int z) {
        Object world = Game.world();
        if (world == null) return null;
        Object pos = Game.blockPos(x, y, z);
        Object state = Mc.call(world, Game.WORLD, "getBlockState",
                "(Lnet/minecraft/util/BlockPos;)Lnet/minecraft/block/state/IBlockState;", pos);
        Object block = Mc.call(state, "net.minecraft.block.state.IBlockState", "getBlock", "()Lnet/minecraft/block/Block;");
        if (block == null || Mc.isInstance("net.minecraft.block.BlockAir", block)) return null;
        Mc.call(block, Game.BLOCK, "setBlockBoundsBasedOnState",
                "(Lnet/minecraft/world/IBlockAccess;Lnet/minecraft/util/BlockPos;)V", world, pos);
        Object bb = Mc.call(block, Game.BLOCK, "getSelectedBoundingBox",
                "(Lnet/minecraft/world/World;Lnet/minecraft/util/BlockPos;)Lnet/minecraft/util/AxisAlignedBB;", world, pos);
        return bb == null ? null : corners(bb);
    }

    private static Vec3[] corners(Object bb) {
        String c = Game.AABB;
        return new Vec3[]{
                new Vec3(Mc.getDouble(bb, c, "minX"), Mc.getDouble(bb, c, "minY"), Mc.getDouble(bb, c, "minZ")),
                new Vec3(Mc.getDouble(bb, c, "maxX"), Mc.getDouble(bb, c, "maxY"), Mc.getDouble(bb, c, "maxZ"))};
    }

    /** The block in its real shape; a color of 0 leaves out the fill or the outline. */
    public static void block(int x, int y, int z, int fillColor, int outlineColor) {
        Vec3[] b = blockBox(x, y, z);
        if (b == null) return;
        if (fillColor != 0) box(b[0], b[1], fillColor);
        if (outlineColor != 0) boxOutline(b[0], b[1], 2, outlineColor);
    }

    /**
     * One side of a block.
     *
     * @param face up, down, north, south, west or east
     */
    public static void blockFace(int x, int y, int z, String face, int color) {
        if (face == null) return;
        Vec3 o = new Vec3(x, y, z);
        switch (face.toLowerCase(java.util.Locale.ROOT)) {
            case "up":    quad(o.add(0, 1, 0), o.add(1, 1, 0), o.add(1, 1, 1), o.add(0, 1, 1), color); break;
            case "down":  quad(o, o.add(1, 0, 0), o.add(1, 0, 1), o.add(0, 0, 1), color); break;
            case "north": quad(o, o.add(1, 0, 0), o.add(1, 1, 0), o.add(0, 1, 0), color); break;
            case "south": quad(o.add(0, 0, 1), o.add(1, 0, 1), o.add(1, 1, 1), o.add(0, 1, 1), color); break;
            case "west":  quad(o, o.add(0, 0, 1), o.add(0, 1, 1), o.add(0, 1, 0), color); break;
            case "east":  quad(o.add(1, 0, 0), o.add(1, 0, 1), o.add(1, 1, 1), o.add(1, 1, 0), color); break;
            default:
        }
    }

    // ----------------------------------------------------------- round shapes

    /** A flat circle line. For a standing one, draw it inside {@link #at} with pitch 90. */
    public static void circle(Vec3 center, double radius, float width, int color) {
        if (center == null) return;
        Points p = new Points(ROUND + 1);
        for (int i = 0; i <= ROUND; i++) p.add(around(center, radius, i, 0), color);
        p.draw(Mode.LINE_STRIP, width);
    }

    /** A flat filled ring; an inner radius of 0 is a full disc. A transparent color on one side fades it out. */
    public static void ring(Vec3 center, double innerRadius, double outerRadius, int innerColor, int outerColor) {
        if (center == null) return;
        Points p = new Points((ROUND + 1) * 2);
        for (int i = 0; i <= ROUND; i++)
            p.add(around(center, innerRadius, i, 0), innerColor).add(around(center, outerRadius, i, 0), outerColor);
        p.draw(Mode.TRIANGLE_STRIP, 1);
    }

    public static void sphere(Vec3 center, double radius, int color) {
        if (center == null) return;
        int rows = ROUND / 3;
        Points p = new Points(rows * ROUND * 4);
        for (int r = 0; r < rows; r++) {
            double a = Math.PI * r / rows - Math.PI / 2, b = Math.PI * (r + 1) / rows - Math.PI / 2;
            double ra = Math.cos(a) * radius, rb = Math.cos(b) * radius, ya = Math.sin(a) * radius, yb = Math.sin(b) * radius;
            for (int i = 0; i < ROUND; i++) {
                p.add(around(center, ra, i, ya), color).add(around(center, ra, i + 1, ya), color)
                        .add(around(center, rb, i + 1, yb), color).add(around(center, rb, i, yb), color);
            }
        }
        p.draw(Mode.QUADS, 1);
    }

    /** A sphere of lines, like a globe. */
    public static void sphereOutline(Vec3 center, double radius, float width, int color) {
        if (center == null) return;
        for (int r = 1; r < 8; r++) {
            double a = Math.PI * r / 8 - Math.PI / 2;
            circle(center.add(0, Math.sin(a) * radius, 0), Math.cos(a) * radius, width, color);
        }
        for (int m = 0; m < 6; m++) {
            double yaw = Math.PI * m / 6;
            Points p = new Points(ROUND + 1);
            for (int i = 0; i <= ROUND; i++) {
                double a = Math.PI * 2 * i / ROUND, h = Math.cos(a) * radius;
                p.add(center.add(Math.cos(yaw) * h, Math.sin(a) * radius, Math.sin(yaw) * h), color);
            }
            p.draw(Mode.LINE_STRIP, width);
        }
    }

    /** The side of a cylinder, open at both ends. A transparent top color makes a fading column. */
    public static void cylinder(Vec3 base, double radius, double height, int bottomColor, int topColor) {
        cone(base, radius, radius, height, bottomColor, topColor);
    }

    /** Like {@link #cylinder} with two radiuses; a top radius of 0 makes a pointed cone. */
    public static void cone(Vec3 base, double bottomRadius, double topRadius, double height, int bottomColor, int topColor) {
        if (base == null) return;
        Points p = new Points((ROUND + 1) * 2);
        for (int i = 0; i <= ROUND; i++)
            p.add(around(base, bottomRadius, i, 0), bottomColor).add(around(base, topRadius, i, height), topColor);
        p.draw(Mode.TRIANGLE_STRIP, 1);
    }

    private static Vec3 around(Vec3 center, double radius, int step, double y) {
        double a = Math.PI * 2 * (step % ROUND) / ROUND;
        return center.add(Math.cos(a) * radius, y, Math.sin(a) * radius);
    }

    // -------------------------------------------------- triangles, quads, mesh

    public static void triangle(Vec3 a, Vec3 b, Vec3 c, int color) {
        if (a == null || b == null || c == null) return;
        new Points(3).add(a, color).add(b, color).add(c, color).draw(Mode.TRIANGLES, 1);
    }

    /** Four corners, in order around the shape. */
    public static void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, int color) {
        if (a == null || b == null || c == null || d == null) return;
        new Points(4).add(a, color).add(b, color).add(c, color).add(d, color).draw(Mode.QUADS, 1);
    }

    /**
     * Your own shape. Much faster than many single calls when there are
     * thousands of points.
     *
     * @param points x, y, z of every point
     * @param colors one color for everything, or one for every point
     * @param width  line width, for the two line modes
     */
    public static void mesh(Mode mode, double[] points, int[] colors, float width) {
        if (mode == null || points == null || colors == null) return;
        NativeRender.mesh3D(mode.ordinal(), points, colors, points.length / 3, width, 0, null);
    }

    // --------------------------------------------------------- images and items

    /** A picture that faces the camera, centered on pos; sizes in blocks. Nothing until it has loaded. */
    public static void image(Image image, Vec3 pos, float width, float height) {
        if (image == null || !image.isLoaded()) return;
        panel(pos, 1, () -> image.draw(-width * 20, -height * 20, width * 40, height * 40));
    }

    /** A texture stretched over four corners; {@code color} tints it (0xFFFFFFFF = unchanged). */
    public static void image(int textureId, Vec3 topLeft, Vec3 topRight, Vec3 bottomRight, Vec3 bottomLeft, int color) {
        if (textureId <= 0 || topLeft == null || topRight == null || bottomRight == null || bottomLeft == null) return;
        Points p = new Points(4).add(topLeft, color).add(topRight, color).add(bottomRight, color).add(bottomLeft, color);
        NativeRender.mesh3D(Mode.QUADS.ordinal(), p.xyz, p.colors, 4, 1, textureId, new float[]{0, 0, 1, 0, 1, 1, 0, 1});
    }

    /**
     * A real item or block model, as large as a dropped one at scale 1.
     *
     * @param item an API or Minecraft ItemStack
     * @param yaw  degrees; count it up to make the item spin
     */
    public static void item(Object item, Vec3 pos, float yaw, float scale) {
        Object stack = item instanceof ItemStack ? ApiRuntime.handleOf((ItemStack) item) : item;
        if (pos == null || stack == null || !Mc.isInstance(Game.ITEM_STACK, stack)) return;
        if (!NativeRender.beginItem3D(pos.x, pos.y, pos.z, yaw, scale)) return;
        String helper = "net.minecraft.client.renderer.RenderHelper";
        String transform = "net.minecraft.client.renderer.block.model.ItemCameraTransforms$TransformType";
        try {
            GlCache.beforeItem();
            Object ri = Mc.call(Game.mc(), Game.MINECRAFT, "getRenderItem",
                    "()Lnet/minecraft/client/renderer/entity/RenderItem;");
            Mc.callStatic(helper, "enableStandardItemLighting", "()V");
            Mc.call(ri, "net.minecraft.client.renderer.entity.RenderItem", "renderItem",
                    "(Lnet/minecraft/item/ItemStack;L" + transform.replace('.', '/') + ";)V",
                    stack, Mc.enumConst(transform, "GROUND"));
            Mc.callStatic(helper, "disableStandardItemLighting", "()V");
        } finally {
            NativeRender.endItem();
        }
    }

    /**
     * The real model of a block, see-through: a preview of a block that is not there.
     *
     * @param name    Minecraft's name of the block: "wool", "end_stone", "planks", ...
     * @param variant its data value, for example the wool color (0-15)
     * @param color   tints it; the alpha is how solid it looks: 0x80FFFFFF is half see-through
     */
    public static void ghostBlock(String name, int variant, int x, int y, int z, int color) {
        Object state = blockState(name, variant);
        if (state == null) return;
        Object mc = Game.mc();
        Object textures = Mc.call(mc, Game.MINECRAFT, "getTextureManager", "()Lnet/minecraft/client/renderer/texture/TextureManager;");
        Object dispatcher = Mc.call(mc, Game.MINECRAFT, "getBlockRendererDispatcher",
                "()Lnet/minecraft/client/renderer/BlockRendererDispatcher;");
        Object atlas = Mc.getStatic("net.minecraft.client.renderer.texture.TextureMap", "locationBlocksTexture");
        if (textures == null || dispatcher == null || atlas == null) return;
        if (!NativeRender.beginBlock3D(x, y, z, color)) return;
        try {
            GlCache.beforeItem();
            Mc.call(textures, "net.minecraft.client.renderer.texture.TextureManager", "bindTexture",
                    "(Lnet/minecraft/util/ResourceLocation;)V", atlas);
            Mc.call(dispatcher, "net.minecraft.client.renderer.BlockRendererDispatcher", "renderBlockBrightness",
                    "(Lnet/minecraft/block/state/IBlockState;F)V", state, 1f);
        } finally {
            NativeRender.endBlock3D();
        }
    }

    private static final java.util.Map<String, Object> STATES = new java.util.concurrent.ConcurrentHashMap<>();

    private static Object blockState(String name, int variant) {
        if (name == null) return null;
        String key = name + ":" + variant;
        Object state = STATES.get(key);
        if (state == null) {
            Object block = Mc.callStatic(Game.BLOCK, "getBlockFromName", "(Ljava/lang/String;)Lnet/minecraft/block/Block;", name);
            if (block == null) return null;
            state = Mc.call(block, Game.BLOCK, "getStateFromMeta", "(I)Lnet/minecraft/block/state/IBlockState;", variant);
            if (state != null) STATES.put(key, state);
        }
        return state;
    }

    // --------------------------------------------------------------- internal

    /** Puts {@link #throughWalls} and {@link #additive} back to their defaults (internal). */
    public static void reset() {
        try {
            NativeRender.reset3D();
        } catch (Throwable ignored) {}  // no native side in tests
    }

    private static final class Points {
        private final double[] xyz;
        private final int[] colors;
        private int count;

        Points(int size) {
            xyz = new double[size * 3];
            colors = new int[size];
        }

        Points add(Vec3 v, int color) {
            return add(v.x, v.y, v.z, color);
        }

        Points add(double x, double y, double z, int color) {
            xyz[count * 3] = x;
            xyz[count * 3 + 1] = y;
            xyz[count * 3 + 2] = z;
            colors[count++] = color;
            return this;
        }

        void draw(Mode mode, float width) {
            NativeRender.mesh3D(mode.ordinal(), xyz, colors, count, width, 0, null);
        }
    }
}
