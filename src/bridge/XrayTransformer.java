package net.onestep.visual;

import org.objectweb.asm.*;
import org.objectweb.asm.tree.*;

/**
 * Bytecode hooks for full-distance, full-face X-Ray across Vanilla & Sodium 0.5-0.8+:
 * - MinecraftClient.isAmbientOcclusionEnabled (disables Smooth Lighting AO shadows on buried ores)
 * - Block.shouldDrawSide (3-arg, 5-arg and method_9607)
 * - AbstractBlockState.getRenderType, isSideInvisible, getAmbientOcclusionLightLevel, getLuminance (all blocks=15)
 * - ChunkOcclusionDataBuilder.markClosed & ChunkOcclusionData.isVisibleThrough
 * - WorldRenderer.getLightmapCoordinates (0x00F000F0 full light)
 * - Sodium AbstractBlockRenderContext.isFaceCulled (Sodium 0.6/0.7/0.8+)
 * - Sodium BlockOcclusionCache.shouldDrawSide & OcclusionCuller.findVisible
 */
public final class XrayTransformer {
    private static final String BRIDGE = "net/onestep/visual/XrayBridge";

    private static boolean alreadyHooked(MethodNode method) {
        for (AbstractInsnNode insn : method.instructions) {
            if (insn instanceof FieldInsnNode field && field.owner.equals(BRIDGE)) return true;
            if (insn instanceof MethodInsnNode call && call.owner.equals(BRIDGE)) return true;
        }
        return false;
    }

    // Decide once per terrain model, before the renderer starts emitting individual faces.
    // Use the chunk worker's own world view, including the border of adjacent sections.
    private static boolean filterTerrainModel(ClassNode node, MethodNode method, boolean sodium) {
        if (alreadyHooked(method) || (method.access & (Opcodes.ACC_STATIC | Opcodes.ACC_ABSTRACT)) != 0)
            return false;
        String state = "Lnet/minecraft/class_2680;";
        String pos = "Lnet/minecraft/class_2338;";
        String level = "Lnet/minecraft/class_1920;";
        MethodInsnNode prepare = null;
        if (sodium) {
            if (!method.name.equals("renderModel") ||
                !method.desc.equals("(Lnet/minecraft/class_1087;" + state + pos + pos + ")V")) return false;
            boolean hasLevel = false;
            for (AbstractInsnNode insn : method.instructions) {
                if (insn instanceof FieldInsnNode f && f.getOpcode() == Opcodes.GETFIELD &&
                    f.name.equals("level") && f.desc.equals(level)) hasLevel = true;
                if (insn instanceof MethodInsnNode call && call.name.equals("prepareCulling") &&
                    call.desc.equals("(Z)V") && call.getOpcode() == Opcodes.INVOKEVIRTUAL) prepare = call;
            }
            if (!hasLevel || prepare == null) return false;
        } else if (!method.name.equals("method_3355") || !method.desc.equals("(" + state + pos + level +
            "Lnet/minecraft/class_4587;Lnet/minecraft/class_4588;ZLjava/util/List;)V")) return false;

        InsnList code = new InsnList();
        LabelNode original = new LabelNode(), hidden = new LabelNode();
        LabelNode visible = sodium ? original : new LabelNode();
        code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "exposedOnly", "Z"));
        code.add(new JumpInsnNode(Opcodes.IFEQ, original));
        code.add(new VarInsnNode(Opcodes.ALOAD, sodium ? 2 : 1));
        String base = "net/minecraft/class_4970$class_4971";
        String block = "()Lnet/minecraft/class_2248;";
        code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, base, "method_26204", block, false));
        code.add(new MethodInsnNode(Opcodes.INVOKESTATIC, BRIDGE, "isBlockVisible", "(Ljava/lang/Object;)Z", false));
        code.add(new JumpInsnNode(Opcodes.IFEQ, hidden));
        String dir = "Lnet/minecraft/class_2350;";
        for (String side : new String[]{"field_11033", "field_11036", "field_11043",
                                       "field_11035", "field_11039", "field_11034"}) {
            code.add(new VarInsnNode(Opcodes.ALOAD, sodium ? 0 : 3));
            if (sodium) code.add(new FieldInsnNode(Opcodes.GETFIELD, node.name, "level", level));
            code.add(new VarInsnNode(Opcodes.ALOAD, sodium ? 3 : 2));
            code.add(new FieldInsnNode(Opcodes.GETSTATIC, "net/minecraft/class_2350", side, dir));
            code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, "net/minecraft/class_2338",
                "method_10093", "(" + dir + ")" + pos, false));
            code.add(new MethodInsnNode(Opcodes.INVOKEINTERFACE, "net/minecraft/class_1922",
                "method_8320", "(" + pos + ")" + state, true));
            code.add(new InsnNode(Opcodes.DUP));
            code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, base, "method_26204", block, false));
            code.add(new InsnNode(Opcodes.SWAP));
            code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, base, "method_26215", "()Z", false));
            code.add(new MethodInsnNode(Opcodes.INVOKESTATIC, BRIDGE, "isOpenNeighbor", "(Ljava/lang/Object;Z)Z", false));
            code.add(new JumpInsnNode(Opcodes.IFNE, visible));
        }
        code.add(hidden);
        code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
        code.add(new InsnNode(Opcodes.RETURN));
        if (sodium) {
            // Keep the original flag when inactive. Mask it off for exposed models.
            InsnList mask = new InsnList();
            mask.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "exposedOnly", "Z"));
            mask.add(new InsnNode(Opcodes.ICONST_1));
            mask.add(new InsnNode(Opcodes.IXOR));
            mask.add(new InsnNode(Opcodes.IAND));
            method.instructions.insertBefore(prepare, mask);
        } else {
            code.add(visible);
            code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
            code.add(new InsnNode(Opcodes.ICONST_0));
            code.add(new VarInsnNode(Opcodes.ISTORE, 6));
        }
        code.add(original);
        code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
        method.instructions.insert(code);
        XrayBridge.recordHook(sodium ? "SodiumExposure" : "TerrainExposure");
        return true;
    }

    public static byte[] transform(byte[] original, int target) {
        boolean named = target >= 26100;
        String clientClass = named ? "net/minecraft/client/Minecraft" : "net/minecraft/class_310";
        String blockClass = named ? "net/minecraft/world/level/block/Block" : "net/minecraft/class_2248";
        String stateClass = named
            ? "net/minecraft/world/level/block/state/BlockBehaviour$BlockStateBase"
            : "net/minecraft/class_4970$class_4971";
        String blockStateDesc = named ? "Lnet/minecraft/world/level/block/state/BlockState;" : "Lnet/minecraft/class_2680;";
        String dirDesc = named ? "Lnet/minecraft/core/Direction;" : "Lnet/minecraft/class_2350;";
        String blockViewDesc = named ? "Lnet/minecraft/world/level/BlockGetter;" : "Lnet/minecraft/class_1922;";
        String renderViewDesc = named ? "Lnet/minecraft/world/level/BlockAndTintGetter;" : "Lnet/minecraft/class_1920;";
        String posDesc = named ? "Lnet/minecraft/core/BlockPos;" : "Lnet/minecraft/class_2338;";
        String renderShapeClass = named ? "net/minecraft/world/level/block/RenderShape" : "net/minecraft/class_2464";
        String occlusionBuilderClass = named ? "net/minecraft/client/renderer/chunk/VisGraph" : "net/minecraft/class_852";
        String occlusionDataClass = named ? "net/minecraft/client/renderer/chunk/VisibilitySet" : "net/minecraft/class_854";
        String worldRendererClass = named ? "net/minecraft/client/renderer/LevelRenderer" : "net/minecraft/class_761";

        String getBlockMethod = named ? "getBlock" : "method_26204";
        String getBlockDesc = named
            ? "()Lnet/minecraft/world/level/block/Block;"
            : "()Lnet/minecraft/class_2248;";
        String isAirMethod = named ? "isAir" : "method_26215";

        String shouldDraw3Desc = "(" + blockStateDesc + blockStateDesc + dirDesc + ")Z";
        String shouldDraw5Desc = "(" + blockStateDesc + blockViewDesc + posDesc + dirDesc + posDesc + ")Z";
        String isSideInvisibleDesc = "(" + blockStateDesc + dirDesc + ")Z";
        String aoDesc = "(" + blockViewDesc + posDesc + ")F";
        String markClosedDesc = "(" + posDesc + ")V";
        String visibleThroughDesc = "(" + dirDesc + dirDesc + ")Z";
        String lightmap2Desc = "(" + renderViewDesc + posDesc + ")I";
        String lightmap3Desc = "(" + renderViewDesc + blockStateDesc + posDesc + ")I";
        String faceCulledDesc = "(" + dirDesc + ")Z";

        ClassReader reader = new ClassReader(original);
        ClassNode node = new ClassNode();
        reader.accept(node, 0);

        boolean modified = false;

        boolean sodiumModel = node.name.equals("net/caffeinemc/mods/sodium/client/render/chunk/compile/pipeline/BlockRenderer");
        if (!named && (sodiumModel || node.name.equals("net/minecraft/class_776"))) {
            for (MethodNode method : node.methods) modified |= filterTerrainModel(node, method, sodiumModel);
        } else if (node.name.equals(clientClass)) {
            String aoEnabledName = named ? "useAmbientOcclusion" : "method_1588";
            for (MethodNode method : node.methods) {
                if ((method.access & Opcodes.ACC_STATIC) == 0) continue;
                if (!method.name.equals(aoEnabledName) || !method.desc.equals("()Z")) continue;
                if (alreadyHooked(method)) continue;
                InsnList code = new InsnList();
                LabelNode cont = new LabelNode();
                code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                code.add(new InsnNode(Opcodes.ICONST_0));
                code.add(new InsnNode(Opcodes.IRETURN));
                code.add(cont);
                code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                method.instructions.insert(code);
                XrayBridge.recordHook("FlatAO");
                modified = true;
            }
        } else if (node.name.equals(blockClass)) {
            // Match Block.shouldDrawSide by exact static descriptors + fallback method_9607.
            String shouldDrawName = named ? "shouldRenderFace" : "method_9607";
            for (MethodNode method : node.methods) {
                if ((method.access & Opcodes.ACC_STATIC) == 0) continue;
                if (alreadyHooked(method)) continue;

                if (method.desc.equals(shouldDraw3Desc)) {
                    InsnList code = new InsnList();
                    LabelNode cont = new LabelNode();
                    code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                    code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                    code.add(new VarInsnNode(Opcodes.ALOAD, 0));
                    code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, stateClass, getBlockMethod, getBlockDesc, false));
                    code.add(new VarInsnNode(Opcodes.ALOAD, 1));
                    code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, stateClass, getBlockMethod, getBlockDesc, false));
                    code.add(new VarInsnNode(Opcodes.ALOAD, 1));
                    code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, stateClass, isAirMethod, "()Z", false));
                    code.add(new MethodInsnNode(Opcodes.INVOKESTATIC, BRIDGE, "shouldDrawFace",
                        "(Ljava/lang/Object;Ljava/lang/Object;Z)Z", false));
                    code.add(new InsnNode(Opcodes.IRETURN));
                    code.add(cont);
                    code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                    method.instructions.insert(code);
                    XrayBridge.recordHook("BlockSide3");
                    modified = true;
                } else if (method.desc.equals(shouldDraw5Desc) ||
                    (method.name.equals(shouldDrawName) && method.desc.startsWith("(" + blockStateDesc) && method.desc.endsWith(")Z"))) {
                    InsnList code = new InsnList();
                    LabelNode cont = new LabelNode();
                    LabelNode hide = new LabelNode();
                    code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                    code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                    code.add(new VarInsnNode(Opcodes.ALOAD, 0));
                    code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, stateClass, getBlockMethod, getBlockDesc, false));
                    code.add(new MethodInsnNode(Opcodes.INVOKESTATIC, BRIDGE, "isBlockVisible", "(Ljava/lang/Object;)Z", false));
                    code.add(new JumpInsnNode(Opcodes.IFEQ, hide));
                    code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "exposedOnly", "Z"));
                    code.add(new JumpInsnNode(Opcodes.IFNE, cont));
                    code.add(new InsnNode(Opcodes.ICONST_1));
                    code.add(new InsnNode(Opcodes.IRETURN));
                    code.add(hide);
                    code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                    code.add(new InsnNode(Opcodes.ICONST_0));
                    code.add(new InsnNode(Opcodes.IRETURN));
                    code.add(cont);
                    code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                    method.instructions.insert(code);
                    XrayBridge.recordHook("BlockSide5");
                    modified = true;
                }
            }
        } else if (node.name.equals(stateClass)) {
            String renderTypeName = named ? "getRenderShape" : "method_26217";
            String renderTypeDesc = "()L" + renderShapeClass + ";";
            String luminanceName = named ? "getLightEmission" : "method_26213";
            for (MethodNode method : node.methods) {
                if ((method.access & (Opcodes.ACC_STATIC | Opcodes.ACC_ABSTRACT)) != 0) continue;
                if (alreadyHooked(method)) continue;

                if (method.name.equals(renderTypeName) && method.desc.equals(renderTypeDesc)) {
                    InsnList code = new InsnList();
                    LabelNode cont = new LabelNode();
                    code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                    code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                    code.add(new VarInsnNode(Opcodes.ALOAD, 0));
                    code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, stateClass, getBlockMethod, getBlockDesc, false));
                    code.add(new MethodInsnNode(Opcodes.INVOKESTATIC, BRIDGE, "isBlockVisible", "(Ljava/lang/Object;)Z", false));
                    code.add(new JumpInsnNode(Opcodes.IFNE, cont));
                    code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "invisibleRenderType", "Ljava/lang/Object;"));
                    code.add(new TypeInsnNode(Opcodes.CHECKCAST, renderShapeClass));
                    code.add(new InsnNode(Opcodes.ARETURN));
                    code.add(cont);
                    code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                    method.instructions.insert(code);
                    XrayBridge.recordHook("RenderType");
                    modified = true;
                } else if (method.desc.equals(isSideInvisibleDesc)) {
                    InsnList code = new InsnList();
                    LabelNode cont = new LabelNode();
                    code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                    code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                    code.add(new VarInsnNode(Opcodes.ALOAD, 0));
                    code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, stateClass, getBlockMethod, getBlockDesc, false));
                    code.add(new MethodInsnNode(Opcodes.INVOKESTATIC, BRIDGE, "isSideHidden", "(Ljava/lang/Object;)Z", false));
                    code.add(new InsnNode(Opcodes.IRETURN));
                    code.add(cont);
                    code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                    method.instructions.insert(code);
                    XrayBridge.recordHook("SideInv");
                    modified = true;
                } else if (method.desc.equals(aoDesc)) {
                    InsnList code = new InsnList();
                    LabelNode cont = new LabelNode();
                    code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                    code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                    code.add(new InsnNode(Opcodes.FCONST_1));
                    code.add(new InsnNode(Opcodes.FRETURN));
                    code.add(cont);
                    code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                    method.instructions.insert(code);
                    XrayBridge.recordHook("AO");
                    modified = true;
                } else if (method.name.equals(luminanceName) && method.desc.equals("()I")) {
                    // Return 15 for ALL blocks (including stone neighbors!) when fullLight is active so
                    // Vanilla and Sodium light pipelines never render buried ore faces pitch-black.
                    InsnList code = new InsnList();
                    LabelNode cont = new LabelNode();
                    code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "fullLight", "Z"));
                    code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                    code.add(new IntInsnNode(Opcodes.BIPUSH, 15));
                    code.add(new InsnNode(Opcodes.IRETURN));
                    code.add(cont);
                    code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                    method.instructions.insert(code);
                    XrayBridge.recordHook("Luminance");
                    modified = true;
                }
            }
        } else if (node.name.equals(occlusionBuilderClass)) {
            String markClosedName = named ? "setOpaque" : "method_3682";
            for (MethodNode method : node.methods) {
                if ((method.access & (Opcodes.ACC_STATIC | Opcodes.ACC_ABSTRACT)) != 0) continue;
                if (!method.name.equals(markClosedName) || !method.desc.equals(markClosedDesc)) continue;
                if (alreadyHooked(method)) continue;
                InsnList code = new InsnList();
                LabelNode cont = new LabelNode();
                code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                code.add(new InsnNode(Opcodes.RETURN));
                code.add(cont);
                code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                method.instructions.insert(code);
                XrayBridge.recordHook("VisGraph");
                modified = true;
            }
        } else if (node.name.equals(occlusionDataClass)) {
            String visName = named ? "visibilityBetween" : "method_3695";
            for (MethodNode method : node.methods) {
                if ((method.access & (Opcodes.ACC_STATIC | Opcodes.ACC_ABSTRACT)) != 0) continue;
                if (!method.name.equals(visName) || !method.desc.equals(visibleThroughDesc)) continue;
                if (alreadyHooked(method)) continue;
                InsnList code = new InsnList();
                LabelNode cont = new LabelNode();
                code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                code.add(new InsnNode(Opcodes.ICONST_1));
                code.add(new InsnNode(Opcodes.IRETURN));
                code.add(cont);
                code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                method.instructions.insert(code);
                XrayBridge.recordHook("VisSet");
                modified = true;
            }
        } else if (node.name.equals(worldRendererClass)) {
            for (MethodNode method : node.methods) {
                if ((method.access & Opcodes.ACC_STATIC) == 0) continue;
                if (!method.desc.equals(lightmap2Desc) && !method.desc.equals(lightmap3Desc)) continue;
                if (alreadyHooked(method)) continue;
                InsnList code = new InsnList();
                LabelNode cont = new LabelNode();
                code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "fullLight", "Z"));
                code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                code.add(new LdcInsnNode(Integer.valueOf(0x00F000F0)));
                code.add(new InsnNode(Opcodes.IRETURN));
                code.add(cont);
                code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                method.instructions.insert(code);
                XrayBridge.recordHook("Lightmap");
                modified = true;
            }
        } else if (node.name.endsWith("/AbstractBlockRenderContext")) {
            // Sodium 0.6/0.7/0.8+ FRAPI face culling: isFaceCulled(Direction) -> boolean.
            String stateFieldName = null;
            for (FieldNode f : node.fields) {
                if ((f.access & Opcodes.ACC_STATIC) == 0 && f.desc.equals(blockStateDesc)) {
                    stateFieldName = f.name;
                    break;
                }
            }
            if (stateFieldName != null) {
                for (MethodNode method : node.methods) {
                    if ((method.access & (Opcodes.ACC_STATIC | Opcodes.ACC_ABSTRACT)) != 0) continue;
                    if (!method.name.equals("isFaceCulled") || !method.desc.equals(faceCulledDesc)) continue;
                    if (alreadyHooked(method)) continue;

                    InsnList code = new InsnList();
                    LabelNode cont = new LabelNode();
                    LabelNode cull = new LabelNode();
                    code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                    code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                    code.add(new VarInsnNode(Opcodes.ALOAD, 0));
                    code.add(new FieldInsnNode(Opcodes.GETFIELD, node.name, stateFieldName, blockStateDesc));
                    code.add(new JumpInsnNode(Opcodes.IFNULL, cont));
                    code.add(new VarInsnNode(Opcodes.ALOAD, 0));
                    code.add(new FieldInsnNode(Opcodes.GETFIELD, node.name, stateFieldName, blockStateDesc));
                    code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, stateClass, getBlockMethod, getBlockDesc, false));
                    code.add(new MethodInsnNode(Opcodes.INVOKESTATIC, BRIDGE, "isBlockVisible", "(Ljava/lang/Object;)Z", false));
                    code.add(new JumpInsnNode(Opcodes.IFEQ, cull));
                    code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "exposedOnly", "Z"));
                    code.add(new JumpInsnNode(Opcodes.IFNE, cont));
                    code.add(new InsnNode(Opcodes.ICONST_0));
                    code.add(new InsnNode(Opcodes.IRETURN));
                    code.add(cull);
                    code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                    code.add(new InsnNode(Opcodes.ICONST_1));
                    code.add(new InsnNode(Opcodes.IRETURN));
                    code.add(cont);
                    code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                    method.instructions.insert(code);
                    XrayBridge.recordHook("SodiumCtx");
                    modified = true;
                }
            }
        } else if (node.name.endsWith("/BlockOcclusionCache")) {
            // Sodium BlockOcclusionCache.shouldDrawSide(..., BlockState, ...) -> boolean (dynamic slot scan).
            for (MethodNode method : node.methods) {
                if ((method.access & (Opcodes.ACC_STATIC | Opcodes.ACC_ABSTRACT)) != 0) continue;
                if (!method.name.equals("shouldDrawSide") || !method.desc.endsWith(")Z")) continue;
                if (alreadyHooked(method)) continue;

                Type[] argTypes = Type.getArgumentTypes(method.desc);
                int slot = 1;
                int stateSlot = -1;
                for (Type t : argTypes) {
                    if (t.getDescriptor().equals(blockStateDesc)) {
                        stateSlot = slot;
                        break;
                    }
                    slot += t.getSize();
                }
                if (stateSlot < 0) continue;

                InsnList code = new InsnList();
                LabelNode cont = new LabelNode();
                LabelNode hide = new LabelNode();
                code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                code.add(new VarInsnNode(Opcodes.ALOAD, stateSlot));
                code.add(new MethodInsnNode(Opcodes.INVOKEVIRTUAL, stateClass, getBlockMethod, getBlockDesc, false));
                code.add(new MethodInsnNode(Opcodes.INVOKESTATIC, BRIDGE, "isBlockVisible", "(Ljava/lang/Object;)Z", false));
                code.add(new JumpInsnNode(Opcodes.IFEQ, hide));
                code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "exposedOnly", "Z"));
                code.add(new JumpInsnNode(Opcodes.IFNE, cont));
                code.add(new InsnNode(Opcodes.ICONST_1));
                code.add(new InsnNode(Opcodes.IRETURN));
                code.add(hide);
                code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                code.add(new InsnNode(Opcodes.ICONST_0));
                code.add(new InsnNode(Opcodes.IRETURN));
                code.add(cont);
                code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                method.instructions.insert(code);
                XrayBridge.recordHook("SodiumCache");
                modified = true;
            }
        } else if (node.name.endsWith("/OcclusionCuller")) {
            // Sodium OcclusionCuller.findVisible(..., boolean useOcclusionCulling, ...) -> force false during X-Ray.
            for (MethodNode method : node.methods) {
                if ((method.access & (Opcodes.ACC_STATIC | Opcodes.ACC_ABSTRACT)) != 0) continue;
                if (!method.name.equals("findVisible")) continue;
                if (alreadyHooked(method)) continue;

                Type[] argTypes = Type.getArgumentTypes(method.desc);
                int slot = 1;
                int boolSlot = -1;
                for (Type t : argTypes) {
                    if (t.getSort() == Type.BOOLEAN) {
                        boolSlot = slot;
                        break;
                    }
                    slot += t.getSize();
                }
                if (boolSlot < 0) continue;

                InsnList code = new InsnList();
                LabelNode cont = new LabelNode();
                code.add(new FieldInsnNode(Opcodes.GETSTATIC, BRIDGE, "active", "Z"));
                code.add(new JumpInsnNode(Opcodes.IFEQ, cont));
                code.add(new InsnNode(Opcodes.ICONST_0));
                code.add(new VarInsnNode(Opcodes.ISTORE, boolSlot));
                code.add(cont);
                code.add(new FrameNode(Opcodes.F_SAME, 0, null, 0, null));
                method.instructions.insert(code);
                XrayBridge.recordHook("SodiumCuller");
                modified = true;
            }
        }

        if (!modified) return original;
        ClassWriter writer = new ClassWriter(reader, ClassWriter.COMPUTE_MAXS);
        node.accept(writer);
        return writer.toByteArray();
    }
}
