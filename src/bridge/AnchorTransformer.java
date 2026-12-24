package net.onestep.hybrid;

import org.objectweb.asm.*;
import org.objectweb.asm.tree.*;

/** Exact client tick/item-use HEAD hooks, matching Argon's two event entry points. */
public final class AnchorTransformer {
    /** Generate the local, non-clickable inventory screen used by Auto Totem.
     * Reflect the mapped virtual method descriptors so both mouse API generations work.
     */
    public static byte[] inventoryScreen(Class<?> inventory,Class<?> player,String slotClick,String mouseClick) throws ReflectiveOperationException {
        inventory.getConstructor(player);
        String parent=Type.getInternalName(inventory), owner="net/onestep/hybrid/TotemScreen";
        ClassWriter writer=new ClassWriter(ClassWriter.COMPUTE_MAXS);
        writer.visit(Opcodes.V17,Opcodes.ACC_PUBLIC|Opcodes.ACC_FINAL,owner,null,parent,null);
        String ctor=Type.getMethodDescriptor(Type.VOID_TYPE,Type.getType(player));
        MethodVisitor init=writer.visitMethod(Opcodes.ACC_PUBLIC,"<init>",ctor,null,null);
        init.visitCode(); init.visitVarInsn(Opcodes.ALOAD,0); init.visitVarInsn(Opcodes.ALOAD,1);
        init.visitMethodInsn(Opcodes.INVOKESPECIAL,parent,"<init>",ctor,false);
        init.visitInsn(Opcodes.RETURN); init.visitMaxs(0,0); init.visitEnd();
        java.util.Set<String> overridden=new java.util.HashSet<>(); boolean slot=false, mouse=false;
        for(Class<?> type=inventory;type!=null;type=type.getSuperclass()) for(java.lang.reflect.Method m:type.getDeclaredMethods()) {
            boolean isSlot=m.getName().equals(slotClick), isMouse=m.getName().equals(mouseClick);
            if (!isSlot && !isMouse) continue;
            int access=m.getModifiers();
            if(java.lang.reflect.Modifier.isStatic(access) || java.lang.reflect.Modifier.isPrivate(access) ||
                java.lang.reflect.Modifier.isFinal(access) ||
                (!java.lang.reflect.Modifier.isPublic(access) && !java.lang.reflect.Modifier.isProtected(access))) continue;
            if ((isSlot && m.getReturnType()!=void.class) || (isMouse && m.getReturnType()!=boolean.class))
                throw new IllegalArgumentException("Unexpected inventory mouse signature");
            String desc=Type.getMethodDescriptor(m);
            if(!overridden.add(m.getName()+desc)) continue;
            MethodVisitor method=writer.visitMethod(Opcodes.ACC_PUBLIC,m.getName(),desc,null,null);
            method.visitCode(); if(isMouse) method.visitInsn(Opcodes.ICONST_0);
            method.visitInsn(isMouse ? Opcodes.IRETURN : Opcodes.RETURN); method.visitMaxs(0,0); method.visitEnd();
            slot|=isSlot; mouse|=isMouse;
        }
        if(!slot || !mouse) throw new NoSuchMethodException("Inventory mouse callbacks");
        writer.visitEnd(); return writer.toByteArray();
    }

    public static byte[] transform(byte[] original, int target) {
        if (target != 12101 && target != 12104 && target != 12108 && target != 12111 &&
            target != 26100 && target != 26101 && target != 26102) throw new IllegalArgumentException("Anchor target");
        boolean named = target >= 26100;
        String owner = named ? "net/minecraft/client/Minecraft" : "net/minecraft/class_310";
        String tick = named ? "tick" : "method_1574", use = named ? "startUseItem" : "method_1583";
        ClassReader reader = new ClassReader(original); ClassNode node = new ClassNode(); reader.accept(node, 0);
        String events = "net/onestep/hybrid/AnchorEvents";
        if (target==12111 && node.name.equals("net/minecraft/class_746")) {
            // ClientPlayerEntity.pick and its vanilla fallback both take the view entity.
            // Filter before intersecting hitboxes, not after a self hit has hidden a nearer entity.
            int paths=0;
            for (var m:node.methods) {
                int view;
                if (m.name.equals("method_76762") && m.desc.equals("(FLnet/minecraft/class_1297;)Lnet/minecraft/class_239;")) view=2;
                else if (m.name.equals("method_76763") && m.desc.equals("(Lnet/minecraft/class_1297;DDF)Lnet/minecraft/class_239;")) view=0;
                else continue;
                int matches=0;
                for (var i:m.instructions.toArray()) {
                    if (!(i instanceof FieldInsnNode field) || field.getOpcode()!=Opcodes.GETSTATIC
                            || !field.owner.equals("net/minecraft/class_1301") || !field.name.equals("field_52443")
                            || !field.desc.equals("Ljava/util/function/Predicate;")) continue;
                    var filter=new InsnList();
                    filter.add(new VarInsnNode(Opcodes.ALOAD,view));
                    filter.add(new MethodInsnNode(Opcodes.INVOKESTATIC,events,"freecamPick",
                        "(Ljava/util/function/Predicate;Ljava/lang/Object;)Ljava/util/function/Predicate;",false));
                    m.instructions.insert(i,filter);
                    matches++;
                }
                if (matches!=1) throw new IllegalArgumentException("Ambiguous Freecam pick predicate");
                paths++;
            }
            if (paths!=2) throw new IllegalArgumentException("Missing Freecam pick path");
            var output=new ClassWriter(reader,ClassWriter.COMPUTE_MAXS);
            node.accept(output);
            return output.toByteArray();
        }
        if (target==12111 && node.name.equals("net/minecraft/class_8673")) {
            int count=0;
            for (var m:node.methods) {
                if (!m.name.equals("method_52787") || !m.desc.equals("(Lnet/minecraft/class_2596;)V")) continue;
                var head=new InsnList();
                var proceed=new LabelNode();
                head.add(new VarInsnNode(Opcodes.ALOAD,1));
                head.add(new MethodInsnNode(Opcodes.INVOKESTATIC,events,"combatAction","(Ljava/lang/Object;)Z",false));
                head.add(new JumpInsnNode(Opcodes.IFEQ,proceed));
                head.add(new InsnNode(Opcodes.RETURN));
                head.add(proceed);
                head.add(new FrameNode(Opcodes.F_SAME,0,null,0,null));
                m.instructions.insert(head);
                ++count;
            }
            if (count!=1) throw new IllegalArgumentException("Missing combat action event");
            var output=new ClassWriter(reader,ClassWriter.COMPUTE_MAXS);
            node.accept(output);
            return output.toByteArray();
        }
        if (target == 12111 && node.name.equals("net/minecraft/class_897")) {
            int exits=0;
            for (MethodNode m:node.methods) {
                if (!m.name.equals("method_62354") || !m.desc.equals("(Lnet/minecraft/class_1297;Lnet/minecraft/class_10017;F)V")) continue;
                for (var i:m.instructions.toArray()) if (i.getOpcode()==Opcodes.RETURN) {
                    var notify=new InsnList();
                    notify.add(new VarInsnNode(Opcodes.ALOAD,1));
                    notify.add(new VarInsnNode(Opcodes.ALOAD,2));
                    notify.add(new MethodInsnNode(Opcodes.INVOKESTATIC,events,"renderState","(Ljava/lang/Object;Ljava/lang/Object;)V",false));
                    m.instructions.insertBefore(i,notify);
                    ++exits;
                }
            }
            if (exits!=1) throw new IllegalArgumentException("Missing entity render state event");
            var output=new ClassWriter(reader,ClassWriter.COMPUTE_MAXS);
            node.accept(output);
            return output.toByteArray();
        }
        if (target == 12111 && node.name.equals("net/minecraft/class_634")) {
            // The vanilla handler has already validated thread and applied the velocity.
            int exits = 0;
            for (MethodNode m : node.methods) {
                if (!m.name.equals("method_11132") || !m.desc.equals("(Lnet/minecraft/class_2743;)V")) continue;
                for (AbstractInsnNode i : m.instructions.toArray()) if (i instanceof MethodInsnNode call
                        && call.owner.equals("net/minecraft/class_1297") && call.name.equals("method_5750")
                        && call.desc.equals("(Lnet/minecraft/class_243;)V")) {
                    InsnList notify = new InsnList();
                    notify.add(new VarInsnNode(Opcodes.ALOAD, 1));
                    notify.add(new MethodInsnNode(Opcodes.INVOKESTATIC, events, "velocity", "(Ljava/lang/Object;)V", false));
                    m.instructions.insert(i, notify);
                    ++exits;
                }
            }
            if (exits != 1) throw new IllegalArgumentException("Missing velocity event");
            ClassWriter output = new ClassWriter(reader, ClassWriter.COMPUTE_MAXS);
            node.accept(output);
            return output.toByteArray();
        }
        if (!node.name.equals(owner)) throw new IllegalArgumentException("Anchor client owner");
        int ticks = 0, uses = 0;
        for (MethodNode method : node.methods) {
            if (target==12111 && method.desc.equals("(Z)V") && (method.access & Opcodes.ACC_STATIC)==0) {
                for (var i:method.instructions.toArray()) {
                    if (!(i instanceof MethodInsnNode call) || !call.owner.equals("net/minecraft/class_757")
                        || !call.name.equals("method_3192") || !call.desc.equals("(Lnet/minecraft/class_9779;Z)V")) continue;
                    var notify=new InsnList();
                    notify.add(new VarInsnNode(Opcodes.ALOAD,0));
                    notify.add(new MethodInsnNode(Opcodes.INVOKESTATIC,events,"preRender","(Ljava/lang/Object;)V",false));
                    method.instructions.insertBefore(i,notify);
                }
            }
            if (target == 12111 && method.name.equals("method_1536") && method.desc.equals("()Z")) {
                InsnList head = new InsnList();
                head.add(new VarInsnNode(Opcodes.ALOAD, 0));
                head.add(new MethodInsnNode(Opcodes.INVOKESTATIC, events, "beforeAttack", "(Ljava/lang/Object;)Z", false));
                LabelNode proceed = new LabelNode();
                head.add(new JumpInsnNode(Opcodes.IFEQ, proceed));
                head.add(new InsnNode(Opcodes.ICONST_0));
                head.add(new InsnNode(Opcodes.IRETURN));
                head.add(proceed);
                head.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                method.instructions.insert(head);
                for (AbstractInsnNode insn : method.instructions.toArray()) {
                    if (!(insn instanceof MethodInsnNode call) || !call.owner.equals("net/minecraft/class_636")
                        || !call.name.equals("method_2918")) continue;
                    InsnList tail = new InsnList();
                    tail.add(new VarInsnNode(Opcodes.ALOAD, 0));
                    tail.add(new MethodInsnNode(Opcodes.INVOKESTATIC, events, "afterAttack", "(Ljava/lang/Object;)V", false));
                    method.instructions.insert(call, tail);
                }
            }
            if (!method.desc.equals("()V") || (!method.name.equals(tick) && !method.name.equals(use))) continue;
            if ((method.access & (Opcodes.ACC_STATIC | Opcodes.ACC_NATIVE | Opcodes.ACC_ABSTRACT)) != 0)
                throw new IllegalArgumentException("Anchor client entry access");
            for (AbstractInsnNode insn : method.instructions)
                if (insn instanceof MethodInsnNode call && call.owner.equals("net/onestep/hybrid/AnchorEvents"))
                    throw new IllegalArgumentException("Anchor entry already hooked");
            InsnList prefix = new InsnList(); prefix.add(new VarInsnNode(Opcodes.ALOAD, 0));
            if (method.name.equals(tick)) {
                prefix.add(new MethodInsnNode(Opcodes.INVOKESTATIC,"net/onestep/hybrid/AnchorEvents","onTick","(Ljava/lang/Object;)V",false));
                ++ticks;
            } else {
                prefix.add(new MethodInsnNode(Opcodes.INVOKESTATIC,"net/onestep/hybrid/AnchorEvents","beforeUse","(Ljava/lang/Object;)Z",false));
                LabelNode proceed = new LabelNode(); prefix.add(new JumpInsnNode(Opcodes.IFEQ,proceed));
                prefix.add(new InsnNode(Opcodes.RETURN)); prefix.add(proceed);
                prefix.add(new FrameNode(Opcodes.F_SAME,0,null,0,null)); ++uses;
            }
            method.instructions.insert(prefix);
        }
        if (ticks != 1 || uses != 1) throw new IllegalArgumentException("Anchor client entry count");
        ClassWriter writer = new ClassWriter(reader,ClassWriter.COMPUTE_MAXS); node.accept(writer); return writer.toByteArray();
    }
}
