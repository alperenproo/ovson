package net.ovson.api.hooks;

import net.ovson.api.internal.Mc;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.MethodVisitor;
import org.objectweb.asm.Opcodes;
import org.objectweb.asm.Type;

import java.lang.reflect.Method;
import java.util.function.ObjIntConsumer;

/**
 * Makes the GuiScreen behind a {@link net.ovson.api.ui.Screen}: a subclass
 * written at runtime with the names this client uses, defined next to
 * Minecraft's own classes. Every call goes to a JDK interface, because that
 * class cannot see the API and stays in the game after uninject. Internal.
 */
public final class ScreenFactory implements Opcodes {
    private ScreenFactory() {}

    /** The calls, in the order of their codes. Never change or reorder them. */
    public static final int DRAW = 0, KEY = 1, CLICK = 2, RELEASE = 3, DRAG = 4, TICK = 5, CLOSED = 6, WHEEL = 7;

    private static final String NAME = "net/ovson/api/hook/PluginScreen";
    private static final String GUI = "net.minecraft.client.gui.GuiScreen";
    private static final String HANDLER = "Ljava/util/function/ObjIntConsumer;";
    private static final String[][] METHODS = {
            {"drawScreen", "(IIF)V"},
            {"keyTyped", "(CI)V"},
            {"mouseClicked", "(III)V"},
            {"mouseReleased", "(III)V"},
            {"mouseClickMove", "(IIIJ)V"},
            {"updateScreen", "()V"},
            {"onGuiClosed", "()V"},
            {"handleMouseInput", "()V"},  // also calls the original, which makes the calls above
    };

    private static Class<?> type;

    /** A GuiScreen that hands its calls to {@code handler} as (arguments, code); null when that is not possible. */
    public static synchronized Object create(ObjIntConsumer<Object[]> handler) {
        try {
            if (type == null) type = define();
            return type.getConstructor(ObjIntConsumer.class).newInstance(handler);
        } catch (Throwable t) {
            Mc.debug("plugin screen could not be made: " + (t.getCause() != null ? t.getCause() : t));
            return null;
        }
    }

    private static Class<?> define() throws Exception {
        Class<?> gui = Mc.cls(GUI);
        if (gui == null) throw new ClassNotFoundException(GUI);
        HookNatives.define(gui, NAME, generate(gui));  // false: an earlier injection made the same class
        return Class.forName(NAME.replace('/', '.'), true, gui.getClassLoader());
    }

    private static byte[] generate(Class<?> gui) throws Exception {
        String parent = Type.getInternalName(gui);
        ClassWriter cw = new ClassWriter(ClassWriter.COMPUTE_MAXS);
        cw.visit(V1_6, ACC_PUBLIC | ACC_FINAL | ACC_SUPER, NAME, null, parent, null);
        cw.visitField(ACC_PRIVATE | ACC_FINAL, "handler", HANDLER, null, null).visitEnd();

        MethodVisitor m = cw.visitMethod(ACC_PUBLIC, "<init>", "(" + HANDLER + ")V", null, null);
        m.visitCode();
        m.visitVarInsn(ALOAD, 0);
        m.visitMethodInsn(INVOKESPECIAL, parent, "<init>", "()V", false);
        m.visitVarInsn(ALOAD, 0);
        m.visitVarInsn(ALOAD, 1);
        m.visitFieldInsn(PUTFIELD, NAME, "handler", HANDLER);
        m.visitInsn(RETURN);
        m.visitMaxs(0, 0);
        m.visitEnd();

        for (int code = 0; code < METHODS.length; code++) {
            Method original = find(METHODS[code][0], METHODS[code][1]);
            Type[] args = Type.getArgumentTypes(original);
            m = cw.visitMethod(ACC_PUBLIC, original.getName(), Type.getMethodDescriptor(original), null, null);
            m.visitCode();
            if (code == WHEEL) {
                m.visitVarInsn(ALOAD, 0);
                m.visitMethodInsn(INVOKESPECIAL, parent, original.getName(), Type.getMethodDescriptor(original), false);
            }
            m.visitVarInsn(ALOAD, 0);
            m.visitFieldInsn(GETFIELD, NAME, "handler", HANDLER);
            m.visitIntInsn(BIPUSH, args.length);
            m.visitTypeInsn(ANEWARRAY, "java/lang/Object");
            int slot = 1;
            for (int i = 0; i < args.length; i++) {
                m.visitInsn(DUP);
                m.visitIntInsn(BIPUSH, i);
                m.visitVarInsn(args[i].getOpcode(ILOAD), slot);
                slot += args[i].getSize();
                String box = args[i] == Type.INT_TYPE ? "java/lang/Integer" : args[i] == Type.FLOAT_TYPE ? "java/lang/Float"
                        : args[i] == Type.LONG_TYPE ? "java/lang/Long" : "java/lang/Character";
                m.visitMethodInsn(INVOKESTATIC, box, "valueOf", "(" + args[i].getDescriptor() + ")L" + box + ";", false);
                m.visitInsn(AASTORE);
            }
            m.visitIntInsn(BIPUSH, code);
            m.visitMethodInsn(INVOKEINTERFACE, "java/util/function/ObjIntConsumer", "accept", "(Ljava/lang/Object;I)V", true);
            m.visitInsn(RETURN);
            m.visitMaxs(0, 0);
            m.visitEnd();
        }

        m = cw.visitMethod(ACC_PUBLIC, find("doesGuiPauseGame", "()Z").getName(), "()Z", null, null);
        m.visitCode();
        m.visitInsn(ICONST_0);
        m.visitInsn(IRETURN);
        m.visitMaxs(0, 0);
        m.visitEnd();
        cw.visitEnd();
        return cw.toByteArray();
    }

    private static Method find(String name, String desc) throws NoSuchMethodException {
        Method m = Mc.method(GUI, name, desc);
        if (m == null) throw new NoSuchMethodException("GuiScreen." + name + desc);
        return m;
    }
}
