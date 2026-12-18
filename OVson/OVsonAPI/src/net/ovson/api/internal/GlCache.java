package net.ovson.api.internal;

import java.lang.reflect.Array;
import java.lang.reflect.Field;
import java.lang.reflect.Modifier;
import java.util.ArrayList;
import java.util.List;

/**
 * Minecraft's GlStateManager remembers the GL state and skips calls it thinks
 * are not needed. OVson puts the real state back after drawing
 * (glPushAttrib / glPopAttrib), so when Minecraft code has drawn in between,
 * its memory has to be put back too.
 *
 * Found by structure, not by name, so it works on every client.
 */
public final class GlCache {
    private GlCache() {}

    private static final String GSM = "net.minecraft.client.renderer.GlStateManager";

    private static List<Object[]> slots;   // {Field, owner (null = static)}
    private static Object[] saved;

    /** Before Minecraft code draws an item: what it remembers now matches the real state. */
    public static void beforeItem() {
        if (saved == null) saved = read();
        // the real texture is unknown here: make sure the next bind is not skipped
        Mc.callStatic(GSM, "bindTexture", "(I)V", 0);
        Mc.callStatic(GSM, "disableAlpha", "()V");
        Mc.callStatic("net.minecraft.client.renderer.RenderHelper", "disableStandardItemLighting", "()V");
    }

    /** After the 2D frame, when the real state has been put back. */
    static void restore() {
        Object[] values = saved;
        saved = null;
        if (values == null) return;
        for (int i = 0; i < values.length; i++) {
            Object[] s = slots.get(i);
            try {
                ((Field) s[0]).set(s[1], values[i]);
            } catch (Throwable ignored) {}
        }
    }

    private static Object[] read() {
        if (slots == null) {
            slots = new ArrayList<>();
            Class<?> c = Mc.cls(GSM);
            if (c != null) collect(c, null, 0, slots);
        }
        Object[] out = new Object[slots.size()];
        for (int i = 0; i < out.length; i++) {
            Object[] s = slots.get(i);
            try {
                out[i] = ((Field) s[0]).get(s[1]);
            } catch (Throwable ignored) {}
        }
        return out;
    }

    /** All changeable primitive fields of the class (owner null) or object, and of the objects it holds. */
    static void collect(Class<?> c, Object owner, int depth, List<Object[]> out) {
        for (Field f : c.getDeclaredFields()) {
            if (Modifier.isStatic(f.getModifiers()) != (owner == null)) continue;
            try {
                f.setAccessible(true);
                if (f.getType().isPrimitive()) {
                    if (!Modifier.isFinal(f.getModifiers())) out.add(new Object[]{f, owner});
                    continue;
                }
                Object v = f.get(owner);
                if (v == null || depth > 2) continue;
                if (v instanceof Object[]) {
                    for (int i = 0; i < Array.getLength(v); i++) follow(Array.get(v, i), depth, out);
                } else {
                    follow(v, depth, out);
                }
            } catch (Throwable ignored) {}
        }
    }

    private static void follow(Object v, int depth, List<Object[]> out) {
        if (v == null || v instanceof Enum || v.getClass().isArray()) return;
        String n = v.getClass().getName();
        if (n.startsWith("java.") || n.startsWith("sun.")) return;
        collect(v.getClass(), v, depth + 1, out);
    }
}
