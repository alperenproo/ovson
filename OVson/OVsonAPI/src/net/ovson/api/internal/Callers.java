package net.ovson.api.internal;

/**
 * Finds which plugin called an API method, by the class loader of the calling
 * class (every plugin jar and script has its own loader). Internal.
 */
public final class Callers {
    private Callers() {}

    private static final class Stack extends SecurityManager {
        Class<?>[] classes() {
            return getClassContext();
        }
    }

    /** Class loader of the plugin or script that called into the API, or null when unknown. */
    public static ClassLoader pluginLoader() {
        try {
            ClassLoader api = Callers.class.getClassLoader();
            for (Class<?> c : new Stack().classes()) {
                ClassLoader l = c.getClassLoader();
                if (l == null || l == api) continue;  // the JDK and the API itself
                if (isChildOf(l, api)) return l;
            }
        } catch (Throwable t) {
            Mc.debug("could not find the calling plugin: " + t);
        }
        return null;
    }

    private static boolean isChildOf(ClassLoader l, ClassLoader api) {
        for (ClassLoader p = l.getParent(); p != null; p = p.getParent()) {
            if (p == api) return true;
        }
        return false;
    }
}
