package net.ovson.api.bridge;

import net.ovson.api.PluginManager;
import net.ovson.api.internal.Mc;
import net.ovson.api.internal.Owned;

import java.lang.reflect.InvocationHandler;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.List;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.function.Consumer;

/**
 * How plugins talk to each other, without needing each other's jar.
 *
 * <p><b>Values</b>: {@link #set} and {@link #get}, one map for everybody.
 *
 * <p><b>Messages</b>: whoever listens gets them.
 * <pre>
 * Bridge.on("myplugin.target", name -&gt; ChatAPI.showClientMessage("New target: " + name));
 * Bridge.send("myplugin.target", "Steve");                       // in any plugin
 * </pre>
 *
 * <p><b>Services</b>: calling methods of another plugin. Both declare the same
 * interface in their own code; only method names and parameters have to match.
 * <pre>
 * interface Ranks { String rankOf(String player); }
 *
 * Bridge.provide("ranks", (Ranks) player -&gt; "VIP");              // plugin A
 *
 * Ranks ranks = Bridge.service("ranks", Ranks.class);            // plugin B
 * if (Bridge.hasService("ranks")) ranks.rankOf("Steve");
 * </pre>
 *
 * Start names with your plugin's name. Share types of Java and the API; a class
 * of your own jar is unknown to other plugins (interfaces of a service may be used in it).
 * Listeners and services end when the plugin is turned off; values stay until removed.
 */
public final class Bridge {
    private Bridge() {}

    // ---------------------------------------------------------------- values

    private static final ConcurrentHashMap<String, Object> map = new ConcurrentHashMap<>();

    public static void set(String key, Object value) {
        map.put(key, value);
    }

    public static Object get(String key) {
        return map.get(key);
    }

    public static boolean has(String key) {
        return map.containsKey(key);
    }

    public static void remove(String key) {
        map.remove(key);
    }

    public static void clear() {
        map.clear();
    }

    public static Set<String> keys() {
        return map.keySet();
    }

    // -------------------------------------------------------------- messages

    private static final ConcurrentHashMap<String, List<Listener>> LISTENERS = new ConcurrentHashMap<>();

    private static final class Listener {
        final ClassLoader owner;
        final Consumer<Object> handler;

        Listener(ClassLoader owner, Consumer<Object> handler) {
            this.owner = owner;
            this.handler = handler;
        }
    }

    /**
     * Calls {@code handler} for every message on the channel, on the thread it
     * was sent from. Since API 1.4.
     *
     * @return stops listening
     */
    public static Runnable on(String channel, Consumer<Object> handler) {
        if (channel == null || handler == null) throw new IllegalArgumentException("channel or handler is null");
        Listener l = new Listener(Owned.ownerOf(handler), handler);
        List<Listener> list = LISTENERS.computeIfAbsent(channel, k -> new CopyOnWriteArrayList<>());
        if (Owned.add(l.owner, l, () -> list.remove(l))) list.add(l);
        return () -> {
            list.remove(l);
            Owned.remove(l.owner, l);
        };
    }

    /** Sends a message; {@code data} may be null. Returns how many listeners got it. Since API 1.4. */
    public static int send(String channel, Object data) {
        List<Listener> list = channel == null ? null : LISTENERS.get(channel);
        if (list == null) return 0;
        int n = 0;
        for (Listener l : list) {
            n++;
            try {
                l.handler.accept(data);
            } catch (Throwable t) {
                Mc.debug("message " + channel + ": listener of " + PluginManager.nameOf(l.owner) + " threw " + t);
            }
        }
        return n;
    }

    // -------------------------------------------------------------- services

    private static final ConcurrentHashMap<String, Service> SERVICES = new ConcurrentHashMap<>();

    private static final class Service {
        final ClassLoader owner;
        final Object target;

        Service(ClassLoader owner, Object target) {
            this.owner = owner;
            this.target = target;
        }
    }

    /**
     * Lets other plugins call the methods {@code implementation} has from its
     * interfaces. Offering a name of your own again replaces it. Since API 1.4.
     *
     * @return false when another plugin has a service with this name
     */
    public static boolean provide(String name, Object implementation) {
        if (name == null || implementation == null) throw new IllegalArgumentException("name or implementation is null");
        Service s = new Service(Owned.ownerOf(implementation), implementation);
        Service old = SERVICES.putIfAbsent(name, s);
        if (old != null) {
            if (old.owner != s.owner || !SERVICES.replace(name, old, s)) return false;
            Owned.remove(old.owner, old);
        }
        if (Owned.add(s.owner, s, () -> SERVICES.remove(name, s))) return true;
        SERVICES.remove(name, s);
        return false;
    }

    /** Whether a plugin offers this service right now. Since API 1.4. */
    public static boolean hasService(String name) {
        return name != null && SERVICES.containsKey(name);
    }

    /**
     * A service of another plugin, seen through your own copy of its interface.
     * Never null, and it may be asked for before the other plugin is loaded: the
     * service is looked up at every call, also after that plugin was reloaded.
     * A call throws {@link IllegalStateException} when nobody offers it or it has
     * no such method. Since API 1.4.
     */
    public static <T> T service(String name, Class<T> type) {
        if (name == null || type == null || !type.isInterface())
            throw new IllegalArgumentException("a service needs a name and an interface");
        return type.cast(proxy(type, name, () -> {
            Service s = SERVICES.get(name);
            return s == null ? null : s.target;
        }));
    }

    private static Object proxy(Class<?> type, String name, java.util.function.Supplier<Object> target) {
        InvocationHandler h = (self, method, args) -> {
            if (method.getDeclaringClass() == Object.class) {
                switch (method.getName()) {
                    case "equals": return self == args[0];
                    case "hashCode": return System.identityHashCode(self);
                    default: return "service " + name;
                }
            }
            Object t = target.get();
            if (t == null) throw new IllegalStateException("no plugin offers the service " + name);
            Method m = find(t.getClass(), method);
            if (m == null) throw new IllegalStateException("the service " + name + " has no method " + method.getName()
                    + " with these parameters");
            Object[] a = args == null ? new Object[0] : args.clone();
            Class<?>[] want = m.getParameterTypes();
            for (int i = 0; i < a.length; i++) a[i] = convert(a[i], want[i], name);
            try {
                return convert(m.invoke(t, a), method.getReturnType(), name);
            } catch (InvocationTargetException e) {
                Throwable cause = e.getCause();
                if (cause instanceof RuntimeException || cause instanceof Error) throw cause;
                throw new IllegalStateException("the service " + name + " failed: " + cause, cause);
            }
        };
        return Proxy.newProxyInstance(type.getClassLoader(), new Class<?>[]{type}, h);
    }

    /** An interface each plugin has its own copy of: shown as the other's copy. */
    private static Object convert(Object value, Class<?> want, String name) {
        if (value == null || want.isPrimitive() || want.isInstance(value)) return value;
        if (want.isInterface()) return proxy(want, name, () -> value);
        if (want == void.class) return null;
        throw new IllegalStateException("the service " + name + " uses " + value.getClass().getName()
                + ", which is not the other plugin's " + want.getName());
    }

    /** The method with this name and matching parameters that an interface of the class declares. */
    private static Method find(Class<?> c, Method wanted) {
        for (Class<?> k = c; k != null; k = k.getSuperclass()) {
            for (Class<?> i : k.getInterfaces()) {
                for (Method m : i.getMethods()) {
                    if (m.getName().equals(wanted.getName()) && matches(m.getParameterTypes(), wanted.getParameterTypes())) {
                        m.setAccessible(true);
                        return m;
                    }
                }
            }
        }
        return null;
    }

    private static boolean matches(Class<?>[] has, Class<?>[] wanted) {
        if (has.length != wanted.length) return false;
        for (int i = 0; i < has.length; i++) {
            // interfaces are converted
            if (!has[i].isAssignableFrom(wanted[i]) && !(has[i].isInterface() && wanted[i].isInterface())) return false;
        }
        return true;
    }
}
