package net.onestep.hybrid;

import java.util.function.Consumer;
import java.util.function.Predicate;

/** Loaded by the game loader; callbacks never require a native hot-path hook. */
public final class AnchorEvents {
    // A separate subscriber slot keeps the ordinary Anchor/WorldBridge owner independent.
    private static volatile java.util.function.BiPredicate<Integer, Object> combat;
    public static synchronized void subscribe(java.util.function.BiPredicate<Integer, Object> callback, boolean active) {
        if (active) combat = callback;
        else if (combat == callback) combat = null;
    }
    public static boolean beforeAttack(Object client) { return dispatch(2, client); }
    public static void afterAttack(Object client) { dispatch(3, client); }
    public static boolean combatAction(Object packet) { return dispatch(5,packet); }
    public static void preRender(Object client) { dispatch(6,client); }
    public static void velocity(Object packet) { dispatch(4, packet); }
    @SuppressWarnings("unchecked")
    public static void renderState(Object entity,Object state) {
        if (combat instanceof java.util.function.BiConsumer<?,?> listener)
            ((java.util.function.BiConsumer<Object,Object>)listener).accept(entity,state);
    }
    private static boolean dispatch(int event, Object data) {
        var callback = combat;
        return callback != null && callback.test(event, data);
    }
    // Only the detached Freecam camera should ignore the local player's body.
    private static volatile Object[] freecam;
    public static void setFreecam(Object camera,Object player) {
        freecam=camera!=null && player!=null ? new Object[]{camera,player} : null;
    }
    public static Predicate<Object> freecamPick(Predicate<Object> vanilla,Object camera) {
        var active=freecam;
        if (active==null || active[0]!=camera) return vanilla;
        return entity -> entity!=active[1] && vanilla.test(entity);
    }

    private static volatile Object owner;
    private static volatile Consumer<Object> tick;
    private static volatile Predicate<Object> use;
    public static synchronized void install(Object token, Consumer<Object> onTick, Predicate<Object> onUse) {
        if (token == null || onTick == null || onUse == null) throw new IllegalArgumentException("Anchor events");
        tick = null; use = null; owner = token; use = onUse; tick = onTick;
    }
    public static synchronized void stop(Object token) {
        if (owner != token) return;
        tick = null; use = null; owner = null;
    }
    public static void onTick(Object client) {
        Consumer<Object> listener = tick;
        if (listener != null) listener.accept(client);
        dispatch(0, client);
    }
    public static boolean beforeUse(Object client) {
        Predicate<Object> listener = use;
        return (listener != null && listener.test(client)) || dispatch(1, client);
    }
}
