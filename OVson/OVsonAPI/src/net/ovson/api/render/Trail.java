package net.ovson.api.render;

import net.ovson.api.model.Vec3;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;

/**
 * A line behind something that moves, fading out with time. Call
 * {@link #add} and {@link #draw} every frame in Render3DEvent. Since API 1.4.
 */
public final class Trail {
    private static final int MAX = 2000;

    private final long life;
    private final ArrayDeque<Vec3> points = new ArrayDeque<>();
    private final ArrayDeque<Long> times = new ArrayDeque<>();

    /** @param seconds how long a piece stays */
    public Trail(double seconds) {
        life = Math.max(1, (long) (seconds * 1e9));
    }

    public synchronized void add(Vec3 pos) {
        if (pos == null || !points.isEmpty() && points.getLast().distanceToSq(pos) < 0.0025) return;  // under 5 cm
        points.add(pos);
        times.add(System.nanoTime());
        if (points.size() > MAX) removeFirst();
    }

    public synchronized void clear() {
        points.clear();
        times.clear();
    }

    private void removeFirst() {
        points.removeFirst();
        times.removeFirst();
    }

    public void draw(float width, int color) {
        draw(width, color, color);
    }

    /** @param oldColor the color at the far end, where it also becomes transparent */
    public synchronized void draw(float width, int color, int oldColor) {
        long now = System.nanoTime();
        while (!times.isEmpty() && now - times.getFirst() > life) removeFirst();
        if (points.size() < 2) return;
        List<Long> t = new ArrayList<>(times);
        double[] xyz = new double[points.size() * 3];
        int[] colors = new int[points.size()];
        int i = 0;
        for (Vec3 v : points) {
            float fresh = 1 - (now - t.get(i)) / (float) life;
            int c = RenderAPI.lerpColor(oldColor, color, fresh);
            colors[i] = c & 0xFFFFFF | (int) ((c >>> 24) * fresh) << 24;
            xyz[i * 3] = v.x;
            xyz[i * 3 + 1] = v.y;
            xyz[i * 3 + 2] = v.z;
            i++;
        }
        Render3D.mesh(Render3D.Mode.LINE_STRIP, xyz, colors, width);
    }
}
