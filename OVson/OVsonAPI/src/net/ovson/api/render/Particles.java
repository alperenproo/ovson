package net.ovson.api.render;

import net.ovson.api.internal.NativeRender;
import net.ovson.api.model.Vec3;

import java.util.Random;

/**
 * Soft glowing dots that fly, change and fade:
 *
 * <pre>
 * private final Particles sparks = new Particles(500).gravity(6).drag(1);
 *
 * sparks.burst(pos, 80, 4, 1.2f, 0.12f, 0xFFFFFF55, 0x00FF5500);   // once, e.g. in an event
 *
 * Render3D.additive(true);                                        // every frame, in Render3DEvent
 * sparks.draw();
 * </pre>
 *
 * Speeds are blocks per second, lifetimes seconds. Since API 1.4.
 */
public final class Particles {
    private static final int CORNERS = 8;
    private static final Random RANDOM = new Random();

    private final int max;
    // x, y, z, speed x, y, z, age, life, start size
    private final double[][] data;
    private final int[] from, to;
    private int count;
    private double gravity, drag;
    private long last;

    /** @param max how many there can be; more replace the oldest */
    public Particles(int max) {
        this.max = Math.max(1, max);
        data = new double[this.max][9];
        from = new int[this.max];
        to = new int[this.max];
    }

    /** Pulls them down, in blocks per second, every second; negative lets them rise. */
    public Particles gravity(double gravity) {
        this.gravity = gravity;
        return this;
    }

    /** How fast they slow down: 0 not at all, 1 to about a third every second. */
    public Particles drag(double drag) {
        this.drag = Math.max(0, drag);
        return this;
    }

    /** One particle that changes from one color to the other; let the second be transparent to fade out. */
    public synchronized void add(Vec3 pos, Vec3 speed, float life, float size, int startColor, int endColor) {
        if (pos == null || life <= 0) return;
        int i = count;
        if (count < max) count++;
        else i = oldest();
        double[] d = data[i];
        d[0] = pos.x; d[1] = pos.y; d[2] = pos.z;
        d[3] = speed == null ? 0 : speed.x; d[4] = speed == null ? 0 : speed.y; d[5] = speed == null ? 0 : speed.z;
        d[6] = 0; d[7] = life; d[8] = size;
        from[i] = startColor;
        to[i] = endColor;
    }

    private int oldest() {
        int best = 0;
        for (int i = 1; i < count; i++) if (data[i][6] / data[i][7] > data[best][6] / data[best][7]) best = i;
        return best;
    }

    /** Many at once in all directions, with slightly different speeds, lives and sizes. */
    public void burst(Vec3 pos, int amount, double speed, float life, float size, int startColor, int endColor) {
        for (int i = 0; i < Math.min(amount, max); i++) {
            Vec3 dir = new Vec3(RANDOM.nextGaussian(), RANDOM.nextGaussian(), RANDOM.nextGaussian()).normalize();
            add(pos, dir.multiply(speed * (0.4 + RANDOM.nextDouble() * 0.6)), life * (0.6f + RANDOM.nextFloat() * 0.4f),
                    size * (0.6f + RANDOM.nextFloat() * 0.8f), startColor, endColor);
        }
    }

    public synchronized int size() {
        return count;
    }

    public synchronized void clear() {
        count = 0;
    }

    /** Moves and draws them; once per frame. */
    public synchronized void draw() {
        long now = System.nanoTime();
        double dt = last == 0 ? 0 : Math.min(0.1, (now - last) / 1e9);
        last = now;
        double slow = Math.exp(-drag * dt);
        for (int i = 0; i < count; i++) {
            double[] d = data[i];
            d[6] += dt;
            if (d[6] >= d[7]) {  // the last one takes its place
                count--;
                data[i] = data[count];
                data[count] = d;
                from[i] = from[count];
                to[i] = to[count];
                i--;
                continue;
            }
            d[4] -= gravity * dt;
            for (int k = 0; k < 3; k++) {
                d[k] += d[k + 3] * dt;
                d[k + 3] *= slow;
            }
        }
        if (count == 0) return;

        float[] axes = new float[6];
        NativeRender.cameraAxes(axes);
        double[] points = new double[count * CORNERS * 9];
        int[] colors = new int[count * CORNERS * 3];
        int p = 0, c = 0;
        for (int i = 0; i < count; i++) {
            double[] d = data[i];
            float age = (float) (d[6] / d[7]);
            int color = RenderAPI.lerpColor(from[i], to[i], age), rim = color & 0xFFFFFF;
            double r = d[8] * (1 - 0.5 * age);
            for (int k = 0; k < CORNERS; k++) {
                colors[c++] = color;
                colors[c++] = rim;
                colors[c++] = rim;
                for (int corner = 0; corner < 3; corner++) {
                    double a = Math.PI * 2 * (k + corner - 1) / CORNERS;
                    double x = corner == 0 ? 0 : Math.cos(a) * r, y = corner == 0 ? 0 : Math.sin(a) * r;
                    for (int axis = 0; axis < 3; axis++) points[p++] = d[axis] + axes[axis] * x + axes[axis + 3] * y;
                }
            }
        }
        Render3D.mesh(Render3D.Mode.TRIANGLES, points, colors, 1);
    }
}
