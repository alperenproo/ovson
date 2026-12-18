package net.ovson.api.hook;

import java.lang.reflect.Method;
import java.util.Collections;
import java.util.HashMap;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;

/**
 * NameTags: a line of Bedwars stats right above Minecraft's own player name
 * tag, drawn by the game's own label code (same font, background, scale and
 * see-through behaviour as the name).
 *
 * {@link NametagTransformer} puts a call at the start of the method that draws
 * one name tag line:
 * - Render.renderLivingLabel(entity, String, x, y, z, maxDistance) - vanilla,
 *   Forge, Badlion -> {@link #onLabel};
 * - RendererLivingEntity.impl$drawLabel(entity, TextComponent, x, y, z, flag) -
 *   Lunar, whose labels are (relocated) Adventure components -> {@link #onLunarLabel}.
 * When the line being drawn is a player's name, a stats line is drawn one line
 * higher: on Lunar by calling its drawLabel again, elsewhere by drawing a
 * vanilla-style label directly (see {@link #onLabel}). Other lines (Hypixel's
 * "20 ❤" score, holograms) are left alone: the line must contain the player's name.
 *
 * The native side fills {@link #setTags} (lowercase name -> stats line) a few
 * times a second and collects {@link #drainWanted} (players drawn without
 * stats yet). This class is defined into Minecraft's class loader by OVson, so
 * it only uses JDK types, and it has no native methods: after an uninject the
 * injected calls stay and do nothing. Internal.
 */
public final class NametagHook {
    private NametagHook() {}

    /** One name tag line, as vanilla's RenderPlayer spaces the score and the name: FONT_HEIGHT * 1.15 * 0.02666667. */
    private static final double LINE = 9 * 1.15F * 0.02666667F;

    /** Written by the native side. */
    public static volatile boolean enabled;

    /** lowercase player name -> stats line; replaced as a whole by {@link #setTags}. */
    private static volatile Map<String, String> tags = Collections.emptyMap();

    /** Players whose tag was drawn without stats (the native side requests them). */
    private static final Set<String> WANTED = ConcurrentHashMap.newKeySet();

    /** "ok" or why the hook cannot work - for the native log. */
    public static volatile String status = "idle";

    /** True while Lunar's drawLabel runs again for the stats line itself. Render thread. */
    private static boolean drawingStats;

    // ------------------------------------------------ hooks

    /**
     * Start of Render.renderLivingLabel(entity, text, x, y, z, maxDistance). The stats line is
     * drawn here the way vanilla's renderLivingLabel draws a label, not by calling that method
     * again: clients change it (Badlion caches the label per entity and batches the drawing),
     * and a second label for the same entity would break their caches.
     */
    public static void onLabel(Object render, Object entity, String text, double x, double y, double z, int maxDistance) {
        if (!enabled || render == null || entity == null || text == null) return;
        try {
            String stats = statsFor(entity, text);
            if (stats == null) return;
            if (x * x + y * y + z * z > (double) maxDistance * maxDistance) return;  // vanilla's range check
            drawLabel(render, entity, stats, x, y + LINE, z);
        } catch (Throwable ignored) {
            // never break Minecraft's rendering
        }
    }

    // ------------------------------------------------ vanilla label, drawn directly

    private static final int GL_LIGHTING = 0x0B50, GL_DEPTH_TEST = 0x0B71, GL_BLEND = 0x0BE2, GL_TEXTURE_2D = 0x0DE1,
            GL_ALPHA_TEST = 0x0BC0, GL_QUADS = 7, GL_ENABLE_BIT = 0x2000, GL_DEPTH_BUFFER_BIT = 0x100, GL_COLOR_BUFFER_BIT = 0x4000;

    private static volatile int drawState;  // 0 = not tried, 1 = ok, -1 = failed
    private static Method glPushMatrix, glPopMatrix, glTranslated, glNormal3f, glRotatef, glScalef, glEnable,
            glDisable, glDepthMask, glBlendFunc, glColor4f, glBegin, glEnd, glVertex3d, glPushAttrib, glPopAttrib;
    private static Method mFont, mWidth, mDrawString;
    private static java.lang.reflect.Field fRenderManager, fViewX, fViewY, fHeight;

    private static boolean initDraw(Object render, Object entity) {
        if (drawState != 0) return drawState > 0;
        try {
            ClassLoader l = render.getClass().getClassLoader();
            Class<?> gl = cls(l, "org.lwjgl.opengl.GL11");
            glPushMatrix = gl.getMethod("glPushMatrix");
            glPopMatrix = gl.getMethod("glPopMatrix");
            glTranslated = gl.getMethod("glTranslated", double.class, double.class, double.class);
            glNormal3f = gl.getMethod("glNormal3f", float.class, float.class, float.class);
            glRotatef = gl.getMethod("glRotatef", float.class, float.class, float.class, float.class);
            glScalef = gl.getMethod("glScalef", float.class, float.class, float.class);
            glEnable = gl.getMethod("glEnable", int.class);
            glDisable = gl.getMethod("glDisable", int.class);
            glDepthMask = gl.getMethod("glDepthMask", boolean.class);
            glBlendFunc = gl.getMethod("glBlendFunc", int.class, int.class);
            glColor4f = gl.getMethod("glColor4f", float.class, float.class, float.class, float.class);
            glBegin = gl.getMethod("glBegin", int.class);
            glEnd = gl.getMethod("glEnd");
            glVertex3d = gl.getMethod("glVertex3d", double.class, double.class, double.class);
            glPushAttrib = gl.getMethod("glPushAttrib", int.class);
            glPopAttrib = gl.getMethod("glPopAttrib");

            Class<?> cFont = cls(l, "net.minecraft.client.gui.FontRenderer", "avn");
            Class<?> cRm = cls(l, "net.minecraft.client.renderer.entity.RenderManager", "biu");
            Class<?> cEntity = cls(l, "net.minecraft.entity.Entity", "pk");
            mFont = methodReturning(render.getClass(), cFont);  // Render.getFontRendererFromRenderManager()
            mWidth = fontMethod(cFont, int.class, String.class);                           // getStringWidth
            mDrawString = fontMethod(cFont, int.class, String.class, int.class, int.class, int.class);  // drawString
            fRenderManager = fieldOfType(render.getClass(), cRm);
            fViewX = namedField(cRm, float.class, "playerViewX", "field_78732_j", "f");
            fViewY = namedField(cRm, float.class, "playerViewY", "field_78735_i", "e");
            fHeight = namedField(cEntity, float.class, "height", "field_70131_O", "K");
            drawState = 1;
        } catch (Throwable t) {
            drawState = -1;
            status = "label drawing unavailable: " + t;
        }
        return drawState > 0;
    }

    /** What vanilla's Render.renderLivingLabel draws, at (x, y, z) relative to the camera. */
    private static void drawLabel(Object render, Object entity, String text, double x, double y, double z) throws Exception {
        if (!initDraw(render, entity)) return;
        Object font = mFont.invoke(render);
        Object rm = fRenderManager.get(render);
        if (font == null || rm == null) return;
        float viewX = fViewX.getFloat(rm), viewY = fViewY.getFloat(rm);
        float height = fHeight.getFloat(entity);
        int half = (Integer) mWidth.invoke(font, text) / 2;
        float s = 0.016666668F * 1.6F;

        glPushAttrib.invoke(null, GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
        glPushMatrix.invoke(null);
        try {
            glTranslated.invoke(null, x, y + height + 0.5, z);
            glNormal3f.invoke(null, 0F, 1F, 0F);
            glRotatef.invoke(null, -viewY, 0F, 1F, 0F);
            glRotatef.invoke(null, viewX, 1F, 0F, 0F);
            glScalef.invoke(null, -s, -s, s);
            glDisable.invoke(null, GL_LIGHTING);
            glDepthMask.invoke(null, false);
            glDisable.invoke(null, GL_DEPTH_TEST);
            glEnable.invoke(null, GL_BLEND);
            glBlendFunc.invoke(null, 770, 771);

            glDisable.invoke(null, GL_TEXTURE_2D);
            glColor4f.invoke(null, 0F, 0F, 0F, 0.25F);
            glBegin.invoke(null, GL_QUADS);
            glVertex3d.invoke(null, (double) (-half - 1), -1.0, 0.0);
            glVertex3d.invoke(null, (double) (-half - 1), 8.0, 0.0);
            glVertex3d.invoke(null, (double) (half + 1), 8.0, 0.0);
            glVertex3d.invoke(null, (double) (half + 1), -1.0, 0.0);
            glEnd.invoke(null);
            glEnable.invoke(null, GL_TEXTURE_2D);

            // see-through pass, then the solid one in front (as vanilla)
            mDrawString.invoke(font, text, -half, 0, 553648127);
            glEnable.invoke(null, GL_DEPTH_TEST);
            glDepthMask.invoke(null, true);
            mDrawString.invoke(font, text, -half, 0, -1);
        } finally {
            glPopMatrix.invoke(null);
            glPopAttrib.invoke(null);
            // FontRenderer.drawString went through GlStateManager (alpha test on, colour white);
            // make GL agree with its cache after the restore
            glEnable.invoke(null, GL_ALPHA_TEST);
            glColor4f.invoke(null, 1F, 1F, 1F, 1F);
        }
    }

    /** A no-argument method returning `type`, searching superclasses. */
    private static Method methodReturning(Class<?> owner, Class<?> type) throws NoSuchMethodException {
        for (Class<?> k = owner; k != null; k = k.getSuperclass()) {
            for (Method m : k.getDeclaredMethods()) {
                if (m.getParameterTypes().length == 0 && m.getReturnType() == type
                        && !java.lang.reflect.Modifier.isStatic(m.getModifiers())) {
                    m.setAccessible(true);
                    return m;
                }
            }
        }
        throw new NoSuchMethodException(owner.getName() + " -> " + type.getName());
    }

    /** FontRenderer.getStringWidth(String) / drawString(String, int, int, int) by exact signature. */
    private static Method fontMethod(Class<?> font, Class<?> ret, Class<?>... params) throws NoSuchMethodException {
        String[] names = params.length == 1
                ? withRuntime(new String[]{"getStringWidth", "func_78256_a", "a"},
                        mc("M." + font.getName() + ".getStringWidth"))
                : withRuntime(new String[]{"drawString", "func_78276_b", "a"},
                        mc("M." + font.getName() + ".drawString"));
        for (String n : names) {
            for (Method m : font.getMethods()) {
                if (m.getName().equals(n) && m.getReturnType() == ret
                        && java.util.Arrays.equals(m.getParameterTypes(), params)) {
                    return m;
                }
            }
        }
        throw new NoSuchMethodException(font.getName() + "." + names[0]);
    }

    private static java.lang.reflect.Field fieldOfType(Class<?> owner, Class<?> type) throws NoSuchFieldException {
        for (Class<?> k = owner; k != null; k = k.getSuperclass()) {
            for (java.lang.reflect.Field f : k.getDeclaredFields()) {
                if (f.getType() == type && !java.lang.reflect.Modifier.isStatic(f.getModifiers())) {
                    f.setAccessible(true);
                    return f;
                }
            }
        }
        throw new NoSuchFieldException(owner.getName() + " -> " + type.getName());
    }

    private static java.lang.reflect.Field namedField(Class<?> owner, Class<?> type, String... names) throws NoSuchFieldException {
        names = withRuntime(names, mc("F." + owner.getName() + "." + names[0]));
        for (Class<?> k = owner; k != null; k = k.getSuperclass()) {
            for (String n : names) {
                try {
                    java.lang.reflect.Field f = k.getDeclaredField(n);
                    if (f.getType() != type) continue;
                    f.setAccessible(true);
                    return f;
                } catch (NoSuchFieldException ignored) {
                }
            }
        }
        throw new NoSuchFieldException(owner.getName() + "." + names[0]);
    }

    /** Lunar: start of RendererLivingEntity.impl$drawLabel(entity, component, x, y, z, flag). */
    public static void onLunarLabel(Object render, Object entity, Object component, double x, double y, double z) {
        if (!enabled || drawingStats || render == null || entity == null || component == null) return;
        try {
            if (!initLegacy(component)) return;
            String text = (String) mSerialize.invoke(legacy, component);
            String stats = statsFor(entity, text);
            if (stats == null) return;
            Method m = lunarDraw(render.getClass());
            if (m == null) return;
            Object line = componentCache.get(stats);
            if (line == null) {
                line = mDeserialize.invoke(legacy, stats);
                if (componentCache.size() > 512) componentCache.clear();
                componentCache.put(stats, line);
            }
            drawingStats = true;
            try {
                m.invoke(render, entity, line, x, y + LINE, z, false);
            } finally {
                drawingStats = false;
            }
        } catch (Throwable ignored) {
        }
    }

    /** The stats line for this label, or null when it is not a player's name line or there are no stats yet. */
    private static String statsFor(Object entity, String text) throws Exception {
        if (text == null) return null;
        String name = playerName(entity);
        if (name == null || !containsName(text, name)) return null;
        String stats = tags.get(name.toLowerCase(java.util.Locale.ROOT));
        if (stats == null) {
            if (WANTED.size() < 256) WANTED.add(name);
            return null;
        }
        return stats.isEmpty() ? null : stats;
    }

    // ------------------------------------------------ native side

    public static void setTags(String[] names, String[] lines) {
        Map<String, String> m = new HashMap<>(names.length * 2);
        for (int i = 0; i < names.length; i++) {
            if (names[i] != null && lines[i] != null) m.put(names[i].toLowerCase(java.util.Locale.ROOT), lines[i]);
        }
        tags = m;
    }

    public static String[] drainWanted() {
        if (WANTED.isEmpty()) return null;
        String[] out = WANTED.toArray(new String[0]);
        WANTED.clear();
        return out;
    }

    /** Uninject: back to vanilla tags. */
    public static void stop() {
        enabled = false;
        tags = Collections.emptyMap();
        WANTED.clear();
    }

    // ------------------------------------------------ reflection

    private static volatile int initState;  // 0 = not tried, 1 = ok, -1 = failed
    private static Class<?> cPlayer;
    private static Method mGetName;

    /** The name of a player entity, or null for anything else. */
    private static String playerName(Object entity) throws Exception {
        if (initState == 0) {
            try {
                ClassLoader l = entity.getClass().getClassLoader();
                cPlayer = cls(l, "net.minecraft.entity.player.EntityPlayer", "wn");
                Class<?> cEntity = cls(l, "net.minecraft.entity.Entity", "pk");
                mGetName = noArgString(cEntity, "getName", "func_70005_c_", "e_");
                initState = 1;
                status = "ok";
            } catch (Throwable t) {
                initState = -1;
                status = "init failed: " + t;
            }
        }
        if (initState < 0 || !cPlayer.isInstance(entity)) return null;
        Object n = mGetName.invoke(entity);
        return n instanceof String && !((String) n).isEmpty() ? (String) n : null;
    }

    private static Method lunarMethod;
    private static Class<?> lunarFor;

    /** Lunar's RendererLivingEntity.impl$drawLabel(EntityLivingBase, TextComponent, double, double, double, boolean). */
    private static Method lunarDraw(Class<?> renderClass) {
        if (lunarFor == renderClass) return lunarMethod;
        Method found = null;
        for (Class<?> k = renderClass; k != null && found == null; k = k.getSuperclass()) {
            for (Method m : k.getDeclaredMethods()) {
                if (!m.getName().contains("drawLabel")) continue;
                Class<?>[] p = m.getParameterTypes();
                if (p.length != 6 || p[2] != double.class || p[3] != double.class || p[4] != double.class
                        || p[5] != boolean.class) continue;
                m.setAccessible(true);
                found = m;
                break;
            }
        }
        lunarMethod = found;
        lunarFor = renderClass;
        if (found == null) status = "drawLabel not found on " + renderClass.getName();
        return found;
    }

    private static volatile int legacyState;  // 0 = not tried, 1 = ok, -1 = failed
    private static Object legacy;             // LegacyComponentSerializer.legacySection()
    private static Method mSerialize, mDeserialize;
    /** stats line -> component, so it is not rebuilt every frame (render thread only) */
    private static final Map<String, Object> componentCache = new HashMap<>();

    /** Adventure's legacy (section sign) serializer from the client's own (relocated) Adventure. */
    private static boolean initLegacy(Object component) {
        if (legacyState != 0) return legacyState > 0;
        try {
            String text = textComponentInterface(component.getClass());
            if (text == null) throw new ClassNotFoundException("no ...adventure.text.TextComponent on " + component.getClass());
            String base = text.substring(0, text.length() - "text.TextComponent".length());
            ClassLoader l = component.getClass().getClassLoader();
            Class<?> cSerializer = Class.forName(base + "text.serializer.legacy.LegacyComponentSerializer", true, l);
            Class<?> cComponent = Class.forName(base + "text.Component", false, l);
            legacy = cSerializer.getMethod("legacySection").invoke(null);
            mSerialize = cSerializer.getMethod("serialize", cComponent);
            mDeserialize = cSerializer.getMethod("deserialize", String.class);
            legacyState = 1;
        } catch (Throwable t) {
            legacyState = -1;
            status = "legacy serializer: " + t;
        }
        return legacyState > 0;
    }

    private static String textComponentInterface(Class<?> c) {
        for (Class<?> k = c; k != null; k = k.getSuperclass()) {
            for (Class<?> i : k.getInterfaces()) {
                if (i.getName().endsWith(".adventure.text.TextComponent")) return i.getName();
                String deeper = textComponentInterface(i);
                if (deeper != null) return deeper;
            }
        }
        return null;
    }

    // ------------------------------------------------ helpers

    /** True when `text`, without colour codes, contains `name` (case-insensitive). */
    private static boolean containsName(String text, String name) {
        int n = name.length();
        if (text.length() < n) return false;
        StringBuilder plain = new StringBuilder(text.length());
        for (int i = 0; i < text.length(); i++) {
            char c = text.charAt(i);
            if (c == '§' && i + 1 < text.length()) {
                i++;
                continue;
            }
            plain.append(c);
        }
        String p = plain.toString();
        for (int i = 0; i + n <= p.length(); i++) {
            if (p.regionMatches(true, i, name, 0, n)) return true;
        }
        return false;
    }

    /** `names` with `runtime` added in front (when there is one). */
    private static String[] withRuntime(String[] names, String runtime) {
        if (runtime == null || runtime.isEmpty()) return names;
        String[] out = new String[names.length + 1];
        out[0] = runtime;
        System.arraycopy(names, 0, out, 1, names.length);
        return out;
    }

    private static Class<?> cls(ClassLoader l, String... names) throws ClassNotFoundException {
        names = withRuntime(names, mc("C." + names[0]));
        for (String n : names) {
            try {
                return Class.forName(n, false, l);
            } catch (Throwable ignored) {
            }
        }
        throw new ClassNotFoundException(names[0]);
    }

    /** OneClient: a name the game runs with, published by OVson as a system property; null elsewhere. */
    private static String mc(String key) {
        try {
            return System.getProperty("ovson.mc." + key);
        } catch (Throwable t) {
            return null;
        }
    }

    /** A no-argument instance method returning String under any of the names, searching superclasses. */
    private static Method noArgString(Class<?> owner, String... names) throws NoSuchMethodException {
        names = withRuntime(names, mc("M." + owner.getName() + "." + names[0]));
        for (Class<?> k = owner; k != null; k = k.getSuperclass()) {
            for (String n : names) {
                for (Method m : k.getDeclaredMethods()) {
                    if (!m.getName().equals(n) || m.getParameterTypes().length != 0) continue;
                    if (m.getReturnType() != String.class) continue;
                    m.setAccessible(true);
                    return m;
                }
            }
        }
        throw new NoSuchMethodException(owner.getName() + "." + names[0]);
    }
}
