package net.onestep.visual;

import java.lang.reflect.Field;
import java.lang.reflect.Method;

/** Render & performance helper for Optimizer module. */
public final class OptimizerBridge {
    private static volatile boolean active;
    private static volatile boolean noFire;
    private static volatile boolean noWater;
    private static volatile boolean noHurtCam;
    private static volatile boolean miniTotem;
    private static volatile float totemScale = 0.5f;
    private static volatile float totemYOffset = -0.15f;

    private static volatile boolean noShadows;
    private static volatile int particleMode; // 0 = Vanilla, 1 = Decreased, 2 = Minimal
    private static volatile float entityDistance = 1.0f;

    private static Method matrixScale, matrixTranslate;
    private static Field clientInstance, clientOptions, optionValueField;
    private static Method getEntityShadows, getParticles, getEntityDistance;

    private static boolean savedShadowsValid, savedParticlesValid, savedDistanceValid;
    private static Object savedShadows, savedParticles, savedDistance;

    public static void prepare(ClassLoader loader, int target) throws ReflectiveOperationException {
        boolean named = target >= 26100;
        Class<?> matrix = Class.forName(named ? "com.mojang.blaze3d.vertex.PoseStack" : "net.minecraft.class_4587", false, loader);
        matrixScale = matrix.getMethod(named ? "scale" : "method_22905", float.class, float.class, float.class);
        matrixTranslate = matrix.getMethod(named ? "translate" : "method_22904", double.class, double.class, double.class);

        Class<?> mc = Class.forName(named ? "net.minecraft.client.Minecraft" : "net.minecraft.class_310", false, loader);
        clientInstance = mc.getDeclaredField(named ? "instance" : "field_1700");
        clientInstance.setAccessible(true);
        clientOptions = mc.getField(named ? "options" : "field_1690");

        Class<?> opts = Class.forName(named ? "net.minecraft.client.Options" : "net.minecraft.class_315", false, loader);
        Class<?> opt = Class.forName(named ? "net.minecraft.client.OptionInstance" : "net.minecraft.class_7172", false, loader);
        optionValueField = opt.getDeclaredField(named ? "value" : "field_37868");
        optionValueField.setAccessible(true);

        getEntityShadows = opts.getMethod(named ? "entityShadows" : "method_42435");
        getParticles = opts.getMethod(named ? "particles" : "method_42475");
        getEntityDistance = opts.getMethod(named ? "entityDistanceScaling" : "method_42517");
    }

    public static void configure(
        boolean enabled,
        boolean hideFireFlag,
        boolean hideWaterFlag,
        boolean hideHurtCamFlag,
        boolean miniTotemFlag,
        float scale,
        float yOffset,
        boolean disableShadowsFlag,
        int particlesIdx,
        float entityDist
    ) {
        noFire = enabled && hideFireFlag;
        noWater = enabled && hideWaterFlag;
        noHurtCam = enabled && hideHurtCamFlag;
        miniTotem = enabled && miniTotemFlag;
        totemScale = Math.max(0.2f, Math.min(1.0f, scale));
        totemYOffset = Math.max(-0.5f, Math.min(0.5f, yOffset));
        noShadows = enabled && disableShadowsFlag;
        particleMode = Math.max(0, Math.min(2, particlesIdx));
        entityDistance = Math.max(0.25f, Math.min(2.0f, entityDist));
        active = enabled;
    }

    public static void applyOptions() {
        try {
            if (clientInstance == null || clientOptions == null || optionValueField == null) return;
            Object mc = clientInstance.get(null);
            if (mc == null) return;
            Object opts = clientOptions.get(mc);
            if (opts == null) return;

            Object shadowOpt = getEntityShadows.invoke(opts);
            if (shadowOpt != null) {
                if (active && noShadows) {
                    if (!savedShadowsValid) {
                        savedShadows = optionValueField.get(shadowOpt);
                        savedShadowsValid = true;
                    }
                    optionValueField.set(shadowOpt, Boolean.FALSE);
                } else if (savedShadowsValid) {
                    optionValueField.set(shadowOpt, savedShadows);
                    savedShadowsValid = false;
                }
            }

            Object partOpt = getParticles.invoke(opts);
            if (partOpt != null) {
                if (active && particleMode > 0) {
                    Object cur = optionValueField.get(partOpt);
                    if (!savedParticlesValid) {
                        savedParticles = cur;
                        savedParticlesValid = true;
                    }
                    if (cur != null && cur.getClass().isEnum()) {
                        Object[] constants = cur.getClass().getEnumConstants();
                        if (constants != null && constants.length >= 3) {
                            optionValueField.set(partOpt, constants[particleMode]);
                        }
                    }
                } else if (savedParticlesValid) {
                    optionValueField.set(partOpt, savedParticles);
                    savedParticlesValid = false;
                }
            }

            Object distOpt = getEntityDistance.invoke(opts);
            if (distOpt != null) {
                if (active && entityDistance < 0.99f) {
                    if (!savedDistanceValid) {
                        savedDistance = optionValueField.get(distOpt);
                        savedDistanceValid = true;
                    }
                    optionValueField.set(distOpt, Double.valueOf(entityDistance));
                } else if (savedDistanceValid) {
                    optionValueField.set(distOpt, savedDistance);
                    savedDistanceValid = false;
                }
            }
        } catch (Throwable ignored) {
        }
    }

    public static void stop() {
        active = false;
        noFire = false;
        noWater = false;
        noHurtCam = false;
        miniTotem = false;
        applyOptions();
    }

    public static boolean hideFire() {
        return active && noFire;
    }

    public static boolean hideWater() {
        return active && noWater;
    }

    public static boolean hideHurtCam() {
        return active && noHurtCam;
    }

    public static void transformTotem(Object matrix) {
        if (!active || !miniTotem || matrix == null || matrixScale == null || matrixTranslate == null) return;
        try {
            if (Math.abs(totemYOffset) > 0.001f) {
                matrixTranslate.invoke(matrix, 0.0, (double) totemYOffset, 0.0);
            }
            float s = totemScale;
            matrixScale.invoke(matrix, s, s, s);
        } catch (Throwable ignored) {
        }
    }
}
