package net.onestep.visual;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.Collections;
import java.util.HashSet;
import java.util.Set;
import java.util.concurrent.CopyOnWriteArraySet;

/** Fast chunk-mesher, occlusion-culling and lighting helper for X-Ray (Vanilla + Sodium 0.5-0.8+). */
public final class XrayBridge {
    // Public volatile fields read directly via GETSTATIC from transformed bytecode (zero overhead when off).
    public static volatile boolean active;
    public static volatile boolean fullLight;
    public static volatile boolean exposedOnly;
    public static volatile Object invisibleRenderType;

    private static volatile Set<Object> visibleBlocks = Collections.emptySet();
    private static volatile Set<Object> fluidBlocks = Collections.emptySet();
    private static volatile boolean fullBrightEnabled;
    private static volatile boolean showFluidsEnabled;
    private static final Set<String> HOOKED_TAGS = new CopyOnWriteArraySet<>();

    private static Object blockRegistry;
    private static Method idTryParse;
    private static Method registryGet;

    private static Field clientInstance;
    private static Field clientWorldRenderer;
    private static Field clientOptions;
    private static Field clientChunkCulling;
    private static Method worldRendererReload;
    private static Method getGamma;
    private static Field optionValueField;

    private static boolean savedGammaValid;
    private static Object savedGamma;
    private static boolean savedCullingValid;
    private static boolean savedCulling = true;

    private static final String[] FLUID_IDS = {
        "minecraft:lava", "minecraft:water"
    };

    private static final String[] CONTAINER_IDS = {
        "minecraft:chest", "minecraft:trapped_chest", "minecraft:ender_chest",
        "minecraft:barrel", "minecraft:spawner", "minecraft:trial_spawner",
        "minecraft:vault", "minecraft:furnace", "minecraft:blast_furnace",
        "minecraft:smoker", "minecraft:shulker_box",
        "minecraft:white_shulker_box", "minecraft:orange_shulker_box",
        "minecraft:magenta_shulker_box", "minecraft:light_blue_shulker_box",
        "minecraft:yellow_shulker_box", "minecraft:lime_shulker_box",
        "minecraft:pink_shulker_box", "minecraft:gray_shulker_box",
        "minecraft:light_gray_shulker_box", "minecraft:cyan_shulker_box",
        "minecraft:purple_shulker_box", "minecraft:blue_shulker_box",
        "minecraft:brown_shulker_box", "minecraft:green_shulker_box",
        "minecraft:red_shulker_box", "minecraft:black_shulker_box"
    };

    public static void recordHook(String tag) {
        if (tag != null && !tag.isEmpty()) HOOKED_TAGS.add(tag);
    }

    public static String hookSummary() {
        if (HOOKED_TAGS.isEmpty()) return "none";
        StringBuilder sb = new StringBuilder();
        for (String tag : HOOKED_TAGS) {
            if (sb.length() > 0) sb.append(", ");
            sb.append(tag);
        }
        return sb.toString();
    }

    public static void prepare(ClassLoader loader, int target) throws ReflectiveOperationException {
        HOOKED_TAGS.clear();
        boolean named = target >= 26100;

        Class<?> renderTypeCls = Class.forName(
            named ? "net.minecraft.world.level.block.RenderShape" : "net.minecraft.class_2464", false, loader);
        Object invisible = null;
        try {
            Field f = renderTypeCls.getField(named ? "INVISIBLE" : "field_11455");
            invisible = f.get(null);
        } catch (Throwable ignored) {}
        if (invisible == null && renderTypeCls.isEnum()) {
            Object[] constants = renderTypeCls.getEnumConstants();
            if (constants != null && constants.length > 0) invisible = constants[0];
        }
        if (invisible == null) throw new ReflectiveOperationException("BlockRenderType.INVISIBLE unavailable");
        invisibleRenderType = invisible;

        Class<?> registriesCls = Class.forName(
            named ? "net.minecraft.core.registries.BuiltInRegistries" : "net.minecraft.class_7923", false, loader);
        Field blockRegField = registriesCls.getField(named ? "BLOCK" : "field_41175");
        blockRegistry = blockRegField.get(null);

        Class<?> idCls = Class.forName(
            named ? "net.minecraft.resources.ResourceLocation" : "net.minecraft.class_2960", false, loader);
        idTryParse = idCls.getMethod(named ? "tryParse" : "method_12829", String.class);

        Class<?> regCls = Class.forName(
            named ? "net.minecraft.core.Registry" : "net.minecraft.class_2378", false, loader);
        Method getMethod = null;
        for (String name : named ? new String[]{"getValue", "get"} : new String[]{"method_63535", "method_10223"}) {
            try {
                getMethod = regCls.getMethod(name, idCls);
                break;
            } catch (NoSuchMethodException ignored) {}
        }
        if (getMethod == null) throw new ReflectiveOperationException("Registry.get(Identifier) unavailable");
        registryGet = getMethod;

        Set<Object> resolvedFluids = new HashSet<>();
        for (String fid : FLUID_IDS) addBlockById(resolvedFluids, fid);
        fluidBlocks = resolvedFluids.isEmpty() ? Collections.emptySet() : resolvedFluids;

        Class<?> mc = Class.forName(
            named ? "net.minecraft.client.Minecraft" : "net.minecraft.class_310", false, loader);
        clientInstance = mc.getDeclaredField(named ? "instance" : "field_1700");
        clientInstance.setAccessible(true);
        clientWorldRenderer = mc.getField(named ? "levelRenderer" : "field_1769");
        clientOptions = mc.getField(named ? "options" : "field_1690");
        try {
            clientChunkCulling = mc.getField(named ? "smartCull" : "field_1730");
            clientChunkCulling.setAccessible(true);
        } catch (Throwable ignored) {}

        Class<?> worldRendererCls = Class.forName(
            named ? "net.minecraft.client.renderer.LevelRenderer" : "net.minecraft.class_761", false, loader);
        worldRendererReload = worldRendererCls.getMethod(named ? "allChanged" : "method_3279");

        try {
            Class<?> opts = Class.forName(
                named ? "net.minecraft.client.Options" : "net.minecraft.class_315", false, loader);
            Class<?> opt = Class.forName(
                named ? "net.minecraft.client.OptionInstance" : "net.minecraft.class_7172", false, loader);
            optionValueField = opt.getDeclaredField(named ? "value" : "field_37868");
            optionValueField.setAccessible(true);
            getGamma = opts.getMethod(named ? "gamma" : "method_42473");
        } catch (Throwable ignored) {}
    }

    private static void addBlockById(Set<Object> out, String idStr) {
        if (idStr == null || idStr.isEmpty() || blockRegistry == null || idTryParse == null || registryGet == null)
            return;
        try {
            Object id = idTryParse.invoke(null, idStr);
            if (id == null) return;
            Object block = registryGet.invoke(blockRegistry, id);
            if (block != null) out.add(block);
        } catch (Throwable ignored) {}
    }

    public static void configure(
        boolean enabled,
        boolean fullBright,
        boolean showFluids,
        boolean showContainers,
        boolean exposedOnlyFlag,
        String blockIdsNewlineSeparated
    ) {
        Set<Object> resolved = new HashSet<>();
        if (enabled) {
            if (blockIdsNewlineSeparated != null && !blockIdsNewlineSeparated.isEmpty()) {
                int start = 0;
                int len = blockIdsNewlineSeparated.length();
                while (start < len) {
                    int nl = blockIdsNewlineSeparated.indexOf('\n', start);
                    int end = nl < 0 ? len : nl;
                    if (end > start) {
                        addBlockById(resolved, blockIdsNewlineSeparated.substring(start, end));
                    }
                    start = end + 1;
                }
            }
            if (showFluids) {
                for (String id : FLUID_IDS) addBlockById(resolved, id);
            }
            if (showContainers) {
                for (String id : CONTAINER_IDS) addBlockById(resolved, id);
            }
        }
        visibleBlocks = resolved.isEmpty() ? Collections.emptySet() : resolved;
        fullBrightEnabled = enabled && fullBright;
        showFluidsEnabled = enabled && showFluids;
        exposedOnly = enabled && exposedOnlyFlag;
        active = enabled && invisibleRenderType != null;
        fullLight = active && fullBrightEnabled;
        maintain();
    }

    /** Enforces chunkCullingEnabled=false and gamma boost while active, restoring cleanly on disable. */
    public static void maintain() {
        try {
            if (clientInstance == null) return;
            Object mc = clientInstance.get(null);
            if (mc == null) return;

            if (clientChunkCulling != null) {
                if (active) {
                    if (!savedCullingValid) {
                        savedCulling = clientChunkCulling.getBoolean(mc);
                        savedCullingValid = true;
                    }
                    if (clientChunkCulling.getBoolean(mc)) {
                        clientChunkCulling.setBoolean(mc, false);
                    }
                } else if (savedCullingValid) {
                    clientChunkCulling.setBoolean(mc, savedCulling);
                    savedCullingValid = false;
                }
            }

            if (clientOptions != null && getGamma != null && optionValueField != null) {
                Object opts = clientOptions.get(mc);
                if (opts != null) {
                    Object gammaOpt = getGamma.invoke(opts);
                    if (gammaOpt != null) {
                        if (active && fullBrightEnabled) {
                            if (!savedGammaValid) {
                                Object cur = optionValueField.get(gammaOpt);
                                savedGamma = (cur instanceof Double d && d.doubleValue() >= 15.5) ? Double.valueOf(1.0) : cur;
                                savedGammaValid = true;
                            }
                            optionValueField.set(gammaOpt, Double.valueOf(16.0));
                        } else if (savedGammaValid) {
                            optionValueField.set(gammaOpt, savedGamma);
                            savedGammaValid = false;
                        }
                    }
                }
            }
        } catch (Throwable ignored) {}
    }

    public static void reloadChunks() {
        try {
            if (clientInstance == null || clientWorldRenderer == null || worldRendererReload == null)
                return;
            Object mc = clientInstance.get(null);
            if (mc == null) return;
            Object wr = clientWorldRenderer.get(mc);
            if (wr != null) worldRendererReload.invoke(wr);
        } catch (Throwable ignored) {}
    }

    public static void stop() {
        boolean wasActive = active;
        active = false;
        fullLight = false;
        fullBrightEnabled = false;
        exposedOnly = false;
        showFluidsEnabled = false;
        visibleBlocks = Collections.emptySet();
        maintain();
        if (wasActive) reloadChunks();
    }

    public static boolean isBlockVisible(Object block) {
        return block != null && visibleBlocks.contains(block);
    }

    public static boolean isSideHidden(Object block) {
        return !isBlockVisible(block);
    }

    public static boolean shouldDrawFace(Object block, Object neighborBlock, boolean neighborAir) {
        if (!isBlockVisible(block)) return false;
        if (!exposedOnly) return true;
        return isOpenNeighbor(neighborBlock, neighborAir);
    }

    public static boolean isOpenNeighbor(Object neighborBlock, boolean neighborAir) {
        return neighborAir || (showFluidsEnabled && neighborBlock != null && fluidBlocks.contains(neighborBlock));
    }
}
