package net.ovson.loader;

import java.net.URL;
import java.net.URLClassLoader;

public final class OVsonApiClassLoader extends URLClassLoader {
    static {
        registerAsParallelCapable();
    }

    public OVsonApiClassLoader(URL[] urls, ClassLoader parent) {
        super(urls, parent);
    }

    private static boolean childFirst(String name) {
        return (name.startsWith("net.ovson.api.") && !name.startsWith("net.ovson.api.hook."))
                || name.startsWith("org.objectweb.asm.");
    }

    @Override
    protected Class<?> loadClass(String name, boolean resolve) throws ClassNotFoundException {
        if (childFirst(name)) {
            synchronized (getClassLoadingLock(name)) {
                Class<?> c = findLoadedClass(name);
                if (c == null) {
                    try {
                        c = findClass(name);
                    } catch (ClassNotFoundException ignored) {
                        c = null;
                    }
                }
                if (c != null) {
                    if (resolve) resolveClass(c);
                    return c;
                }
            }
        }
        return super.loadClass(name, resolve);
    }
}
