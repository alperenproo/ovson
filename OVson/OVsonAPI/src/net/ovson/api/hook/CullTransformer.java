package net.ovson.api.hook;

import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.Opcodes;
import org.objectweb.asm.tree.*;

/**
 * FPS Boost: puts an early-out at the start of
 * - RenderManager.renderEntityStatic(Entity, float, boolean) -> boolean
 *       if (CullHook.skipEntity(this, entity)) return false;
 * - TileEntityRendererDispatcher.renderTileEntity(TileEntity, float, int)
 *       if (CullHook.skipTile(this, tileEntity)) return;
 *
 * Both are the per-object entry points RenderGlobal uses each frame. The
 * class is left untouched when the method is not found.
 */
public final class CullTransformer implements ClassTransformer {
    private static final String HOOK = "net/ovson/api/hook/CullHook";

    /** OneClient: a name the game runs with, published by OVson as a system property; null elsewhere. */
    private static String mc(String key) {
        try {
            return System.getProperty("ovson.mc." + key);
        } catch (Throwable t) {
            return null;
        }
    }

    @Override
    public byte[] transform(String className, byte[] classBytes) {
        String name = className.replace('/', '.');
        boolean rm = name.equals("net.minecraft.client.renderer.entity.RenderManager") || name.equals("biu")
                || name.equals(mc("C.net.minecraft.client.renderer.entity.RenderManager"));
        boolean terd = name.equals("net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher")
                || name.equals("bhc")
                || name.equals(mc("C.net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher"));
        boolean profiler = name.equals("net.minecraft.profiler.Profiler") || name.equals("nt")
                || name.equals(mc("C.net.minecraft.profiler.Profiler"));
        if (profiler) return transformProfiler(classBytes);
        if (!rm && !terd) return null;
        try {
            ClassReader cr = new ClassReader(classBytes);
            ClassNode cn = new ClassNode();
            cr.accept(cn, 0);
            boolean frames = (cn.version & 0xFFFF) >= Opcodes.V1_6;
            boolean done = false;
            for (MethodNode mn : cn.methods) {
                if ((mn.access & Opcodes.ACC_STATIC) != 0 || mn.instructions.size() == 0) continue;
                if (rm && isRenderEntityStatic(mn)) {
                    if (alreadyHooked(mn)) return null;
                    insertEarlyOut(mn, "skipEntity", true, frames);
                    done = true;
                    break;
                }
                if (terd && isRenderTileEntity(mn)) {
                    if (alreadyHooked(mn)) return null;
                    insertEarlyOut(mn, "skipTile", false, frames);
                    done = true;
                    break;
                }
            }
            if (!done) return null;
            ClassWriter cw = new ClassWriter(ClassWriter.COMPUTE_MAXS);
            cn.accept(cw);
            return cw.toByteArray();
        } catch (Throwable t) {
            return null;
        }
    }

    // ---------------------------------------------------------------- profiler

    private static boolean isStart(String n, String d) {
        return "(Ljava/lang/String;)V".equals(d) && (n.equals("startSection") || n.equals("func_76320_a") || n.equals("a")
                || n.equals(mc("M.net.minecraft.profiler.Profiler.startSection")));
    }

    private static boolean isEnd(String n, String d) {
        return "()V".equals(d) && (n.equals("endSection") || n.equals("func_76319_b") || n.equals("b")
                || n.equals(mc("M.net.minecraft.profiler.Profiler.endSection")));
    }

    private static boolean isEndStart(String n, String d) {
        return "(Ljava/lang/String;)V".equals(d)
                && (n.equals("endStartSection") || n.equals("func_76318_c") || n.equals("c")
                || n.equals(mc("M.net.minecraft.profiler.Profiler.endStartSection")));
    }

    /**
     * Profiler.startSection(name) / endSection() get a call to CullHook at
     * their start (no branches, so no frames needed). endStartSection is
     * hooked only when it does not already go through the other two.
     */
    private static byte[] transformProfiler(byte[] classBytes) {
        try {
            ClassReader cr = new ClassReader(classBytes);
            ClassNode cn = new ClassNode();
            cr.accept(cn, 0);
            int hooked = 0;
            for (MethodNode mn : cn.methods) {
                if ((mn.access & (Opcodes.ACC_STATIC | Opcodes.ACC_ABSTRACT)) != 0 || mn.instructions.size() == 0)
                    continue;
                InsnList in = new InsnList();
                if (isStart(mn.name, mn.desc)) {
                    in.add(new VarInsnNode(Opcodes.ALOAD, 1));
                    in.add(new MethodInsnNode(Opcodes.INVOKESTATIC, HOOK, "profStart", "(Ljava/lang/String;)V", false));
                } else if (isEnd(mn.name, mn.desc)) {
                    in.add(new MethodInsnNode(Opcodes.INVOKESTATIC, HOOK, "profEnd", "()V", false));
                } else if (isEndStart(mn.name, mn.desc) && !callsOwnStartOrEnd(cn, mn)) {
                    in.add(new VarInsnNode(Opcodes.ALOAD, 1));
                    in.add(new MethodInsnNode(Opcodes.INVOKESTATIC, HOOK, "profEndStart", "(Ljava/lang/String;)V", false));
                } else {
                    continue;
                }
                if (alreadyHooked(mn)) return null;
                mn.instructions.insertBefore(mn.instructions.getFirst(), in);
                hooked++;
            }
            if (hooked < 2) return null;  // need at least start + end to be useful
            ClassWriter cw = new ClassWriter(ClassWriter.COMPUTE_MAXS);
            cn.accept(cw);
            return cw.toByteArray();
        } catch (Throwable t) {
            return null;
        }
    }

    private static boolean callsOwnStartOrEnd(ClassNode cn, MethodNode mn) {
        for (AbstractInsnNode n : mn.instructions.toArray()) {
            if (!(n instanceof MethodInsnNode)) continue;
            MethodInsnNode m = (MethodInsnNode) n;
            if (m.owner.equals(cn.name) && (isStart(m.name, m.desc) || isEnd(m.name, m.desc))) return true;
        }
        return false;
    }

    // ---------------------------------------------------------------- render culling

    /** renderEntityStatic(Entity, float, boolean) -> boolean */
    private static boolean isRenderEntityStatic(MethodNode mn) {
        if (!mn.name.equals("renderEntityStatic") && !mn.name.equals("func_147936_a") && !mn.name.equals("a")
                && !mn.name.equals(mc("M.net.minecraft.client.renderer.entity.RenderManager.renderEntityStatic")))
            return false;
        return mn.desc.equals("(Lnet/minecraft/entity/Entity;FZ)Z") || mn.desc.equals("(Lpk;FZ)Z")
                || mn.desc.equals(mc("D.(Lnet/minecraft/entity/Entity;FZ)Z"));
    }

    /** renderTileEntity(TileEntity, float, int) -> void */
    private static boolean isRenderTileEntity(MethodNode mn) {
        if (!mn.name.equals("renderTileEntity") && !mn.name.equals("func_180546_a") && !mn.name.equals("a")
                && !mn.name.equals(mc("M.net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher.renderTileEntity")))
            return false;
        return mn.desc.equals("(Lnet/minecraft/tileentity/TileEntity;FI)V") || mn.desc.equals("(Lakw;FI)V")
                || mn.desc.equals(mc("D.(Lnet/minecraft/tileentity/TileEntity;FI)V"));
    }

    private static boolean alreadyHooked(MethodNode mn) {
        for (AbstractInsnNode n : mn.instructions.toArray()) {
            if (n instanceof MethodInsnNode && HOOK.equals(((MethodInsnNode) n).owner)) return true;
        }
        return false;
    }

    /**
     *   ALOAD 0; ALOAD 1; INVOKESTATIC CullHook.<hook>(Object, Object)Z
     *   IFEQ go; [ICONST_0; IRETURN | RETURN]; go: (frame same)
     */
    private static void insertEarlyOut(MethodNode mn, String hook, boolean returnsBoolean, boolean frames) {
        InsnList in = new InsnList();
        LabelNode go = new LabelNode();
        in.add(new VarInsnNode(Opcodes.ALOAD, 0));
        in.add(new VarInsnNode(Opcodes.ALOAD, 1));
        in.add(new MethodInsnNode(Opcodes.INVOKESTATIC, HOOK, hook,
                "(Ljava/lang/Object;Ljava/lang/Object;)Z", false));
        in.add(new JumpInsnNode(Opcodes.IFEQ, go));
        if (returnsBoolean) {
            in.add(new InsnNode(Opcodes.ICONST_0));
            in.add(new InsnNode(Opcodes.IRETURN));
        } else {
            in.add(new InsnNode(Opcodes.RETURN));
        }
        in.add(go);
        // Java 7+ class files need a stack map frame at a jump target. Locals
        // and stack here equal the method's entry state: F_SAME.
        // (If the method already starts with a frame - a loop back to its first
        // instruction - that frame lands on `go` too; two frames at one
        // offset are invalid, so reuse it.)
        if (frames && !startsWithFrame(mn)) in.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
        mn.instructions.insertBefore(mn.instructions.getFirst(), in);
    }

    private static boolean startsWithFrame(MethodNode mn) {
        for (AbstractInsnNode n = mn.instructions.getFirst(); n != null; n = n.getNext()) {
            if (n instanceof FrameNode) return true;
            if (n.getOpcode() >= 0) return false;
        }
        return false;
    }
}
