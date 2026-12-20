package net.ovson.api.hooks;

import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.Opcodes;
import org.objectweb.asm.Type;
import org.objectweb.asm.tree.*;

import java.util.ArrayList;
import java.util.List;

/**
 * Adds the calls to HookBridge to a method:
 *
 * <pre>
 * Object[] ctx = {this, args..., null, null};
 * if (HookBridge.before(ctx, id)) return (T) ctx[result];
 * args... = ctx[1...];
 * ... original code, and instead of every "return x":
 * ctx[result] = x; HookBridge.after(ctx, id); return (T) ctx[result];
 * </pre>
 *
 * ctx is a new local variable behind the existing ones, so every stack map
 * frame is extended by it. Internal.
 */
final class HookInjector implements Opcodes {
    private HookInjector() {}

    private static final String BRIDGE = "net/ovson/api/hook/HookBridge";
    private static final String ARRAY = "[Ljava/lang/Object;";

    static final class Site {
        final int id;
        final String name, desc;
        final boolean before, after;

        Site(int id, String name, String desc, boolean before, boolean after) {
            this.id = id;
            this.name = name;
            this.desc = desc;
            this.before = before;
            this.after = after;
        }
    }

    static byte[] inject(byte[] bytes, List<Site> sites) {
        ClassNode cn = new ClassNode();
        new ClassReader(bytes).accept(cn, ClassReader.EXPAND_FRAMES);
        for (Site s : sites) {
            boolean found = false;
            for (MethodNode mn : cn.methods) {
                if (!mn.name.equals(s.name) || !mn.desc.equals(s.desc)) continue;
                inject(cn, mn, s);
                found = true;
            }
            if (!found) throw new IllegalStateException("no method " + s.name + s.desc);
        }
        ClassWriter cw = new ClassWriter(ClassWriter.COMPUTE_MAXS);
        cn.accept(cw);
        return cw.toByteArray();
    }

    private static void inject(ClassNode cn, MethodNode mn, Site s) {
        boolean isStatic = (mn.access & ACC_STATIC) != 0;
        Type[] args = Type.getArgumentTypes(mn.desc);
        Type ret = Type.getReturnType(mn.desc);
        int ctx = mn.maxLocals;
        int result = args.length + 1;

        for (AbstractInsnNode n : mn.instructions.toArray()) {
            if (n instanceof FrameNode) {
                FrameNode f = (FrameNode) n;
                f.local = withCtx(f.local, ctx);
            } else if (s.after && n.getOpcode() >= IRETURN && n.getOpcode() <= RETURN) {
                InsnList l = new InsnList();
                if (ret != Type.VOID_TYPE) {
                    box(l, ret);
                    l.add(new VarInsnNode(ALOAD, ctx));
                    l.add(new InsnNode(SWAP));
                    push(l, result);
                    l.add(new InsnNode(SWAP));
                    l.add(new InsnNode(AASTORE));
                }
                l.add(new VarInsnNode(ALOAD, ctx));
                push(l, s.id);
                l.add(new MethodInsnNode(INVOKESTATIC, BRIDGE, "after", "(" + ARRAY + "I)V", false));
                if (ret != Type.VOID_TYPE) load(l, ctx, result, ret);
                mn.instructions.insertBefore(n, l);
            }
        }

        InsnList l = new InsnList();
        push(l, args.length + 3);
        l.add(new TypeInsnNode(ANEWARRAY, "java/lang/Object"));
        l.add(new VarInsnNode(ASTORE, ctx));
        int firstArg = isStatic ? 0 : 1;
        if (!isStatic) {
            l.add(new VarInsnNode(ALOAD, ctx));
            push(l, 0);
            l.add(new VarInsnNode(ALOAD, 0));
            l.add(new InsnNode(AASTORE));
        }
        int slot = firstArg;
        for (int i = 0; i < args.length; i++) {
            l.add(new VarInsnNode(ALOAD, ctx));
            push(l, i + 1);
            l.add(new VarInsnNode(args[i].getOpcode(ILOAD), slot));
            box(l, args[i]);
            l.add(new InsnNode(AASTORE));
            slot += args[i].getSize();
        }
        if (s.before) {
            FrameNode start = (cn.version & 0xFFFF) >= V1_6 ? startFrame(cn, isStatic, args, ctx) : null;
            LabelNode run = new LabelNode();
            l.add(new VarInsnNode(ALOAD, ctx));
            push(l, s.id);
            l.add(new MethodInsnNode(INVOKESTATIC, BRIDGE, "before", "(" + ARRAY + "I)Z", false));
            l.add(new JumpInsnNode(IFEQ, run));
            returnCancelled(l, ctx, result, ret, start);
            l.add(run);
            if (start != null) l.add(start.clone(null));
            slot = firstArg;
            for (int i = 0; i < args.length; i++) {
                load(l, ctx, i + 1, args[i]);
                l.add(new VarInsnNode(args[i].getOpcode(ISTORE), slot));
                slot += args[i].getSize();
            }
            l.add(new InsnNode(NOP));  // the original code may begin with a frame of its own
        }
        mn.instructions.insert(l);
    }

    /** return (T) ctx[result], or 0 / false when there is none. */
    private static void returnCancelled(InsnList l, int ctx, int result, Type ret, FrameNode start) {
        if (ret == Type.VOID_TYPE) {
            l.add(new InsnNode(RETURN));
            return;
        }
        if (wrapper(ret) != null) {
            LabelNode has = new LabelNode();
            l.add(new VarInsnNode(ALOAD, ctx));
            push(l, result);
            l.add(new InsnNode(AALOAD));
            l.add(new JumpInsnNode(IFNONNULL, has));
            int sort = ret.getSort();
            l.add(new InsnNode(sort == Type.LONG ? LCONST_0 : sort == Type.DOUBLE ? DCONST_0
                    : sort == Type.FLOAT ? FCONST_0 : ICONST_0));
            l.add(new InsnNode(ret.getOpcode(IRETURN)));
            l.add(has);
            if (start != null) l.add(start.clone(null));
        }
        load(l, ctx, result, ret);
        l.add(new InsnNode(ret.getOpcode(IRETURN)));
    }

    // ---------------------------------------------------------------- frames

    /** The frame right after the prologue: this, the arguments and ctx. */
    private static FrameNode startFrame(ClassNode cn, boolean isStatic, Type[] args, int ctx) {
        List<Object> locals = new ArrayList<>();
        if (!isStatic) locals.add(cn.name);
        for (Type t : args) {
            switch (t.getSort()) {
                case Type.LONG: locals.add(LONG); break;
                case Type.DOUBLE: locals.add(DOUBLE); break;
                case Type.FLOAT: locals.add(FLOAT); break;
                case Type.ARRAY:
                case Type.OBJECT: locals.add(t.getInternalName()); break;
                default: locals.add(INTEGER);
            }
        }
        List<Object> all = withCtx(locals, ctx);
        return new FrameNode(F_NEW, all.size(), all.toArray(), 0, new Object[0]);
    }

    private static List<Object> withCtx(List<Object> locals, int ctx) {
        List<Object> out = locals == null ? new ArrayList<>() : new ArrayList<>(locals);
        int size = 0;
        for (Object o : out) size += LONG.equals(o) || DOUBLE.equals(o) ? 2 : 1;
        for (; size < ctx; size++) out.add(TOP);
        out.add(ARRAY);
        return out;
    }

    // ---------------------------------------------------------------- values

    private static void push(InsnList l, int v) {
        if (v >= 0 && v <= 5) l.add(new InsnNode(ICONST_0 + v));
        else if (v <= Byte.MAX_VALUE) l.add(new IntInsnNode(BIPUSH, v));
        else l.add(new LdcInsnNode(v));
    }

    /** {wrapper, unboxing method}, null for objects. */
    private static String[] wrapper(Type t) {
        switch (t.getSort()) {
            case Type.BOOLEAN: return new String[]{"java/lang/Boolean", "booleanValue"};
            case Type.CHAR: return new String[]{"java/lang/Character", "charValue"};
            case Type.BYTE: return new String[]{"java/lang/Byte", "byteValue"};
            case Type.SHORT: return new String[]{"java/lang/Short", "shortValue"};
            case Type.INT: return new String[]{"java/lang/Integer", "intValue"};
            case Type.FLOAT: return new String[]{"java/lang/Float", "floatValue"};
            case Type.LONG: return new String[]{"java/lang/Long", "longValue"};
            case Type.DOUBLE: return new String[]{"java/lang/Double", "doubleValue"};
            default: return null;
        }
    }

    private static void box(InsnList l, Type t) {
        String[] w = wrapper(t);
        if (w == null) return;
        l.add(new MethodInsnNode(INVOKESTATIC, w[0], "valueOf", "(" + t.getDescriptor() + ")L" + w[0] + ";", false));
    }

    /** (T) ctx[index] */
    private static void load(InsnList l, int ctx, int index, Type t) {
        l.add(new VarInsnNode(ALOAD, ctx));
        push(l, index);
        l.add(new InsnNode(AALOAD));
        String[] w = wrapper(t);
        l.add(new TypeInsnNode(CHECKCAST, w != null ? w[0] : t.getInternalName()));
        if (w != null) l.add(new MethodInsnNode(INVOKEVIRTUAL, w[0], w[1], "()" + t.getDescriptor(), false));
    }
}
