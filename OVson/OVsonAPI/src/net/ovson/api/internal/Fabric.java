package net.ovson.api.internal;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;

/**
 * Minecraft names on Fabric-based clients (OneClient: Ornithe, intermediary
 * names such as net.minecraft.unmapped.C_1234_). {@link Mc} knows every
 * class and member by its official (obfuscated) name; Fabric's
 * MappingResolver turns those into the names the game runs with.
 *
 * Inactive (every method returns null) on all other clients.
 */
final class Fabric {
    private Fabric() {}

    private static final String OFFICIAL = "official";

    private static Object resolver;
    private static Method mapClass, unmapClass, mapMethod, mapField;
    private static final boolean ACTIVE = init();

    private static final Map<String, String> toRuntime = new ConcurrentHashMap<>();
    private static final Map<String, String> toOfficial = new ConcurrentHashMap<>();

    private static boolean init() {
        try {
            ClassLoader l = Fabric.class.getClassLoader();
            Class<?> fl = Class.forName("net.fabricmc.loader.api.FabricLoader", false, l);
            Object loader = fl.getMethod("getInstance").invoke(null);
            Object r = fl.getMethod("getMappingResolver").invoke(loader);
            Class<?> mr = Class.forName("net.fabricmc.loader.api.MappingResolver", false, l);
            String ns = (String) mr.getMethod("getCurrentRuntimeNamespace").invoke(r);
            if (!"intermediary".equals(ns)) return false;
            mapClass = mr.getMethod("mapClassName", String.class, String.class);
            unmapClass = mr.getMethod("unmapClassName", String.class, String.class);
            mapMethod = mr.getMethod("mapMethodName", String.class, String.class, String.class, String.class);
            mapField = mr.getMethod("mapFieldName", String.class, String.class, String.class, String.class);
            resolver = r;
            Mc.debug("Fabric (intermediary) names in use: plugin API translates official -> intermediary");
            return true;
        } catch (Throwable t) {
            return false;  // not Fabric: nothing to translate
        }
    }

    static boolean active() {
        return ACTIVE;
    }

    private static String call(Method m, Object... args) {
        try {
            Object r = m.invoke(resolver, args);
            return r == null ? null : r.toString();
        } catch (Throwable t) {
            return null;
        }
    }

    /** Runtime class name (dotted) of an official one ("ave" -> "net.minecraft.unmapped.C_..."). */
    static String runtimeClass(String official) {
        if (!ACTIVE || official == null) return null;
        String dotted = official.replace('/', '.');
        String r = toRuntime.get(dotted);
        if (r == null) {
            r = call(mapClass, OFFICIAL, dotted);
            if (r == null) r = dotted;
            toRuntime.put(dotted, r);
            toOfficial.put(r, dotted);
        }
        return r;
    }

    /** Official class name (dotted) of a runtime one; JDK and unknown names come back as they are. */
    static String officialClass(String runtime) {
        if (!ACTIVE || runtime == null) return runtime;
        if (!runtime.startsWith("net.minecraft.")) return runtime;
        String r = toOfficial.get(runtime);
        if (r == null) {
            r = call(unmapClass, OFFICIAL, runtime);
            if (r == null) r = runtime;
            toOfficial.put(runtime, r);
        }
        return r;
    }

    /** Official JVM descriptor of a runtime type. */
    private static String officialDesc(Class<?> t) {
        if (t.isArray()) return "[" + officialDesc(t.getComponentType());
        if (t == int.class) return "I";
        if (t == long.class) return "J";
        if (t == float.class) return "F";
        if (t == double.class) return "D";
        if (t == boolean.class) return "Z";
        if (t == byte.class) return "B";
        if (t == char.class) return "C";
        if (t == short.class) return "S";
        if (t == void.class) return "V";
        return "L" + officialClass(t.getName()).replace('.', '/') + ";";
    }

    /** {@code c} and everything it extends or implements, nearest first. */
    private static List<Class<?>> hierarchy(Class<?> c) {
        List<Class<?>> out = new ArrayList<>();
        Set<Class<?>> seen = new HashSet<>();
        ArrayDeque<Class<?>> queue = new ArrayDeque<>();
        queue.add(c);
        while (!queue.isEmpty() && out.size() < 64) {
            Class<?> k = queue.poll();
            if (k == null || !seen.add(k) || k.getName().startsWith("java.")) continue;
            out.add(k);
            if (k.getSuperclass() != null) queue.add(k.getSuperclass());  // ArrayDeque takes no nulls
            for (Class<?> i : k.getInterfaces()) queue.add(i);
        }
        return out;
    }

    /**
     * The field official {@code notchName} of {@code c} or a superclass.
     * Fabric needs the field's descriptor, which the API's tables do not
     * have: each field of the class is tried with its own type instead.
     */
    static Field field(Class<?> c, String notchName) {
        if (!ACTIVE || c == null || notchName == null) return null;
        try {
            for (Class<?> k = c; k != null && !k.getName().startsWith("java."); k = k.getSuperclass()) {
                String owner = officialClass(k.getName());
                for (Field f : k.getDeclaredFields()) {
                    String r = call(mapField, OFFICIAL, owner, notchName, officialDesc(f.getType()));
                    if (f.getName().equals(r)) return f;
                }
            }
        } catch (Throwable t) {
            // a field type that cannot be loaded (missing library)
            Mc.debug("Fabric field lookup failed in " + c.getName() + ": " + t);
        }
        return null;
    }

    /**
     * The runtime name of official method {@code notchName officialDesc} on
     * {@code c}. Fabric lists a method only on the class that first declares
     * it, so the superclasses and interfaces are asked too. Null if unknown.
     */
    static String methodName(Class<?> c, String notchName, String officialDesc) {
        if (!ACTIVE || c == null || notchName == null || officialDesc == null) return null;
        try {
            for (Class<?> k : hierarchy(c)) {
                String r = call(mapMethod, OFFICIAL, officialClass(k.getName()), notchName, officialDesc);
                if (r != null && !r.equals(notchName)) return r;
            }
        } catch (Throwable t) {
            Mc.debug("Fabric method lookup failed in " + c.getName() + ": " + t);
        }
        return null;
    }
}
