package net.ovson.api.util;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

/**
 * Reads files packed inside your plugin jar (models, textures, data).
 * Pass any class from your plugin as the anchor so the right jar is used:
 * {@code byte[] png = Resources.read(MyPlugin.class, "/assets/pet.png");}
 */
public final class Resources {
    private Resources() {}

    /** Whole file as bytes, or null when it does not exist. Path starts with "/". */
    public static byte[] read(Class<?> anchor, String path) {
        if (anchor == null || path == null) return null;
        String abs = path.startsWith("/") ? path : "/" + path;
        try (InputStream in = anchor.getResourceAsStream(abs)) {
            if (in == null) return null;
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) != -1) out.write(buf, 0, n);
            return out.toByteArray();
        } catch (Exception e) {
            return null;
        }
    }

    /** UTF-8 text file, or null when it does not exist. */
    public static String readText(Class<?> anchor, String path) {
        byte[] b = read(anchor, path);
        return b == null ? null : new String(b, StandardCharsets.UTF_8);
    }
}
