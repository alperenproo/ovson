package net.ovson.api.render;

import net.ovson.api.internal.Game;
import net.ovson.api.render.gl.GL;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.file.Files;
import java.nio.file.Paths;

/**
 * A picture for 2D drawing, loaded in the background from a file path, an
 * http(s) URL, or raw bytes (PNG/JPG/BMP/TGA). Draw it in Render2DEvent;
 * nothing is drawn until it has loaded.
 */
public class Image {
    private final String source;
    private volatile int textureId = 0;
    private volatile boolean loaded = false;
    private volatile boolean failed = false;

    /** File path or http(s) URL. */
    public Image(String pathOrUrl) {
        this.source = pathOrUrl;
        Thread t = new Thread(() -> {
            byte[] data = read(pathOrUrl);
            if (data == null) {
                failed = true;
                return;
            }
            upload(data);
        }, "OVson-Image");
        t.setDaemon(true);
        t.start();
    }

    /** Image from bytes you already have (e.g. Resources.read(...)). */
    public Image(byte[] imageData) {
        this.source = "<bytes>";
        if (imageData == null) failed = true;
        else upload(imageData);
    }

    // OpenGL calls must run on the render thread.
    private void upload(byte[] data) {
        Game.queueMain(() -> {
            int id = GL.loadTextureBytes(data, true);
            if (id > 0) {
                textureId = id;
                loaded = true;
            } else {
                failed = true;
            }
        });
    }

    private static byte[] read(String src) {
        if (src == null) return null;
        try {
            if (src.startsWith("http://") || src.startsWith("https://")) {
                HttpURLConnection c = (HttpURLConnection) new URL(src).openConnection();
                c.setRequestProperty("User-Agent", "OVson");
                c.setConnectTimeout(8000);
                c.setReadTimeout(15000);
                try (InputStream in = c.getInputStream()) {
                    ByteArrayOutputStream out = new ByteArrayOutputStream();
                    byte[] buf = new byte[8192];
                    int n;
                    while ((n = in.read(buf)) != -1) out.write(buf, 0, n);
                    return out.toByteArray();
                }
            }
            return Files.readAllBytes(Paths.get(src));
        } catch (Exception e) {
            return null;
        }
    }

    /** Draws the image (GUI units); does nothing until it has loaded. */
    public void draw(float x, float y, float width, float height) {
        if (loaded && textureId > 0) RenderAPI.drawImage(textureId, x, y, width, height);
    }

    public boolean isLoaded() {
        return loaded;
    }

    public boolean hasFailed() {
        return failed;
    }

    /** OpenGL texture id (0 until loaded). */
    public int getTextureId() {
        return textureId;
    }

    /** Frees the texture. */
    public void dispose() {
        int id = textureId;
        textureId = 0;
        loaded = false;
        if (id > 0) Game.runOnMain(() -> GL.deleteTexture(id));
    }

    @Override
    public String toString() {
        return "Image{" + source + (loaded ? ", loaded" : failed ? ", failed" : ", loading") + "}";
    }
}
