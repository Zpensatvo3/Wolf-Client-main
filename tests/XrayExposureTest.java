package net.minecraft;

import java.lang.invoke.MethodHandles;
import java.util.Arrays;
import java.util.Set;
import java.util.jar.JarFile;
import net.onestep.visual.XrayBridge;
import net.onestep.visual.XrayTransformer;
import org.objectweb.asm.*;
import org.objectweb.asm.tree.*;

// Run with -ea, assets/xray and ASM on the classpath, without loading Minecraft.
class class_2248 {}
class class_4970$class_4971 {
    class_2248 block;
    boolean air;
    public class_2248 method_26204() { return block; }
    public boolean method_26215() { return air; }
}
class class_2680 extends class_4970$class_4971 {
    class_2680(class_2248 b, boolean a) { block = b; air = a; }
}
enum class_2350 { field_11033, field_11036, field_11043, field_11035, field_11039, field_11034 }
class class_2338 {
    int index;
    class_2338(int i) { index = i; }
    public class_2338 method_10093(class_2350 side) { return new class_2338(side.ordinal()); }
}
interface class_1922 { class_2680 method_8320(class_2338 pos); }
interface class_1920 extends class_1922 {}
class class_1087 {}
class class_4587 {}
class class_4588 {}

public class XrayExposureTest implements Opcodes {
    static int faces;
    static class_1920 level;
    static void draw(boolean cull) { faces = cull ? 1 : 6; }

    static void set(String name, Object value) throws Exception {
        var field = XrayBridge.class.getDeclaredField(name);
        field.setAccessible(true);
        field.set(null, value);
    }

    // Keep the actual injected instructions and substitute only the game's draw call.
    static void check(String jar, boolean sodium) throws Throwable {
        String path = sodium ? "net/caffeinemc/mods/sodium/client/render/chunk/compile/pipeline/BlockRenderer"
                             : "net/minecraft/class_776";
        byte[] original;
        try (var file = new JarFile(jar)) {
            original = file.getInputStream(file.getJarEntry(path + ".class")).readAllBytes();
        }
        byte[] result = XrayTransformer.transform(original, 12111);
        assert !Arrays.equals(result, original);
        assert Arrays.equals(result, XrayTransformer.transform(result, 12111));
        ClassNode node = new ClassNode();
        new ClassReader(result).accept(node, 0);
        var method = node.methods.stream().filter(m -> m.name.equals(sodium ? "renderModel" : "method_3355"))
            .findFirst().orElseThrow();
        InsnList body = method.instructions;
        var entry = ((JumpInsnNode)body.getFirst().getNext()).label;
        String test = "net/minecraft/XrayExposureTest";
        InsnList stub = new InsnList();
        if (sodium) {
            for (var insn : body.toArray()) {
                if (insn instanceof FieldInsnNode f && f.name.equals("level")) {
                    body.remove(f.getPrevious());
                    body.set(f, new FieldInsnNode(GETSTATIC, test, "level", f.desc));
                }
                if (insn instanceof MethodInsnNode call && call.name.equals("prepareCulling")) {
                    stub.add(new InsnNode(ICONST_1));
                    var start = call.getPrevious().getPrevious().getPrevious().getPrevious();
                    for (var i = start; i != call; i = i.getNext()) stub.add(i.clone(null));
                    break;
                }
            }
        } else stub.add(new VarInsnNode(ILOAD, 6));
        var frame = entry.getNext();
        while (frame instanceof LineNumberNode) frame = frame.getNext();
        assert frame instanceof FrameNode;
        while (body.getLast() != frame) body.remove(body.getLast());
        body.add(stub);
        body.add(new MethodInsnNode(INVOKESTATIC, test, "draw", "(Z)V", false));
        body.add(new InsnNode(RETURN));
        ClassWriter writer = new ClassWriter(ClassWriter.COMPUTE_MAXS);
        writer.visit(V17, ACC_PUBLIC, "net/minecraft/Fixture", null, "java/lang/Object", null);
        String desc = "(Ljava/lang/Object;" + method.desc.substring(1);
        var mv = writer.visitMethod(ACC_STATIC | ACC_PUBLIC, "draw", desc, null, null);
        mv.visitCode();
        body.accept(mv);
        mv.visitMaxs(0, 0);
        mv.visitEnd();
        writer.visitEnd();
        var draw = MethodHandles.lookup().defineHiddenClass(writer.toByteArray(), true)
            .lookupClass().getDeclaredMethods()[0];
        var ore = new class_2680(new class_2248(), false);
        var stone = new class_2680(new class_2248(), false);
        var air = new class_2680(new class_2248(), true);
        var fluid = new class_2680(new class_2248(), false);
        var neighbors = new class_2680[6];
        level = pos -> neighbors[pos.index];
        set("visibleBlocks", Set.of(ore.block));
        set("fluidBlocks", Set.of(fluid.block));
        var pos = new class_2338(0);
        Object[] args = sodium ? new Object[]{null, null, ore, pos, pos}
                               : new Object[]{null, ore, pos, level, null, null, true, null};
        XrayBridge.exposedOnly = true;
        for (int i = 0; i < 6; ++i) {
            Arrays.fill(neighbors, stone);
            faces = 0;
            draw.invoke(null, args);
            assert faces == 0;
            neighbors[i] = air;
            draw.invoke(null, args);
            assert faces == 6;
            neighbors[i] = fluid;
            for (boolean enabled : new boolean[]{false, true}) {
                set("showFluidsEnabled", enabled);
                faces = 0;
                draw.invoke(null, args);
                assert faces == (enabled ? 6 : 0);
            }
        }
        args[sodium ? 2 : 1] = stone;
        faces = 0;
        draw.invoke(null, args);
        assert faces == 0;
        XrayBridge.exposedOnly = false;
        draw.invoke(null, args);
        assert faces == 1;
        System.out.println("PASS " + jar);
    }

    public static void main(String[] args) throws Throwable {
        if (!XrayExposureTest.class.desiredAssertionStatus() || args.length < 2)
            throw new IllegalArgumentException("Use -ea and provide client-intermediary.jar followed by Sodium jars");
        for (int i = 0; i < args.length; ++i) check(args[i], i != 0);
    }
}
