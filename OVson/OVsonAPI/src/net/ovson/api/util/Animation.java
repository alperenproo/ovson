package net.ovson.api.util;

/**
 * A number that moves smoothly to where you send it, independent of the FPS:
 *
 * <pre>
 * private final Animation size = new Animation(300, Animation.Easing.BACK);
 *
 * size.to(open ? 1 : 0);              // any time, also while it is still moving
 * float s = size.get();               // every frame
 * </pre>
 *
 * Since API 1.4.
 */
public final class Animation {
    public enum Easing {
        LINEAR, /** Starts slowly. */ IN, /** Ends slowly. */ OUT, IN_OUT,
        /** Goes a little too far and comes back. */ BACK, /** Swings like a spring. */ ELASTIC, BOUNCE;

        /** @param t 0 at the start, 1 at the end */
        public double at(double t) {
            t = Math.max(0, Math.min(1, t));
            double r = 1 - t;
            switch (this) {
                case IN:     return t * t * t;
                case OUT:    return 1 - r * r * r;
                case IN_OUT: return t < 0.5 ? 4 * t * t * t : 1 - 4 * r * r * r;
                case BACK:   return 1 - 2.70158 * r * r * r + 1.70158 * r * r;
                case ELASTIC:
                    return t == 0 || t == 1 ? t : Math.pow(2, -10 * t) * Math.sin((t * 10 - 0.75) * Math.PI * 2 / 3) + 1;
                case BOUNCE:
                    if (t < 1 / 2.75) return 7.5625 * t * t;
                    if (t < 2 / 2.75) return 7.5625 * (t -= 1.5 / 2.75) * t + 0.75;
                    if (t < 2.5 / 2.75) return 7.5625 * (t -= 2.25 / 2.75) * t + 0.9375;
                    return 7.5625 * (t -= 2.625 / 2.75) * t + 0.984375;
                default:     return t;
            }
        }
    }

    private final long duration;
    private final Easing easing;
    private double from, to;
    private long start;

    /** @param ms how long one movement takes */
    public Animation(long ms, Easing easing) {
        this.duration = Math.max(1, ms) * 1000000;
        this.easing = easing == null ? Easing.OUT : easing;
        this.start = System.nanoTime() - duration;
    }

    /** Moves from where it is now to {@code target}. Calling it again with the same target changes nothing. */
    public synchronized Animation to(double target) {
        if (target == to) return this;
        from = now();
        to = target;
        start = System.nanoTime();
        return this;
    }

    /** Jumps there at once. */
    public synchronized Animation set(double value) {
        from = to = value;
        start = System.nanoTime() - duration;
        return this;
    }

    private double now() {
        double t = (System.nanoTime() - start) / (double) duration;
        return t >= 1 ? to : from + (to - from) * easing.at(t);
    }

    public synchronized float get() {
        return (float) now();
    }

    public synchronized boolean isDone() {
        return System.nanoTime() - start >= duration;
    }
}
