package net.ovson.api.hook;

import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.Opcodes;
import org.objectweb.asm.tree.*;

/**
 * Injects {@code WorldRenderHook.onRenderWorldLast(partialTicks)} into
 * EntityRenderer.renderWorldPass(int, float, long), right before the hand
 * is rendered (before the profiler's "hand" section, falling back to the
 * renderHand call). Leaves the class untouched when neither is found.
 */
public final class WorldRenderTransformer implements ClassTransformer {
    private static final String HOOK = "net/ovson/api/hook/WorldRenderHook";

    /** OneClient: a name the game runs with, published by OVson as a system property; null elsewhere. */
    private static String mc(String key) {
        try {
            return System.getProperty("ovson.mc." + key);
        } catch (Throwable t) {
            return null;
        }
    }

    private static boolean isTarget(String name) {
        return name.equals("net.minecraft.client.renderer.EntityRenderer") || name.equals("bfk")
                || name.equals(mc("C.net.minecraft.client.renderer.EntityRenderer"));
    }

    @Override
    public byte[] transform(String className, byte[] classBytes) {
        String name = className.replace('/', '.');
        if (!isTarget(name)) return null;
        try {
            ClassReader cr = new ClassReader(classBytes);
            ClassNode cn = new ClassNode();
            cr.accept(cn, 0);
            boolean done = false;
            for (MethodNode mn : cn.methods) {
                if (!"(IFJ)V".equals(mn.desc)) continue;
                if (!mn.name.equals("renderWorldPass") && !mn.name.equals("func_175068_a") && !mn.name.equals("a")
                        && !mn.name.equals(mc("M.net.minecraft.client.renderer.EntityRenderer.renderWorldPass"))) continue;
                if (alreadyHooked(mn)) return null;
                AbstractInsnNode at = findHandSection(mn);
                if (at == null) at = findRenderHand(mn);
                if (at == null) continue;
                InsnList call = new InsnList();
                call.add(new VarInsnNode(Opcodes.FLOAD, 2));  // partialTicks
                call.add(new MethodInsnNode(Opcodes.INVOKESTATIC, HOOK, "onRenderWorldLast", "(F)V", false));
                mn.instructions.insertBefore(at, call);
                // and right after the hand has been drawn (motion blur of the hand)
                MethodInsnNode hand = findRenderHandCall(mn);
                if (hand != null) {
                    InsnList after = new InsnList();
                    after.add(new VarInsnNode(Opcodes.FLOAD, 2));
                    after.add(new MethodInsnNode(Opcodes.INVOKESTATIC, HOOK, "onAfterHand", "(F)V", false));
                    mn.instructions.insert(hand, after);
                }
                done = true;
                break;
            }
            if (!done) return null;
            ClassWriter cw = new ClassWriter(ClassWriter.COMPUTE_MAXS);
            cn.accept(cw);
            return cw.toByteArray();
        } catch (Throwable t) {
            return null;
        }
    }

    private static boolean alreadyHooked(MethodNode mn) {
        for (AbstractInsnNode n : mn.instructions.toArray()) {
            if (n instanceof MethodInsnNode && HOOK.equals(((MethodInsnNode) n).owner)) return true;
        }
        return false;
    }

    /** The ALOAD/GETFIELD chain that starts the profiler "hand" call: insert before the LDC's statement. */
    private static AbstractInsnNode findHandSection(MethodNode mn) {
        for (AbstractInsnNode n : mn.instructions.toArray()) {
            if (n instanceof LdcInsnNode && "hand".equals(((LdcInsnNode) n).cst)) {
                // walk back to the start of the statement (this.mc.mcProfiler...)
                AbstractInsnNode start = n;
                AbstractInsnNode p = n.getPrevious();
                while (p != null && (p.getOpcode() == Opcodes.GETFIELD || p.getOpcode() == Opcodes.ALOAD
                        || p.getType() == AbstractInsnNode.LINE || p.getType() == AbstractInsnNode.LABEL)) {
                    if (p.getOpcode() == Opcodes.ALOAD || p.getOpcode() == Opcodes.GETFIELD) start = p;
                    if (p.getOpcode() == Opcodes.ALOAD) break;
                    p = p.getPrevious();
                }
                return start;
            }
        }
        return null;
    }

    /** this.renderHand(partialTicks, pass): insert before the receiver load. */
    /** The renderHand(partialTicks, pass) call itself. */
    private static MethodInsnNode findRenderHandCall(MethodNode mn) {
        for (AbstractInsnNode n : mn.instructions.toArray()) {
            if (!(n instanceof MethodInsnNode)) continue;
            MethodInsnNode m = (MethodInsnNode) n;
            if (!"(FI)V".equals(m.desc)) continue;
            if (m.name.equals("renderHand") || m.name.equals("func_78476_b") || m.name.equals("b")
                    || m.name.equals(mc("M.net.minecraft.client.renderer.EntityRenderer.renderHand"))) return m;
        }
        return null;
    }

    private static AbstractInsnNode findRenderHand(MethodNode mn) {
        for (AbstractInsnNode n : mn.instructions.toArray()) {
            if (!(n instanceof MethodInsnNode)) continue;
            MethodInsnNode m = (MethodInsnNode) n;
            if (!"(FI)V".equals(m.desc)) continue;
            if (!m.name.equals("renderHand") && !m.name.equals("func_78476_b") && !m.name.equals("b")
                    && !m.name.equals(mc("M.net.minecraft.client.renderer.EntityRenderer.renderHand"))) continue;
            // receiver + 2 args were pushed by: ALOAD 0, FLOAD 2, ILOAD 1
            AbstractInsnNode p = m.getPrevious();
            int found = 0;
            while (p != null && found < 3) {
                if (p.getOpcode() >= 0) found++;
                if (found == 3) return p;
                p = p.getPrevious();
            }
        }
        return null;
    }
}
