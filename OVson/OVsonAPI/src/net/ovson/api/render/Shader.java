package net.ovson.api.render;

import net.ovson.api.internal.Gpu;
import net.ovson.api.internal.Mc;
import net.ovson.api.internal.NativeRender;

import java.util.LinkedHashMap;
import java.util.Map;

/**
 * Your own GLSL shader, for 2D and 3D drawing:
 *
 * <pre>
 * private final Shader shield = new Shader(
 *     "void main() {" +
 *     "  float edge = 1.0 - abs(dot(normal(), normalize(view)));" +
 *     "  float wave = 0.5 + 0.5 * sin(pos.y * 20.0 - time * 5.0);" +
 *     "  gl_FragColor = vec4(color.rgb, color.a * (0.2 + edge * wave));" +
 *     "}");
 *
 * shield.use(() -&gt; Render3D.sphere(pos, 2, 0xFF55AAFF));
 * </pre>
 *
 * Unless your source starts with {@code #version}, it is GLSL 1.20 and these are there already:
 * <ul>
 *   <li>{@code vec4 color}, {@code vec2 uv}: color and texture position of the drawing</li>
 *   <li>{@code vec3 pos}: position inside {@link Render3D#at}; elsewhere relative to the camera</li>
 *   <li>{@code vec3 view}: position as seen from the camera; {@code normal()}: the surface's direction there</li>
 *   <li>{@code float time} (seconds), {@code vec2 resolution} (pixels), {@code sampler2D tex} (the drawing's texture)</li>
 *   <li>{@code sampler2D depth}: depth of the world, only in 3D</li>
 * </ul>
 *
 * It is compiled when it is first used. When that fails, the drawing appears
 * without it, and {@link #getError} and api_debug.log have the message.
 * Since API 1.4.
 */
public final class Shader {
    private static final long START = System.nanoTime();

    private static final String VARYINGS = "#version 120\n"
            + "varying vec4 color; varying vec2 uv; varying vec3 pos; varying vec3 view;\n"
            + "uniform float time; uniform vec2 resolution;\n";
    private static final String VERTEX = VARYINGS + "void main() {\n"
            + "  color = gl_Color; uv = gl_MultiTexCoord0.xy; pos = gl_Vertex.xyz;\n"
            + "  view = (gl_ModelViewMatrix * gl_Vertex).xyz; gl_Position = ftransform();\n}\n";
    private static final String FRAGMENT = VARYINGS + "uniform sampler2D tex; uniform sampler2D depth;\n"
            + "vec3 normal() { return normalize(cross(dFdx(view), dFdy(view))); }\n";

    private final String vertex, fragment;
    private final Map<String, float[]> values = new LinkedHashMap<>();
    private final Map<String, Image> images = new LinkedHashMap<>();
    private final int[] program = {0};
    private boolean compiled;
    private String error;

    public Shader(String fragmentSource) {
        this(null, fragmentSource);
    }

    /** @param vertexSource null for the normal one */
    public Shader(String vertexSource, String fragmentSource) {
        vertex = vertexSource == null ? VERTEX : complete(VARYINGS, vertexSource);
        fragment = complete(FRAGMENT, fragmentSource == null ? "" : fragmentSource);
        int[] id = program;
        Gpu.track(this, () -> NativeRender.shaderDelete(id[0]));
    }

    private static String complete(String head, String source) {
        // #line: the line numbers in error messages are yours
        return source.trim().startsWith("#version") ? source.trim() : head + "#line 1\n" + source;
    }

    /** Sets a float, vec2, vec3 or vec4 uniform; it keeps the value until you change it. */
    public Shader set(String name, float... value) {
        if (name != null && value != null && value.length >= 1 && value.length <= 4) {
            synchronized (values) {
                values.put(name, value.clone());
            }
        }
        return this;
    }

    /** Sets a vec4 uniform to an ARGB color. */
    public Shader setColor(String name, int argb) {
        return set(name, (argb >> 16 & 0xFF) / 255f, (argb >> 8 & 0xFF) / 255f, (argb & 0xFF) / 255f, (argb >>> 24) / 255f);
    }

    /** Sets a sampler2D uniform, up to 5 per shader. */
    public Shader setImage(String name, Image image) {
        synchronized (values) {
            if (image == null) images.remove(name);
            else if (name != null) images.put(name, image);
        }
        return this;
    }

    /** Draws with the shader. Can be used inside {@link Render3D#bloom} and {@link Render3D#at}, and around them. */
    public void use(Runnable drawing) {
        if (drawing == null) return;
        int previous = begin();
        try {
            drawing.run();
        } finally {
            if (previous >= 0) NativeRender.shaderEnd(previous);
        }
    }

    private int begin() {
        if (!compiled) {
            compiled = true;
            String[] message = new String[1];
            program[0] = NativeRender.shaderCompile(vertex, fragment, message);
            if (program[0] == 0) {
                error = message[0];
                Mc.debug("shader: " + error);
            }
        }
        int id = program[0];
        int previous = NativeRender.shaderBegin(id);
        if (previous < 0) return previous;
        NativeRender.shaderUniform(id, "time", new float[]{(System.nanoTime() - START) / 1000000 / 1000f});
        synchronized (values) {
            for (Map.Entry<String, float[]> v : values.entrySet()) NativeRender.shaderUniform(id, v.getKey(), v.getValue());
            int unit = 2;
            for (Map.Entry<String, Image> v : images.entrySet())
                NativeRender.shaderTexture(id, v.getKey(), unit++, v.getValue().getTextureId());
        }
        return previous;
    }

    /** The compiler's message when the shader does not work, else null. Known after the first use. */
    public String getError() {
        return error;
    }
}
