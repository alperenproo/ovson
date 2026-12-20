package net.ovson.api.event;

import net.ovson.api.event.render.Render3DEvent;

import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.util.*;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.function.Function;

/**
 * Delivers events to {@link EventHandler} methods.
 *
 * <ul>
 *   <li>Handlers declared in superclasses of the listener are registered too.</li>
 *   <li>A handler for a base type receives every subclass event
 *       ({@code PacketEvent} gets both send and receive).</li>
 *   <li>Higher {@link EventHandler#priority()} runs first.</li>
 *   <li>A handler that throws is logged with its plugin's name and the
 *       remaining handlers still run.</li>
 *   <li>Thread-safe: events may be posted from the client thread (render,
 *       tick, input) and the network thread (packets).</li>
 * </ul>
 */
public final class EventBus {
    private static final EventBus INSTANCE = new EventBus();

    public static EventBus getInstance() {
        return INSTANCE;
    }

    /** Hook used by the runtime to see every event first (internal). */
    public static volatile java.util.function.Consumer<Event> internalObserver;

    /** Maps a listener to its plugin name for error messages (set by PluginManager). */
    public static volatile Function<Object, String> ownerNamer;

    private final Map<Class<?>, List<ListenerMethod>> listenerMap = new ConcurrentHashMap<>();
    /** Event class -> handlers that accept it (cached, rebuilt on change). */
    private final Map<Class<?>, ListenerMethod[]> dispatchCache = new ConcurrentHashMap<>();

    private EventBus() {}

    public void register(Object listener) {
        if (listener == null) return;
        Set<String> seen = new HashSet<>();
        for (Class<?> c = listener.getClass(); c != null && c != Object.class; c = c.getSuperclass()) {
            for (Method method : c.getDeclaredMethods()) {
                EventHandler ann = method.getAnnotation(EventHandler.class);
                if (ann == null || method.getParameterCount() != 1) continue;
                Class<?> paramType = method.getParameterTypes()[0];
                if (!Event.class.isAssignableFrom(paramType)) continue;
                // an override in a subclass wins over the parent's method
                if (!seen.add(method.getName() + "#" + paramType.getName())) continue;
                try {
                    method.setAccessible(true);
                } catch (Throwable ignored) {}
                listenerMap.computeIfAbsent(paramType, k -> new CopyOnWriteArrayList<>())
                        .add(new ListenerMethod(listener, method, ann.priority(), ann.ignoreCancelled()));
            }
        }
        dispatchCache.clear();
    }

    public void unregister(Object listener) {
        if (listener == null) return;
        for (List<ListenerMethod> list : listenerMap.values()) {
            list.removeIf(lm -> lm.instance == listener);
        }
        dispatchCache.clear();
    }

    /** Removes every listener whose class was loaded by the given loader (a plugin's jar). */
    public void unregisterAll(ClassLoader loader) {
        if (loader == null) return;
        for (List<ListenerMethod> list : listenerMap.values()) {
            list.removeIf(lm -> lm.instance.getClass().getClassLoader() == loader);
        }
        dispatchCache.clear();
    }

    public void clear() {
        listenerMap.clear();
        dispatchCache.clear();
    }

    /** True when something listens to this event type (or a base type of it). */
    public boolean hasListeners(Class<? extends Event> type) {
        return handlersFor(type).length > 0;
    }

    private ListenerMethod[] handlersFor(Class<?> type) {
        ListenerMethod[] cached = dispatchCache.get(type);
        if (cached != null) return cached;
        List<ListenerMethod> all = new ArrayList<>();
        for (Map.Entry<Class<?>, List<ListenerMethod>> e : listenerMap.entrySet()) {
            if (e.getKey().isAssignableFrom(type)) all.addAll(e.getValue());
        }
        all.sort((a, b) -> Integer.compare(b.priority, a.priority));
        ListenerMethod[] arr = all.toArray(new ListenerMethod[0]);
        dispatchCache.put(type, arr);
        return arr;
    }

    public void post(Event event) {
        if (event == null) return;
        java.util.function.Consumer<Event> obs = internalObserver;
        if (obs != null) {
            try {
                obs.accept(event);
            } catch (Throwable ignored) {}
        }
        for (ListenerMethod lm : handlersFor(event.getClass())) {
            if (lm.ignoreCancelled && event instanceof Cancellable && ((Cancellable) event).isCancelled()) continue;
            try {
                lm.method.invoke(lm.instance, event);
            } catch (Throwable e) {
                Throwable cause = e instanceof InvocationTargetException && e.getCause() != null ? e.getCause() : e;
                report(lm, event, cause);
            }
            if (event instanceof Render3DEvent) net.ovson.api.render.Render3D.reset();
        }
    }

    private void report(ListenerMethod lm, Event event, Throwable t) {
        String owner = null;
        Function<Object, String> namer = ownerNamer;
        if (namer != null) {
            try {
                owner = namer.apply(lm.instance);
            } catch (Throwable ignored) {}
        }
        String where = (owner != null ? "[" + owner + "] " : "") + lm.instance.getClass().getName() + "." + lm.method.getName();
        System.err.println("[OVson] Event handler " + where + " failed on " + event.getClass().getSimpleName() + ": " + t);
        t.printStackTrace();
        net.ovson.api.internal.Mc.debug("handler " + where + " threw on " + event.getClass().getSimpleName() + ": " + t);
    }

    private static final class ListenerMethod {
        final Object instance;
        final Method method;
        final int priority;
        final boolean ignoreCancelled;

        ListenerMethod(Object instance, Method method, int priority, boolean ignoreCancelled) {
            this.instance = instance;
            this.method = method;
            this.priority = priority;
            this.ignoreCancelled = ignoreCancelled;
        }
    }
}
