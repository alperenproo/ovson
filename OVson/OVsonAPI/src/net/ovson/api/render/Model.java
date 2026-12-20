package net.ovson.api.render;

import net.ovson.api.internal.Gpu;
import net.ovson.api.internal.NativeRender;
import net.ovson.api.model.Vec3;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * A shape that is kept on the graphics card: made once, then drawn as often as
 * you like for almost nothing.
 *
 * <pre>
 * // many shapes as one
 * Model marks = Model.record(() -&gt; {
 *     for (Vec3 b : blocks) Render3D.boxOutline(b, b.add(1, 1, 1), 2, 0xFFFF5555);   // relative to where it is drawn
 * });
 * marks.draw(new Vec3(0, 0, 0));
 *
 * // a model file from your jar
 * Model hat = Model.obj(Resources.readText(MyPlugin.class, "/hat.obj"), new Image(Resources.read(MyPlugin.class, "/hat.png")));
 * hat.draw(headPosition, yaw, 0, 0.5f);
 * </pre>
 *
 * Draw it in Render3DEvent. It is freed when you drop it. Since API 1.4.
 */
public final class Model {
    private final int[] list = {0};
    private final boolean solid;
    private Runnable drawing;
    private Image texture;
    private Vec3 min, max;

    private Model(Runnable drawing, boolean solid) {
        this.drawing = drawing;
        this.solid = solid;
        int[] id = list;
        Gpu.track(this, () -> NativeRender.listDelete(id[0]));
    }

    /**
     * Keeps what {@code drawing} draws. It runs once, at the first draw, and may
     * use the shapes, lines, meshes and images-on-corners of {@link Render3D} and
     * {@link Render3D#at}; text, panels, items, entities, shaders and the
     * throughWalls/additive settings cannot be kept (set those around draw).
     */
    public static Model record(Runnable drawing) {
        return new Model(drawing, false);
    }

    /** A Wavefront .obj file, white. */
    public static Model obj(String obj) {
        return obj(obj, null, null);
    }

    public static Model obj(String obj, Image texture) {
        return obj(obj, null, texture);
    }

    /**
     * @param mtl     the text of the .mtl file for the colors of its materials, or null
     * @param texture one picture for the whole model, or null
     */
    public static Model obj(String obj, String mtl, Image texture) {
        Obj o = new Obj(obj == null ? "" : obj, mtl == null ? "" : mtl);
        Model m = new Model(() -> NativeRender.mesh3D(Render3D.Mode.TRIANGLES.ordinal(), o.points, o.colors,
                o.colors.length, 1, texture == null ? 0 : texture.getTextureId(), o.uvs), true);
        m.texture = texture;
        m.min = o.min;
        m.max = o.max;
        return m;
    }

    /** Smallest corner of an .obj model, in its own units; null for a recorded one. */
    public Vec3 getMin() {
        return min;
    }

    public Vec3 getMax() {
        return max;
    }

    public void draw(Vec3 pos) {
        draw(pos, 0, 0, 1);
    }

    /** Turned like {@link Render3D#at}; does nothing until its texture has loaded. */
    public void draw(Vec3 pos, float yaw, float pitch, float scale) {
        if (drawing != null && !make()) return;
        if (list[0] == 0) return;
        Runnable call = () -> NativeRender.listDraw(list[0]);
        Render3D.at(pos, yaw, pitch, scale, solid ? () -> Render3D.solid(call) : call);
    }

    private boolean make() {
        if (texture != null && !texture.isLoaded()) return false;
        int id = NativeRender.listBegin();
        if (id == 0) return false;  // not inside Render3DEvent
        list[0] = id;
        Runnable d = drawing;
        drawing = null;
        try {
            d.run();
        } finally {
            NativeRender.listEnd();
        }
        return true;
    }

    // -------------------------------------------------------------------- .obj

    private static final class Obj {
        double[] points;
        int[] colors;
        float[] uvs;
        Vec3 min, max;

        Obj(String obj, String mtl) {
            Map<String, Integer> materials = materials(mtl);
            List<Vec3> v = new ArrayList<>(), n = new ArrayList<>();
            List<float[]> t = new ArrayList<>();
            List<Vec3> outV = new ArrayList<>();
            List<float[]> outT = new ArrayList<>();
            List<Integer> outC = new ArrayList<>();
            int color = 0xFFFFFFFF;
            for (String line : obj.split("\\r?\\n")) {
                String[] p = line.trim().split("\\s+");
                switch (p[0]) {
                    case "v":  v.add(new Vec3(num(p, 1), num(p, 2), num(p, 3))); break;
                    case "vn": n.add(new Vec3(num(p, 1), num(p, 2), num(p, 3))); break;
                    case "vt": t.add(new float[]{(float) num(p, 1), 1 - (float) num(p, 2)}); break;  // pictures start at the top
                    case "usemtl": color = materials.getOrDefault(p.length > 1 ? p[1] : "", 0xFFFFFFFF); break;
                    case "f":
                        for (int i = 2; i + 1 < p.length; i++) {  // a fan of triangles
                            String[][] c = {p[1].split("/"), p[i].split("/"), p[i + 1].split("/")};
                            Vec3 a = at(v, c[0], 0), b = at(v, c[1], 0), d = at(v, c[2], 0);
                            if (a == null || b == null || d == null) continue;
                            Vec3 flat = b.subtract(a).cross(d.subtract(a)).normalize();
                            Vec3[] corner = {a, b, d};
                            for (int k = 0; k < 3; k++) {
                                Vec3 normal = at(n, c[k], 2);
                                float[] uv = at(t, c[k], 1);
                                outV.add(corner[k]);
                                outT.add(uv == null ? new float[2] : uv);
                                outC.add(shade(color, normal == null ? flat : normal.normalize()));
                            }
                        }
                        break;
                    default:
                }
            }
            int count = outV.size();
            points = new double[count * 3];
            colors = new int[count];
            uvs = new float[count * 2];
            double[] lo = {0, 0, 0}, hi = {0, 0, 0};
            for (int i = 0; i < count; i++) {
                double[] c = {outV.get(i).x, outV.get(i).y, outV.get(i).z};
                for (int k = 0; k < 3; k++) {
                    points[i * 3 + k] = c[k];
                    lo[k] = i == 0 ? c[k] : Math.min(lo[k], c[k]);
                    hi[k] = i == 0 ? c[k] : Math.max(hi[k], c[k]);
                }
                colors[i] = outC.get(i);
                uvs[i * 2] = outT.get(i)[0];
                uvs[i * 2 + 1] = outT.get(i)[1];
            }
            min = new Vec3(lo[0], lo[1], lo[2]);
            max = new Vec3(hi[0], hi[1], hi[2]);
        }

        /** Darker sides and bottom, like Minecraft's blocks. */
        private static int shade(int color, Vec3 n) {
            double light = n.y * n.y * (n.y > 0 ? 1 : 0.5) + n.z * n.z * 0.8 + n.x * n.x * 0.6;
            return RenderAPI.rgba((int) ((color >> 16 & 0xFF) * light), (int) ((color >> 8 & 0xFF) * light),
                    (int) ((color & 0xFF) * light), color >>> 24);
        }

        private static Map<String, Integer> materials(String mtl) {
            Map<String, Integer> out = new HashMap<>();
            String name = "";
            for (String line : mtl.split("\\r?\\n")) {
                String[] p = line.trim().split("\\s+");
                int c = out.getOrDefault(name, 0xFFFFFFFF);
                if (p[0].equals("newmtl")) name = p.length > 1 ? p[1] : "";
                else if (p[0].equals("Kd"))
                    out.put(name, c & 0xFF000000 | RenderAPI.rgba(part(p, 1), part(p, 2), part(p, 3), 0));
                else if (p[0].equals("d")) out.put(name, c & 0xFFFFFF | part(p, 1) << 24);
            }
            return out;
        }

        private static int part(String[] p, int i) {
            return (int) Math.round(Math.max(0, Math.min(1, num(p, i))) * 255);
        }

        private static double num(String[] p, int i) {
            try {
                return i < p.length ? Double.parseDouble(p[i]) : 0;
            } catch (NumberFormatException e) {
                return 0;
            }
        }

        /** Element by the file's index: from 1, or negative from the end. */
        private static <T> T at(List<T> list, String[] corner, int part) {
            if (part >= corner.length || corner[part].isEmpty()) return null;
            try {
                int i = Integer.parseInt(corner[part]);
                i = i < 0 ? list.size() + i : i - 1;
                return i >= 0 && i < list.size() ? list.get(i) : null;
            } catch (NumberFormatException e) {
                return null;
            }
        }
    }
}
