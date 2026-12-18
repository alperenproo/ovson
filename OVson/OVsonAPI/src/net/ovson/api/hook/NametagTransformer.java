package net.ovson.api.hook;

import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.Opcodes;
import org.objectweb.asm.Type;
import org.objectweb.asm.tree.*;

/**
 * Puts a call to {@link NametagHook} at the start of the method that draws one
 * name tag line, so a stats line can be drawn above a player's name:
 *
 * - Render.renderLivingLabel(Entity, String, double x, double y, double z, int)
 *   (vanilla, Forge, Badlion): class net.minecraft.client.renderer.entity.Render
 *   or biv, method renderLivingLabel / func_147906_a / a
 *   -> NametagHook.onLabel(this, entity, text, x, y, z, maxDistance);
 * - Lunar's RendererLivingEntity.impl$drawLabel(EntityLivingBase, TextComponent,
 *   double x, double y, double z, boolean) -> NametagHook.onLunarLabel(this, entity, component, x, y, z).
 *
 * Leaves a class untouched when the method is not found or already hooked.
 */
public final class NametagTransformer implements ClassTransformer {
    private static final String HOOK = "net/ovson/api/hook/NametagHook";

    /** OneClient: a name the game runs with, published by OVson as a system property; null elsewhere. */
    private static String mc(String key) {
        try {
            return System.getProperty("ovson.mc." + key);
        } catch (Throwable t) {
            return null;
        }
    }

    private static boolean isRenderClass(String name) {
        return name.equals("net.minecraft.client.renderer.entity.Render") || name.equals("biv")
                || name.equals(mc("C.net.minecraft.client.renderer.entity.Render"));
    }

    private static boolean isLunarClass(String name) {
        return name.equals("net.minecraft.client.renderer.entity.RendererLivingEntity");
    }

    /** (Entity, String, double, double, double, int) -> void, instance method. */
    static boolean isRenderLivingLabel(MethodNode mn) {
        if ((mn.access & Opcodes.ACC_STATIC) != 0) return false;
        if (!mn.name.equals("renderLivingLabel") && !mn.name.equals("func_147906_a") && !mn.name.equals("a")
                && !mn.name.equals(mc("M.net.minecraft.client.renderer.entity.Render.renderLivingLabel"))) return false;
        Type[] args = Type.getArgumentTypes(mn.desc);
        return Type.getReturnType(mn.desc) == Type.VOID_TYPE && args.length == 6
                && args[0].getSort() == Type.OBJECT
                && args[1].getDescriptor().equals("Ljava/lang/String;")
                && args[2] == Type.DOUBLE_TYPE && args[3] == Type.DOUBLE_TYPE && args[4] == Type.DOUBLE_TYPE
                && args[5] == Type.INT_TYPE;
    }

    /** Lunar: (entity, ...adventure/text/TextComponent, double, double, double, boolean), instance, name mentions drawLabel. */
    static boolean isLunarDrawLabel(MethodNode mn) {
        if ((mn.access & Opcodes.ACC_STATIC) != 0 || !mn.name.contains("drawLabel")) return false;
        Type[] args = Type.getArgumentTypes(mn.desc);
        return args.length == 6 && args[0].getSort() == Type.OBJECT && args[1].getSort() == Type.OBJECT
                && args[1].getInternalName().endsWith("/adventure/text/TextComponent")
                && args[2] == Type.DOUBLE_TYPE && args[3] == Type.DOUBLE_TYPE && args[4] == Type.DOUBLE_TYPE
                && args[5] == Type.BOOLEAN_TYPE;
    }

    @Override
    public byte[] transform(String className, byte[] classBytes) {
        String name = className.replace('/', '.');
        boolean render = isRenderClass(name), lunar = isLunarClass(name);
        if (!render && !lunar) return null;
        try {
            ClassReader cr = new ClassReader(classBytes);
            ClassNode cn = new ClassNode();
            cr.accept(cn, 0);
            boolean done = false;
            for (MethodNode mn : cn.methods) {
                boolean vanillaHit = render && isRenderLivingLabel(mn);
                boolean lunarHit = lunar && isLunarDrawLabel(mn);
                if (!vanillaHit && !lunarHit) continue;
                if (alreadyHooked(mn)) return null;
                // parameters only (live at the head): 0 this, 1 entity, 2 text, 3/5/7 x y z, 9 int/boolean
                InsnList call = new InsnList();
                call.add(new VarInsnNode(Opcodes.ALOAD, 0));
                call.add(new VarInsnNode(Opcodes.ALOAD, 1));
                call.add(new VarInsnNode(Opcodes.ALOAD, 2));
                call.add(new VarInsnNode(Opcodes.DLOAD, 3));
                call.add(new VarInsnNode(Opcodes.DLOAD, 5));
                call.add(new VarInsnNode(Opcodes.DLOAD, 7));
                if (vanillaHit) {
                    call.add(new VarInsnNode(Opcodes.ILOAD, 9));
                    call.add(new MethodInsnNode(Opcodes.INVOKESTATIC, HOOK, "onLabel",
                            "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/String;DDDI)V", false));
                } else {
                    call.add(new MethodInsnNode(Opcodes.INVOKESTATIC, HOOK, "onLunarLabel",
                            "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;DDD)V", false));
                }
                mn.instructions.insertBefore(mn.instructions.getFirst(), call);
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
}
