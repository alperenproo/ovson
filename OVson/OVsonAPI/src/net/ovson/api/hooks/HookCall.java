package net.ovson.api.hooks;

/** One call of a hooked method. Only valid while the handler runs. */
public final class HookCall {
    private final Object[] ctx;
    private final HookManager.Target target;
    private final boolean before;

    HookCall(Object[] ctx, HookManager.Target target, boolean before) {
        this.ctx = ctx;
        this.target = target;
        this.before = before;
    }

    /** The Minecraft object the method was called on; null for a static method. */
    public Object getThis() {
        return ctx[0];
    }

    public int getArgCount() {
        return ctx.length - 3;
    }

    /**
     * Argument {@code index} (0 = first). Numbers and booleans are boxed,
     * Minecraft objects are the raw ones.
     */
    public Object getArg(int index) {
        return ctx[slot(index)];
    }

    /**
     * Changes an argument; only in a {@code before} hook.
     *
     * @throws IllegalArgumentException when the value does not fit the parameter
     */
    public void setArg(int index, Object value) {
        if (!before) throw new IllegalStateException("the method already ran: use a before hook");
        int slot = slot(index);
        ctx[slot] = convert(target.params[slot - 1], value);
    }

    /** Before hooks: the method does not run and returns 0 / false / null. Its after hooks do not run. */
    public void cancel() {
        if (!before) throw new IllegalStateException("the method already ran: use a before hook");
        ctx[ctx.length - 2] = null;
        ctx[ctx.length - 1] = Boolean.TRUE;
    }

    /** Before hooks: the method does not run and returns {@code result}. */
    public void cancel(Object result) {
        Object r = result(result);
        cancel();
        ctx[ctx.length - 2] = r;
    }

    public boolean isCancelled() {
        return ctx[ctx.length - 1] != null;
    }

    /** After hooks: what the method returned (null for void). */
    public Object getResult() {
        return ctx[ctx.length - 2];
    }

    /** After hooks: returns something else. In a before hook use {@link #cancel(Object)}. */
    public void setResult(Object result) {
        if (before) throw new IllegalStateException("the method did not run yet: use cancel(result) or an after hook");
        ctx[ctx.length - 2] = result(result);
    }

    private Object result(Object value) {
        if (target.result == void.class) throw new IllegalStateException("the method returns nothing");
        return convert(target.result, value);
    }

    private int slot(int index) {
        if (index < 0 || index >= getArgCount()) {
            throw new IndexOutOfBoundsException("argument " + index + ", the method has " + getArgCount());
        }
        return index + 1;
    }

    /** The game casts the value right after the handler, so a wrong type must not get there. */
    private static Object convert(Class<?> type, Object v) {
        if (!type.isPrimitive()) {
            if (v == null || type.isInstance(v)) return v;
        } else if (type == boolean.class) {
            if (v instanceof Boolean) return v;
        } else if (type == char.class) {
            if (v instanceof Character) return v;
        } else if (v instanceof Number) {
            Number n = (Number) v;
            if (type == int.class) return n.intValue();
            if (type == float.class) return n.floatValue();
            if (type == double.class) return n.doubleValue();
            if (type == long.class) return n.longValue();
            if (type == short.class) return n.shortValue();
            if (type == byte.class) return n.byteValue();
        }
        throw new IllegalArgumentException("needs " + type.getName() + ", got "
                + (v == null ? "null" : v.getClass().getName()));
    }
}
