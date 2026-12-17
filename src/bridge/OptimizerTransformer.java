package net.onestep.visual;

import org.objectweb.asm.*;
import org.objectweb.asm.tree.*;

/** Bytecode hooks for InGameOverlayRenderer (fire, water, mini totem) and GameRenderer (hurt cam). */
public final class OptimizerTransformer {
    private static boolean prependBooleanGuard(MethodNode method, String bridgeMethod) {
        for (AbstractInsnNode insn : method.instructions) {
            if (insn instanceof MethodInsnNode call && call.owner.equals("net/onestep/visual/OptimizerBridge"))
                return false;
        }
        InsnList guard = new InsnList();
        LabelNode continueLabel = new LabelNode();
        guard.add(new MethodInsnNode(Opcodes.INVOKESTATIC, "net/onestep/visual/OptimizerBridge", bridgeMethod, "()Z", false));
        guard.add(new JumpInsnNode(Opcodes.IFEQ, continueLabel));
        guard.add(new InsnNode(Opcodes.RETURN));
        guard.add(continueLabel);
        guard.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
        method.instructions.insert(guard);
        return true;
    }

    public static byte[] transform(byte[] original, int target) {
        boolean named = target >= 26100;
        String overlayClass = named ? "net/minecraft/client/renderer/ScreenEffectRenderer" : "net/minecraft/class_4603";
        String gameRendererClass = named ? "net/minecraft/client/renderer/GameRenderer" : "net/minecraft/class_757";
        String pose = named ? "com/mojang/blaze3d/vertex/PoseStack" : "net/minecraft/class_4587";

        ClassReader reader = new ClassReader(original);
        ClassNode node = new ClassNode();
        reader.accept(node, 0);

        boolean modified = false;
        if (node.name.equals(overlayClass)) {
            for (MethodNode method : node.methods) {
                if (method.name.equals(named ? "renderFire" : "method_23070") && method.desc.endsWith(")V")) {
                    modified |= prependBooleanGuard(method, "hideFire");
                } else if (method.name.equals(named ? "renderWater" : "method_23069") && method.desc.endsWith(")V")) {
                    modified |= prependBooleanGuard(method, "hideWater");
                } else if (method.name.equals(named ? "renderFloatingItem" : "method_70939") && method.desc.endsWith(")V")) {
                    for (AbstractInsnNode insn : method.instructions.toArray()) {
                        if (insn instanceof MethodInsnNode call
                            && call.owner.equals(pose)
                            && call.name.equals(named ? "scale" : "method_22905")
                            && call.desc.equals("(FFF)V")) {
                            InsnList code = new InsnList();
                            code.add(new VarInsnNode(Opcodes.ALOAD, 1));
                            code.add(new MethodInsnNode(Opcodes.INVOKESTATIC, "net/onestep/visual/OptimizerBridge",
                                "transformTotem", "(Ljava/lang/Object;)V", false));
                            method.instructions.insert(call, code);
                            modified = true;
                            break;
                        }
                    }
                }
            }
        } else if (node.name.equals(gameRendererClass)) {
            for (MethodNode method : node.methods) {
                if (method.name.equals(named ? "bobHurt" : "method_3198") && method.desc.endsWith(")V")) {
                    modified |= prependBooleanGuard(method, "hideHurtCam");
                }
            }
        }

        if (!modified) return original;
        ClassWriter writer = new ClassWriter(reader, ClassWriter.COMPUTE_MAXS);
        node.accept(writer);
        return writer.toByteArray();
    }
}
