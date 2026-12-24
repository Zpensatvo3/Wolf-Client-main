package net.onestep.hybrid;

import net.minecraft.*;
import java.util.Arrays;
import java.util.Random;
import java.util.function.BiPredicate;
import org.lwjgl.glfw.GLFW;

/**
 * Fabric 1.21.11 adapter for the Vape 4.21 combat catalog.
 * All calls run on the client thread. No external client singleton or worker threads.
 */
public final class V421Game implements BiPredicate<Integer, Object>, java.util.function.BiConsumer<Object,Object>, class_2824.class_5908 {
    private static final int AIM=0, LEFT=1, MACE=2, BLOCK=3, CRYSTAL=4, FLICK=5, SELECT=6,
        JUMP=7, REACH=8, RIGHT=9, SHIELD=10, AURA=11, SPRINT=12, TRIGGER=13, WTAP=14, ANCHOR=15, TOTEM=16;
    private static final String[] NAMES = {"AimAssist","AutoClicker","AutoMace","BlockHit","CrystalAura",
        "HitFlick","HitSelect","JumpReset","Reach","RightClicker","ShieldBreaker","SilentAura","Sprint",
        "Triggerbot","WTap","AutoAnchor","AutoTotem"};
    private final boolean[] on = new boolean[NAMES.length];
    private final int[][] cfg = new int[NAMES.length][24];
    private final long[] next = new long[NAMES.length];
    private final V421Rotation rotation=new V421Rotation(true);
    public V421Game() {
        rotation.setPriority(ANCHOR,8);
        rotation.setPriority(FLICK,6);
        rotation.setPriority(CRYSTAL,6);
        rotation.setPriority(AURA,5);
        rotation.setPriority(MACE,5);
    }
    private float sensitivity(){return mc.field_1690.method_42495().method_41753().floatValue();}
    private final Random random = new Random();
    private final V421Timing leftTiming = new V421Timing(), rightTiming = new V421Timing();
    private int reachCooldown, lastHurt, selectTarget=-1, earlyTicks, auraTarget=-1, lastAuraHit=-1, shieldTarget=-1;
    private long selectLost, hoverDelay, shieldAt, blockStart, auraBreakStart, selectResetAt;
    private boolean waitingFirst, missPending, triggerHeld, shieldAttacking, anchorUsed, anchorSecond;
    private boolean maceFollowup, anchorCover, silentMove;
    private long silentAt, maceAt, maceReady;
    private int maceTarget=-1;
    private double reachDistance;
    private int totemCount;
    private boolean boundDone, replacing, coverPlaced;
    private class_3965 placement;
    private class_2338 cover;
    private final boolean[] movement = new boolean[4];
    public int status() {
        return (boundDone ? 131072 : 0) | (on[TOTEM] && cfg[TOTEM][7]!=0 && ready() ? totemCount+1 : 0)
                | (on[AURA] && cfg[AURA][14]!=0 && player!=null && !player.method_5805() ? 65536 : 0);
    }
    private final class_310 mc = class_310.method_1551();
    private class_746 player;
    private class_638 level;
    private String friends = "";
    private boolean permitted, running, attacking, failed;
    private int slotOwner = -1, oldSlot, activeSlot;
    private long restoreAt, lastFrame;
    private boolean forwardReleased, sprintPressed, jumpPressed, usePressed, pendingJump;
    private long releaseAt, pressAt, jumpExpiry, unblockAt;
    private float yawDelta;
    private long restoreYawAt;
    private int hovered = -1;
    private long hoverStart;
    private class_2338 anchor;
    private long anchorTimeout;
    private boolean inventoryOpened;
    private Object openedScreen;
    private class_239 savedHit;
    private class_3966 reachHit;
    private boolean extend;
    private class_1297 savedEntity;
    private long now() { return System.nanoTime() / 1_000_000L; }

    public void configure(int id, String name, boolean enabled, int[] settings) {
        if (!NAMES[id].equals(name)) throw new IllegalArgumentException(name);
        if (settings.length != cfg[id].length) throw new IllegalArgumentException("settings");
        if (id==ANCHOR && on[id] && cfg[id][3]!=settings[3]) {
            clear(ANCHOR);
            boundDone=false;
        }
        if (actionOwner==id && ((id==BLOCK && settings[6]!=3) || (id==FLICK && settings[8]==0))) flushActions();
        System.arraycopy(settings,0,cfg[id],0,settings.length);
        if (on[id] == enabled) return;
        if (enabled && !running) failed = false;
        on[id] = enabled;
        if (id==ANCHOR) boundDone=false;
        if (!enabled) clear(id);
        if (enabled && !running) {
            AnchorEvents.subscribe(this, true);
            running = true;
        } else if (!enabled) {
            for (boolean flag : on) if (flag) return;
            stop();
        }
    }

    public void stop() {
        AnchorEvents.subscribe(this, false);
        running = permitted = false;
        reset();
        Arrays.fill(on, false);
        player = null;
        level = null;
    }

    private boolean physical(class_304 key) {
        if (!mc.method_1569()) return false;
        var input = class_3675.method_15981(key.method_1428());
        int code = input.method_1444();
        if (code < 0) return false;
        if (key.method_1428().startsWith("key.mouse."))
            return GLFW.glfwGetMouseButton(mc.method_22683().method_4490(), code) == GLFW.GLFW_PRESS;
        return code >= 32 && code <= GLFW.GLFW_KEY_LAST && class_3675.method_15987(mc.method_22683(), code);
    }

    private void restoreKey(class_304 key) {
        key.method_23481(mc.field_1755 == null && physical(key));
    }

    private void clear(int id) {
        if (actionOwner==id) flushActions();
        rotation.drop(id);
        next[id] = 0;
        if (slotOwner == id) restoreSlot();
        var keys = mc.field_1690;
        switch (id) {
            case CRYSTAL -> { projection=null; predictedRemoval=null; lastStrike=null; projectedPosition=null; strikeTicks=0; }
            case REACH -> { undoReach(); extend=false; reachCooldown=0; }
            case SHIELD -> shieldTarget=-1;
            case MACE -> { chestSlot=-1; maceFollowup=false; maceTarget=-1; maceReady=0; }
            case AURA -> { auraTarget=lastAuraHit=-1; auraBreakStart=0; }
            case SELECT -> selectResetAt=0;
            case LEFT -> blockStart=0;
            case ANCHOR -> { anchorRetries=anchorWait=0; anchorConfirmed=false; anchor=null; cover=null; placement=null; coverPlaced=replacing=anchorCover=anchorSecond=anchorUsed=false; }
            case FLICK -> restoreYaw();
            case TRIGGER -> { lastHurt=0; hovered=-1; triggerHeld=false; resetSelection(); }
            case WTAP -> {
                if (forwardReleased) restoreKey(keys.field_1894);
                forwardReleased = false;
                releaseAt = pressAt = 0;
            }
            case SPRINT -> {
                if (sprintPressed) restoreKey(keys.field_1867);
                sprintPressed = false;
            }
            case JUMP -> {
                if (jumpPressed) restoreKey(keys.field_1903);
                jumpPressed = pendingJump = false;
            }
            case BLOCK -> {
                if (usePressed) restoreKey(keys.field_1904);
                usePressed = false;
            }
            case TOTEM -> { closeInventory(); totemCount=0; }
        }
    }

    private void reset() {
        for (int i=0; i<on.length; ++i) if (on[i]) clear(i);
        lastFrame = 0;
    }

    private boolean ready() {
        return permitted && player != null && player == mc.field_1724 && level == mc.field_1687
            && mc.field_1761 != null && player.method_5805() && !player.method_7325()
            && mc.method_1560() == player && mc.method_1569();
    }

    public void frame(boolean allowed, String names) {
        if (failed) throw new IllegalStateException("Vape event error");
        if (names != null) friends = names;
        if (player != mc.field_1724 || level != mc.field_1687) {
            reset();
            player = mc.field_1724;
            level = mc.field_1687;
        }
        permitted = allowed;
        if (!ready()) { reset(); return; }
        if (yawDelta != 0 && now() >= restoreYawAt) restoreYaw();
        if (mc.field_1755 != null) {
            for (int i=0; i<on.length; ++i) if (i != TOTEM && on[i]) clear(i);
            if (mc.field_1755 != openedScreen) inventoryOpened = false;
            return;
        }
        long t = now();
        if (slotOwner >= 0 && shieldTarget<0 && !maceFollowup && t >= restoreAt) restoreSlot();
        if (silentMove) return;
        if (on[REACH]) updateReach();
        if (on[AIM] && anchor == null && yawDelta == 0 && (cfg[AIM][3] == 0 || mc.field_1690.field_1886.method_1434())) {
            aim(t);
            rotation.drop(AIM);
        }
        lastFrame = t;
        if (on[LEFT]) click(LEFT,t);
        if (on[RIGHT] && anchor == null && !(on[ANCHOR] && player.method_6047().method_31574(class_1802.field_23141)))
            click(RIGHT,t);
    }

    private final String[][] entries=new String[NAMES.length][],tools=new String[NAMES.length][];
    public void filters(int id,String held,String breaking) {
        entries[id]=held.toLowerCase(java.util.Locale.ROOT).split(",");
        tools[id]=breaking.toLowerCase(java.util.Locale.ROOT).split(",");
    }

    private boolean matches(String[] rules,int slot) {
        if (rules==null) return false;
        var stack=slot==40?player.method_6079():player.method_31548().method_5438(slot);
        var item=stack.method_7909();
        var registry=class_7923.field_41178;
        String id=registry.method_10221(item).toString();
        String path=id.substring(id.indexOf(':')+1);
        for (String entry:rules) {
            String name=entry.trim();
            if (name.isEmpty()) continue;
            int colon=name.lastIndexOf(':');
            if (colon>=0 && colon+1<name.length() && Character.isDigit(name.charAt(colon+1))) {
                try {
                    if (Integer.parseInt(name.substring(colon+1))!=stack.method_7919()) continue;
                } catch (NumberFormatException ignored) {continue;}
                name=name.substring(0,colon);
            }
            if (name.equals("slot"+(player.method_31548().method_67532()+1))) return true;
            if (switch(name) {
                case "sword","swords" -> path.endsWith("_sword");
                case "axe","axes" -> path.endsWith("_axe");
                case "pickaxe","pickaxes" -> path.endsWith("_pickaxe");
                case "shovel","shovels","spade","spades" -> path.endsWith("_shovel");
                case "bed","beds" -> path.endsWith("_bed");
                case "block","blocks" -> item instanceof class_1747;
                case "fist","fists","hand","none" -> stack.method_7960();
                case "potion","potions" -> path.equals("potion") || path.endsWith("_potion");
                case "food","foods" -> stack.method_57826(class_9334.field_50075);
                default -> name.equals(id) || name.replace(' ','_').equals(path)
                    || name.equals(String.valueOf(registry.method_10206(item)))
                    || name.equalsIgnoreCase(stack.method_7964().getString());
            }) return true;
        }
        return false;
    }

    private boolean breakAllowed(int id,int option) {
        return cfg[id][option]==0 || matches(tools[id],player.method_31548().method_67532());
    }

    private boolean allowedItem(int module,int filter) {
        return allowedHand(module,filter,false) || module==RIGHT && allowedHand(module,filter,true);
    }

    private boolean allowedHand(int module,int filter,boolean offhand) {
        if (filter == 0) return true;
        if (filter==6) return matches(entries[module],offhand?40:player.method_31548().method_67532());
        var item = (offhand?player.method_6079():player.method_6047()).method_7909();
        String key = item.method_7876();
        boolean sword = key.endsWith("_sword"), axe = key.endsWith("_axe"), mace = item == class_1802.field_49814;
        return switch(filter) {
            case 1 -> sword;
            case 2 -> axe;
            case 3 -> mace;
            case 4 -> sword || axe || mace;
            case 5 -> key.startsWith("block.");
            default -> false;
        };
    }

    private int between(int x,int y) {
        return Math.min(x,y) + random.nextInt(Math.abs(x-y)+1);
    }

    private boolean onBlock() {
        return mc.field_1765 instanceof class_3965 h && h.method_17783()==class_239.class_240.field_1332;
    }

    private void click(int id,long t) {
        boolean left = id == LEFT;
        int[] v=cfg[id];
        var key=left ? mc.field_1690.field_1886 : mc.field_1690.field_1904;
        if ((v[4]!=0 && !key.method_1434()) || !allowedItem(id,v[left?9:6])) {
            next[id]=t+v[2];
            if (left) blockStart=0;
            return;
        }
        if (t<next[id] || player.method_6115() || usePressed || silentMove) return;
        if (left) {
            var target = crosshair();
            if (target==null && v[6]!=0) return;
            if (onBlock()) {
                if (v[7]!=0 && breakAllowed(LEFT,10)) {
                    if (blockStart==0) blockStart=t;
                    if (t-blockStart>=v[8]) return;
                }
            } else blockStart=0;
            if (target!=null) attack(target);
            else player.method_6104(class_1268.field_5808);
        } else use();
        next[id]=t+(left?leftTiming:rightTiming).next(v[0],v[1],v[3]);
        if (v[5]!=0) {
            player.method_36456(player.method_36454()+random.nextFloat()-.5f);
            player.method_36457(Math.max(-90,Math.min(90,player.method_36455()+random.nextFloat()-.5f)));
        }
    }

    // Separate ATTACK from INTERACT and INTERACT_AT on 1.21.11.
    private boolean attackAction;
    private void applyVisibleRotation() {
        if (rotation.tracking() && (rotation.isOwnedBy(MACE) && cfg[MACE][14]==0
                || rotation.isOwnedBy(ANCHOR) && cfg[ANCHOR][9]==0)) {
            player.method_36456(rotation.yaw());
            player.method_36457(rotation.pitch());
        }
    }
    @Override public void method_34219(class_1268 hand) {}
    @Override public void method_34220(class_1268 hand,class_243 point) {}
    @Override public void method_34218() {attackAction=true;}

    private boolean lostBlockTarget() {
        return !allowedItem(BLOCK,1) || closest(cfg[BLOCK][5]/10.0,cfg[BLOCK][4],0)==null;
    }
    private final java.util.ArrayDeque<class_2596<?>> actions=new java.util.ArrayDeque<>();
    private class_634 actionConnection;
    private int actionOwner=-1, blinkTicks;
    private boolean sendingActions;
    private class_1657 blinkTarget;
    private long actionDeadline;

    private void startWindow(int owner,long deadline) {
        actionConnection=mc.method_1562();
        if (actionConnection==null) return;
        actionOwner=owner;
        actionDeadline=deadline;
        blinkTicks=0;
    }

    private void flushActions() {
        actionOwner=-1;
        blinkTarget=null;
        blinkTicks=0;
        sendingActions=true;
        try {
            if (level==mc.field_1687 && player==mc.field_1724 && actionConnection!=null && actionConnection==mc.method_1562())
                while (!actions.isEmpty()) actionConnection.method_52787(actions.removeFirst());
        } finally {
            actions.clear();
            actionConnection=null;
            sendingActions=false;
        }
    }

    private boolean combatAction(Object data) {
        if (sendingActions || !(data instanceof class_2596<?> packet)) return false;
        if (actionOwner!=FLICK && packet instanceof class_2827) return false;
        if (actionOwner<0 && (!on[BLOCK] || cfg[BLOCK][6]!=3 || !(packet instanceof class_2846))) return false;
        long t=now();
        if (actionOwner>=0 && (actionConnection!=mc.method_1562()
                || actionOwner==BLOCK && (t>=actionDeadline || lostBlockTarget()))) {
            flushActions();
            return false;
        }
        boolean release=data instanceof class_2846 use && use.method_12363()==class_2846.class_2847.field_12974;
        if (release && actionOwner<0 && on[BLOCK] && cfg[BLOCK][6]==3)
            startWindow(BLOCK,t+between(cfg[BLOCK][7],cfg[BLOCK][8]));
        if (actionOwner<0) return false;
        actions.addLast(packet);
        if (actionOwner==FLICK && packet instanceof class_2824 interaction) {
            attackAction=false;
            interaction.method_34209(this);
            if (attackAction) flushActions();
        }
        return true;
    }

    @Override public boolean test(Integer event, Object data) {
        if (!running || failed || !mc.method_18854() || !ready()) return false;
        try {
            if (event == 0 && on[TOTEM]) totem();
            if (mc.field_1755 != null) return false;
            switch (event) {
                case 6 -> {
                    rotation.beforeRender(50.0f/level.method_54719().method_54749());
                    applyVisibleRotation();
                }
                case 0 -> {
                    rotation.beginTick();
                    applyVisibleRotation();
                    try {tick();} finally {rotation.endTick();}
                    if (predictedRemoval!=null) {
                        var predicted=predictedRemoval;
                        predictedRemoval=null;
                        int id=predicted.method_5628();
                        if (level.method_8469(id)==predicted && !mc.method_1542())
                            level.method_2945(id,class_1297.class_5529.field_26999);
                    }
                }
                case 5 -> { return combatAction(data); }
                case 1 -> {
                    if (silentMove || (on[ANCHOR] && anchor!=null)) return true;
                    // On place observes the original use. Vanilla performs the placement once.
                    if (on[ANCHOR] && cfg[ANCHOR][3]==1) beginAnchor();
                    return false;
                }
                case 2 -> {
                    if (silentMove) return true;
                    if (on[REACH]) updateReach();
                    if (on[TRIGGER] && cfg[TRIGGER][1]!=0 && cfg[TRIGGER][5]!=0 && !triggerHeld
                            && (mc.field_1765==null || mc.field_1765.method_17783()==class_239.class_240.field_1333
                            || player.method_7261(-cfg[TRIGGER][7]/10f)<cfg[TRIGGER][3]/100f)) return true;
                    var target = crosshair();
                    return target != null && beforeAttack(target);
                }
                case 3 -> afterAttack();
                case 4 -> {
                    if (on[JUMP] && data instanceof class_2743 velocity && velocity.method_11818() == player.method_5628())
                        velocity(velocity.method_73085());
                }
            }
        } catch (RuntimeException | LinkageError failure) {
            failed = true;
            failure.printStackTrace();
            reset();
        }
        return false;
    }

    private boolean valid(class_1297 e) {
        return e instanceof class_1657 && e != player && e.method_5805() && !e.method_7325()
            && !friends.contains("\n" + e.method_5477().getString().toLowerCase(java.util.Locale.ROOT) + "\n")
            && player.method_6057(e);
    }

    private class_1657 crosshair() {
        if (mc.field_1765 instanceof class_3966 hit && valid(hit.method_17782()))
            return (class_1657)hit.method_17782();
        return null;
    }

    private static float wrap(float angle) {
        return (angle % 360 + 540) % 360 - 180;
    }

    private float facing(class_1297 e) {
        return (float)Math.toDegrees(Math.atan2(e.method_23321()-player.method_23321(),
            e.method_23317()-player.method_23317())) - 90;
    }

    private class_1657 closest(double range, int fov, int mode) {
        double score = Double.POSITIVE_INFINITY;
        class_1657 best = null;
        for (var other : level.method_18456()) {
            double distance = player.method_5739(other);
            if (distance <= range && Math.abs(wrap(facing(other)-player.method_36454())) <= fov * .5 && valid(other)) {
                double angle = Math.abs(wrap(facing(other)-player.method_36454()));
                double rank = switch(mode) {
                    case 0 -> angle;
                    case 2 -> other.method_6096();
                    case 3 -> distance + Math.abs(wrap(other.method_36454()-facing(other)-180))/90;
                    case 4 -> other.method_6032();
                    default -> distance;
                };
                if (rank < score) { best = other; score=rank; }
            }
        }
        return best;
    }

    private void aim(long t) {
        if (!allowedItem(AIM,cfg[AIM][11]) || (cfg[AIM][7]!=0 && breakAllowed(AIM,12) && onBlock() && mc.field_1690.field_1886.method_1434())) return;
        var target = closest(cfg[AIM][0] / 10.0, cfg[AIM][1],cfg[AIM][8]);
        if (target == null || lastFrame == 0) return;
        var box=target.method_5829();
        var center=box.method_1005();
        double x=center.field_1352, y=center.field_1351, z=center.field_1350;
        if (cfg[AIM][9]!=0) {
            if (crosshair()==target) return;
            x=Math.max(box.field_1323,Math.min(box.field_1320,player.method_23317()));
            y=Math.max(box.field_1322,Math.min(box.field_1325,player.method_23320()));
            z=Math.max(box.field_1321,Math.min(box.field_1324,player.method_23321()));
        }
        if (!rotation.take(AIM,false,true)) return;
        double gain=cfg[AIM][2];
        if (cfg[AIM][6]!=0 && strafing()) gain*=1.35;
        if (cfg[AIM][10]!=0) gain*=Math.max(.25,Math.min(1.5,Math.abs(wrap(facing(target)-player.method_36454()))/12));
        turn(x,y,z,gain,cfg[AIM][4]!=0 ? cfg[AIM][5] : 0,Math.min(50,t-lastFrame));
    }

    private boolean strafing() {
        return mc.field_1690.field_1913.method_1434()!=mc.field_1690.field_1849.method_1434();
    }

    private void turn(double x,double y,double z,double horizontal,double vertical,long elapsed) {
        double dx=x-player.method_23317(),dz=z-player.method_23321();
        float yaw=(float)Math.toDegrees(Math.atan2(dz,dx))-90;
        float pitch=(float)-Math.toDegrees(Math.atan2(y-player.method_23320(),Math.hypot(dx,dz)));
        float blend=(float)(1-Math.exp(-horizontal*elapsed/1000.0));
        player.method_36456(player.method_36454()+wrap(yaw-player.method_36454())*blend);
        if (vertical>0) player.method_36457(player.method_36455()+
            (pitch-player.method_36455())*(float)(1-Math.exp(-vertical*elapsed/1000.0)));
    }

    private void undoReach() {
        if (reachHit != null && mc.field_1765 == reachHit) {
            mc.field_1765 = savedHit;
            mc.field_1692 = savedEntity;
        }
        reachHit = null;
        savedHit = null;
        savedEntity = null;
    }

    // Scale the horizontal vector, preserving the source's half-block separation.
    private double misplaceScale(double dx,double dz) {
        double distance=Math.hypot(dx,dz);
        if (distance<=.5) return 0;
        double amount=Math.min(distance-.5, Math.min(cfg[REACH][4],cfg[REACH][0])/100.0-3);
        return Math.max(0,amount)*(cfg[REACH][8]==0 ? -1 : 1)/distance;
    }

    @Override public void accept(Object entity,Object state) {
        if (!on[REACH] || cfg[REACH][7]==0 || !(entity instanceof class_1657) || entity==player
                || !(state instanceof class_10017 render) || !running || failed || !ready()) return;
        double dx=render.field_53325-player.method_23317(),dz=render.field_53327-player.method_23321();
        double scale=misplaceScale(dx,dz);
        render.field_53325+=dx*scale;
        render.field_53327+=dz*scale;
    }

    private void updateReach() {
        undoReach();
        if (mc.field_1765 instanceof class_3966 || (cfg[REACH][1] == 1 && !player.method_5624())
                || (cfg[REACH][3] == 1 && (player.method_5799() || player.method_5771()))) return;
        if (now() >= next[REACH]) {
            if (cfg[REACH][5]!=0 || reachCooldown==0) {
                extend = roll(cfg[REACH][2]);
                if (extend && cfg[REACH][5]==0) reachCooldown=10;
            }
            reachDistance=between(cfg[REACH][4],cfg[REACH][0])/100.0;
            next[REACH] = now() + 50;
        }
        if (!extend) return;
        double distance = cfg[REACH][7]!=0 ? 3 : reachDistance;
        var start = player.method_33571();
        var end = start.method_1019(player.method_5828(1).method_1021(distance));
        var wall = player.method_5745(distance, 1, false);
        if (wall.method_17783() == class_239.class_240.field_1332) distance = start.method_1022(wall.method_17784());
        for (var other : level.method_18456()) {
            if (other == player || player.method_5739(other) > distance+2) continue;
            if (cfg[REACH][6]!=0 && other.method_23318()-player.method_23318()>.2) continue;
            var box=other.method_5829();
            if (cfg[REACH][7]!=0) {
                double dx=other.method_23317()-player.method_23317(), dz=other.method_23321()-player.method_23321();
                double scale=misplaceScale(dx,dz);
                box=box.method_989(dx*scale,0,dz*scale);
            }
            var point = box.method_992(start,end);
            if (point.isEmpty() || start.method_1022(point.get()) >= distance || !valid(other)) continue;
            distance = start.method_1022(point.get());
            reachHit = new class_3966(other,point.get());
        }
        if (reachHit != null) {
            savedHit = mc.field_1765;
            savedEntity = mc.field_1692;
            mc.field_1765 = reachHit;
            mc.field_1692 = reachHit.method_17782();
        }
    }

    private int slot(class_1792 item) {
        var inv = player.method_31548();
        for (int i=0;i<9;i++) if (inv.method_5438(i).method_31574(item)) return i;
        return -1;
    }

    private double scoreAutomaticMace(int density, int breach, class_1657 target) {
        if (player.method_24828()) {
            return breach > 0 ? 0.0 : -1.0;
        }
        double score = -1.0;
        if (density > 0) {
            score = this.estimateMaceDamage((float)player.field_6017, target, density, 0);
        }
        if (breach > 0) {
            score = Math.max(score, this.estimateMaceDamage((float)player.field_6017, target, 0, breach));
        }
        return score;
    }

    private double estimateMaceDamage(float fallDistance, class_1657 target, int density, int breach) {
        double damage = 6.0 + this.smashBonusDamage(fallDistance) + 0.5 * density * fallDistance;
        if (target == null) {
            return damage;
        }
        double armor = target.method_45325(class_5134.field_23724);
        double toughness = target.method_45325(class_5134.field_23725);
        double effectiveArmor = Math.clamp(armor - damage / (2.0 + toughness / 4.0), armor * 0.2, 20.0);
        double reduction = Math.clamp(effectiveArmor / 25.0 - 0.15 * breach, 0.0, 1.0);
        return damage * (1.0 - reduction);
    }

    private double smashBonusDamage(float fallDistance) {
        if (fallDistance <= 3.0f) {
            return 4.0 * fallDistance;
        }
        if (fallDistance <= 8.0f) {
            return 12.0 + 2.0 * (fallDistance - 3.0f);
        }
        return 22.0 + fallDistance - 8.0f;
    }

    private int bestMace(class_1657 target) {
        int best=-1, fallback=-1;
        double score=-1;
        for (int i=0;i<9;i++) {
            var stack=player.method_31548().method_5438(i);
            if (!stack.method_31574(class_1802.field_49814)) continue;
            if (fallback<0) fallback=i;
            var ench=stack.method_58657();
            int density=0,breach=0;
            for (var e:ench.method_57534()) {
                String key=e.method_55840();
                if ("minecraft:density".equals(key)) density=ench.method_57536(e);
                if ("minecraft:breach".equals(key)) breach=ench.method_57536(e);
            }
            if (cfg[MACE][10]==0) {
                if ((cfg[MACE][11]==0?density:breach)>0) return i;
            } else {
                double candidate=scoreAutomaticMace(density,breach,target);
                if (candidate>score) { score=candidate; best=i; }
            }
        }
        return best<0 ? fallback : best;
    }

    private int chestSlot=-1;
    private String equippedChest;
    private void armorTick() {
        if (player.field_7512!=player.field_7498 || !player.field_7512.method_34255().method_7960()) return;
        var inv=player.method_31548();
        String chest=player.method_6118(class_1304.field_6174).method_7909().method_7876();
        if (chestSlot>=0) {
            if (!chest.equals(equippedChest) || !inv.method_5438(chestSlot).method_7909().method_7876().endsWith(".elytra")) {
                chestSlot=-1;
                return;
            }
            if (player.method_18798().field_1351>0 || player.method_24828()) {
                if (cfg[MACE][13]!=0 && player.method_18798().field_1351>0)
                    mc.field_1761.method_2906(player.field_7512.field_7763,6,chestSlot,class_1713.field_7791,player);
                chestSlot=-1;
            }
            return;
        }
        if (cfg[MACE][12]==0 || !chest.endsWith(".elytra") || player.method_18798().field_1351>=0
                || slot(class_1802.field_49814)<0 || closest(cfg[MACE][6]/10.0,360,1)==null) return;
        int rank=-1;
        String[] materials={"leather","golden","chainmail","copper","iron","diamond","netherite"};
        for (int i=0;i<9;i++) {
            String key=inv.method_5438(i).method_7909().method_7876();
            for (int r=rank+1;r<materials.length;r++) if (key.endsWith("."+materials[r]+"_chestplate")) {
                chestSlot=i; rank=r; equippedChest=key;
            }
        }
        if (chestSlot>=0) mc.field_1761.method_2906(player.field_7512.field_7763,6,chestSlot,class_1713.field_7791,player);
    }

    private int axe() {
        for (var item : new class_1792[]{class_1802.field_22025,class_1802.field_8556,class_1802.field_8475,
                class_1802.field_61341,class_1802.field_8062,class_1802.field_8825,class_1802.field_8406}) {
            int i = slot(item);
            if (i >= 0) return i;
        }
        return -1;
    }

    private boolean swap(int owner, int desired, int delay) {
        if (desired < 0 || (slotOwner >= 0 && slotOwner != owner)) return false;
        var inv = player.method_31548();
        int current = inv.method_67532();
        if (slotOwner == owner && current != activeSlot) { slotOwner = -1; return false; }
        if (slotOwner < 0) oldSlot = current;
        activeSlot = desired;
        slotOwner = owner;
        restoreAt = now()+delay;
        if (current != desired) inv.method_61496(desired);
        return true;
    }

    private void restoreSlot() {
        if (player != null && player == mc.field_1724 && player.method_31548().method_67532() == activeSlot)
            player.method_31548().method_61496(oldSlot);
        slotOwner = -1;
    }

    private void restoreYaw() {
        if (yawDelta != 0 && player != null && player == mc.field_1724)
            player.method_36456(player.method_36454()-yawDelta);
        rotation.drop(FLICK);
        yawDelta = 0;
    }

    // Vape HitFlick.normalizeAngle
    private float normalizeAngle(float angleDegrees) {
        float normalized = angleDegrees % 360.0f;
        if (normalized < 0.0f) {
            normalized += 360.0f;
        }
        return normalized;
    }

    private boolean roll(int percent) { return random.nextInt(100) < percent; }

    private boolean beforeAttack(class_1657 target) {
        long t=now();
        if (silentMove || shieldTarget>=0 || maceFollowup) return true;
        if (on[SELECT] && roll(cfg[SELECT][0])) {
            if (cfg[SELECT][1]==0 && player.method_24828() && target.field_6235>2) return true;
            if (cfg[SELECT][1]!=0 && mc.field_1690.field_1894.method_1434()) {
                if (target.field_6235>1 || t<selectResetAt) return true;
                selectResetAt=t+100;
            }
        }
        boolean falling = falling();
        if (on[MACE] && allowedItem(MACE,cfg[MACE][9]) && (cfg[MACE][2]==0 || falling)
                && slot(class_1802.field_49814)>=0 && target.method_6039() && cfg[MACE][3]!=0 && roll(cfg[MACE][4])
                && swap(MACE,axe(),200)) {
            maceFollowup=true;
            maceTarget=target.method_5628();
            maceAt=t+50;
        } else if (on[SHIELD] && !shieldAttacking && target.method_6039() && allowedItem(SHIELD,cfg[SHIELD][3])) {
            if (swap(SHIELD,axe(),cfg[SHIELD][0]*50)) {
                shieldTarget=target.method_5628();
                shieldAt=t+cfg[SHIELD][1]*50L;
                if (cfg[SHIELD][1]==0) shieldTick(t);
                return true;
            }
        } else if (on[MACE] && allowedItem(MACE,cfg[MACE][9]) && (cfg[MACE][2]==0 || falling))
            swap(MACE,bestMace(target),cfg[MACE][1]*50);
        if (on[WTAP] && releaseAt == 0 && !forwardReleased && mc.field_1690.field_1894.method_1434()
                && (cfg[WTAP][3] == 0 || target.field_6235 <= 0) && roll(cfg[WTAP][0])) {
            releaseAt = t + cfg[WTAP][1];
            handleForward(t);
        }
        if (on[FLICK] && yawDelta == 0 && t >= next[FLICK] && roll(cfg[FLICK][1])
                && (cfg[FLICK][6]==0 || target.field_6235<=1) && allowedItem(FLICK,cfg[FLICK][7]) && rotation.take(FLICK,true,false)) {
            float offset = cfg[FLICK][3]==0 ? 0 : (random.nextFloat()-.5f)*cfg[FLICK][4];
            yawDelta = normalizeAngle(cfg[FLICK][0]+offset);
            if (cfg[FLICK][5]!=0 && strafing()) {
                float signedAngle=wrap(yawDelta);
                if (Math.abs(signedAngle)>.001f && Math.abs(Math.abs(signedAngle)-180)>.001f
                        && (mc.field_1690.field_1913.method_1434() && signedAngle<0
                        || mc.field_1690.field_1849.method_1434() && signedAngle>0))
                    yawDelta=normalizeAngle(-signedAngle);
            }
            if (cfg[FLICK][8]!=0 && actionOwner<0) {
                startWindow(FLICK,0);
                if (actionOwner==FLICK) blinkTarget=target;
            }
            player.method_36456(player.method_36454()+yawDelta);
            // Keep the offset through a client movement update, even for frame-driven clicks.
            restoreYawAt = t + 55;
            next[FLICK] = t + cfg[FLICK][2];
        }
        return false;
    }

    private boolean rotateTo(int id,double x,double y,double z,float speed,boolean silent) {
        if (!rotation.take(id,silent,false)) return false;
        double dx=x-player.method_23317(),dz=z-player.method_23321();
        float yaw=(float)Math.toDegrees(Math.atan2(dz,dx))-90;
        float pitch=(float)-Math.toDegrees(Math.atan2(y-player.method_23320(),Math.hypot(dx,dz)));
        boolean previous=silent && rotation.tracking();
        rotation.acceleration(id==ANCHOR,id==ANCHOR || id==CRYSTAL,id==ANCHOR,id!=ANCHOR);
        rotation.steer(previous?rotation.yaw():player.method_36454(),previous?rotation.pitch():player.method_36455(),
            yaw,pitch,speed,sensitivity());
        if (!silent) {
            player.method_36456(rotation.yaw());
            player.method_36457(rotation.pitch());
        }
        return Math.abs(wrap(yaw-rotation.yaw()))<3 && Math.abs(pitch-rotation.pitch())<3;
    }

    private boolean falling() {
        return !player.method_24828() && player.method_18798().field_1351<0 && player.field_6017>=cfg[MACE][0]/10.0;
    }

    private void shieldTick(long t) {
        var target=crosshair();
        if (target==null || target.method_5628()!=shieldTarget || !target.method_6039() ||
                player.method_31548().method_67532()!=activeSlot || slotOwner!=SHIELD) {
            clear(SHIELD);
            return;
        }
        if (t<shieldAt) return;
        shieldTarget=-1;
        restoreAt=t+cfg[SHIELD][0]*50L;
        shieldAttacking=true;
        try {
            for(int i=0;i<1+cfg[SHIELD][2];i++) {
                mc.field_1761.method_2918(player,target);
                player.method_6104(class_1268.field_5808);
            }
            afterAttack();
        } finally { shieldAttacking=false; }
    }

    private boolean maceTick(long t) {
        if (cfg[MACE][12]!=0 || chestSlot>=0) armorTick();
        if (maceFollowup) {
            var target=crosshair();
            if (target==null || target.method_5628()!=maceTarget ||
                    player.method_31548().method_67532()!=activeSlot) { clear(MACE); return false; }
            if (t>=maceAt) {
                maceFollowup=false;
                if (swap(MACE,bestMace(target),cfg[MACE][1]*50)) {
                    mc.field_1761.method_2918(player,target);
                    player.method_6104(class_1268.field_5808);
                    afterAttack();
                }
            }
            return true;
        }
        int[] c=cfg[MACE];
        if (player.method_24828() || player.method_23318()>=player.field_5971) { maceReady=0; return false; }
        if (!allowedItem(MACE,c[9]) || slot(class_1802.field_49814)<0) return false;
        var target=crosshair();
        if (c[5]!=0) {
            var aim=closest(c[6]/10.0,180,0);
            if (aim!=null && !rotateTo(MACE,aim.method_23317(),aim.method_23320(),aim.method_23321(),14,c[14]!=0))
                return false;
            if (aim!=null && c[14]!=0 && player.method_5739(aim)<=3) target=aim;
        }
        if (c[7]==0 || target==null || t<maceReady || c[2]!=0 && !falling()) return false;
        if (player.field_6017<1.5 && player.method_7261(-between(c[8],c[15])/10f)<1) return false;
        attack(target);
        maceReady=t+50;
        return true;
    }

    private void afterAttack() {
        if (on[CRYSTAL] && !attacking) recordStrike(crosshair());
        if (on[REACH] && cfg[REACH][5]==0) extend=false;
        if (on[BLOCK] && cfg[BLOCK][6]==0) block();
    }

    private void block() {
        if (cfg[BLOCK][6]==3 && !allowedItem(BLOCK,1)) return;
        if (actionOwner==BLOCK || usePressed || now()<next[BLOCK] || cfg[BLOCK][2]!=0 && !mc.field_1690.field_1886.method_1434()) return;
        if (cfg[BLOCK][3]!=0 && mc.field_1690.field_1904.method_1434()) return;
        var target=closest(cfg[BLOCK][5]/10.0,cfg[BLOCK][4],0);
        if (target==null || cfg[BLOCK][6]==1 && target.field_6235<3 && player.field_6235==0) return;
        if (player.method_6079().method_31574(class_1802.field_8255)
                && !mc.field_1690.field_1904.method_1434() && !player.method_6115() && roll(cfg[BLOCK][1])) {
            mc.field_1761.method_2919(player,class_1268.field_5810);
            mc.field_1690.field_1904.method_23481(true);
            usePressed = true;
            unblockAt = now()+cfg[BLOCK][0];
        }
    }

    private void recordStrike(class_1657 target) {
        if (on[CRYSTAL] && target!=null && target.field_6235<=13) {
            lastStrike=target;
            strikeTicks=2;
        }
    }

    private void attack(class_1657 target) {
        if (attacking || player.method_6115() || beforeAttack(target)) return;
        attacking = true;
        try {
            mc.field_1761.method_2918(player,target);
            recordStrike(target);
            player.method_6104(class_1268.field_5808);
            afterAttack();
        } finally {
            attacking = false;
        }
    }

    private void handleForward(long t) {
        if (releaseAt != 0 && t >= releaseAt) {
            mc.field_1690.field_1894.method_23481(false);
            releaseAt = 0;
            forwardReleased = true;
            pressAt = t + cfg[WTAP][2];
        } else if (forwardReleased && t >= pressAt) clear(WTAP);
    }

    private void velocity(class_243 v) {
        if (jumpPressed || player.method_6059(class_1294.field_5913) || (v.field_1352 == 0 && v.field_1350 == 0) || v.field_1351 < 0
                || (cfg[JUMP][2] == 1 && crosshair() == null) || (cfg[JUMP][3] == 1 && player.method_5799())
                || mc.field_1690.field_1903.method_1434() || !roll(cfg[JUMP][0])) return;
        pendingJump = true;
        jumpExpiry = now()+250;
    }

    private void tick() {
        long t=now();
        if (yawDelta != 0 && t >= restoreYawAt) restoreYaw();
        if (on[WTAP]) handleForward(t);
        if (strikeTicks>0 && --strikeTicks==0) lastStrike=null;
        if (reachCooldown>0) --reachCooldown;
        if (actionOwner==FLICK && (!valid(blinkTarget) || ++blinkTicks>=7)
                || actionOwner==BLOCK && (t>=actionDeadline || lostBlockTarget())) flushActions();
        if (usePressed && t >= unblockAt) {
            restoreKey(mc.field_1690.field_1904);
            usePressed=false;
            next[BLOCK]=t+100;
        }
        if (shieldTarget>=0) { shieldTick(t); return; }
        if (silentMove) return;
        if (on[BLOCK] && cfg[BLOCK][6]!=0) block();
        if (jumpPressed) clear(JUMP);
        if (pendingJump && t > jumpExpiry) pendingJump=false;
        if (pendingJump && roll(between(cfg[JUMP][1],cfg[JUMP][4]))) {
            mc.field_1690.field_1903.method_23481(true);
            pendingJump=false;
            jumpPressed=true;
        }
        if (on[SPRINT]) {
            boolean shouldSprint = !player.field_5976 && (cfg[SPRINT][0]==0
                || !player.method_6059(class_1294.field_5905) || player.method_31549().field_7478);
            if (shouldSprint && !player.method_5624() && !mc.field_1690.field_1867.method_1434()) {
                mc.field_1690.field_1867.method_23481(true);
                sprintPressed=true;
            } else if (!shouldSprint && sprintPressed) clear(SPRINT);
        }
        if (yawDelta!=0) rotation.take(FLICK,false,false);
        if (on[ANCHOR] && cfg[ANCHOR][3]==0 && !anchorUsed && !boundDone) {
            if (cfg[ANCHOR][6]!=0 && !rotation.take(ANCHOR,cfg[ANCHOR][9]!=0,false)) return;
            if (slot(class_1802.field_23141)<0 || slot(class_1802.field_8801)<0) boundDone=true;
            else if (!onBlock()) {
                if (++anchorRetries>20) boundDone=true;
            } else {
                anchorUsed=true;
                if (!beginAnchor()) boundDone=true;
            }
        }
        if (anchor != null) { advanceAnchor(t); return; }
        if (player.method_6115()) return;
        if (on[CRYSTAL] && t >= next[CRYSTAL] && crystal(t)) return;
        if (on[MACE] && maceTick(t)) return;
        if (on[TRIGGER] && trigger(t)) return;
        if (on[AURA]) aura(t);
    }

    private void resetSelection() {
        selectTarget=-1;
        waitingFirst=missPending=false;
        selectLost=0;
        earlyTicks=0;
    }

    private boolean canBreakShield() {
        return on[SHIELD] && allowedItem(SHIELD,cfg[SHIELD][3]) && axe()>=0 ||
                on[MACE] && falling() && slot(class_1802.field_49814)>=0;
    }

    private boolean trigger(long t) {
        int[] c=cfg[TRIGGER];
        boolean justHurt=lastHurt<=0 && player.field_6235>0;
        lastHurt=player.field_6235;
        boolean down=mc.field_1690.field_1886.method_1434();
        if (!down && c[1]!=0) { triggerHeld=false; resetSelection(); hovered=-1; return false; }
        if (!allowedItem(TRIGGER,c[12]) || (c[6]!=0 && !player.method_24828() && player.method_18798().field_1351>=0)) return false;
        var target=crosshair();
        if (target!=null && c[2]!=0 && target.method_6039() && !canBreakShield()) target=null;
        if (down && !triggerHeld) {
            earlyTicks=roll(c[9])?2+random.nextInt(2):0;
            missPending=target!=null && roll(c[10]);
        }
        triggerHeld=down;
        if (waitingFirst && justHurt) waitingFirst=false;
        float offset=-between(c[7],c[8])/10f+earlyTicks;
        boolean ready=player.method_7261(offset)>=c[3]/100f && t>=next[TRIGGER];
        if (target==null) {
            hovered=-1;
            if (selectLost==0) selectLost=t;
            if (t-selectLost>=1000) resetSelection();
            if (missPending && !waitingFirst && ready) {
                player.method_6104(class_1268.field_5808);
                missPending=false;
                return true;
            }
            return false;
        }
        selectLost=0;
        int id=target.method_5628();
        if (c[4]!=0 && selectTarget!=id) { selectTarget=id; waitingFirst=!justHurt; }
        if (c[4]==0) waitingFirst=false;
        if (id!=hovered) {
            hovered=id;
            hoverStart=t;
            hoverDelay=between(c[0],Math.max(c[0],c[11]));
        }
        if (waitingFirst || !ready || t-hoverStart<hoverDelay) return false;
        attack(target);
        next[TRIGGER]=t+50;
        return true;
    }

    private float pitchProportionalScale,pitchIntegralScale,yawProportionalScale,yawIntegralScale;
    private float pitchIntegral,yawIntegral,managedYaw,managedPitch,yawStep,pitchStep;
    private boolean onTarget;
    private final long[] jitterAt=new long[3];
    private final double[] offsets=new double[3], goals=new double[3];

    private void randomizeGainFactors() {
        this.pitchProportionalScale = 0.85f + this.random.nextFloat() * 0.3f;
        this.pitchIntegralScale = 0.85f + this.random.nextFloat() * 0.3f;
        this.yawProportionalScale = 0.8f + this.random.nextFloat() * 0.4f;
        this.yawIntegralScale = 0.85f + this.random.nextFloat() * 0.3f;
    }

    private double jitter(int axis,long t,double min,double max) {
        if (t-jitterAt[axis]>=random.nextInt(100,1000)) {
            jitterAt[axis]=t;
            goals[axis]=random.nextDouble(min,max);
        }
        double step=.01+random.nextDouble()*.05;
        return offsets[axis]+=Math.clamp(goals[axis]-offsets[axis],-step,step);
    }

    static float auraSpeed(float setting,double distance) {
        double meanLog = 0.65;
        double stdDevLog = 0.25;
        double uniform1 = Math.random();
        double uniform2 = Math.random();
        if (uniform1 < 1.0E-4) {
            uniform1 = 1.0E-4;
        }
        double gaussian = Math.sqrt(-2.0 * Math.log(uniform1)) * Math.cos(Math.PI * 2 * uniform2);
        double multiplier = Math.exp(meanLog + stdDevLog * gaussian);
        multiplier = Math.max(1.4, Math.min(3.0, multiplier));
        return (float)(setting*multiplier*Math.min(1,distance/.8));
    }

    // Local rotation state, independent of the camera and of OneStep AimAssist.
    private boolean aligned(class_1657 target,int[] c,long t) {
        if (c[15]==0) return true;
        if (rotation.tracking()) {
            yawStep=wrap(rotation.yaw()-managedYaw);
            pitchStep=rotation.pitch()-managedPitch;
            managedYaw=wrap(rotation.yaw());
            managedPitch=rotation.pitch();
        }
        if (auraTarget<0 || !rotation.tracking()) {
            managedYaw=player.method_36454();
            managedPitch=player.method_36455();
        }
        if (auraTarget!=target.method_5628()) {
            randomizeGainFactors();
            pitchIntegral=yawIntegral=pitchStep=yawStep=0;
            onTarget=false;
            Arrays.fill(offsets,0);
            Arrays.fill(jitterAt,0);
        }
        var box=target.method_5829();
        double x=target.method_23317(), z=target.method_23321();
        if (c[16]!=0) {
            x=Math.clamp(player.method_23317(),box.field_1323,box.field_1320);
            z=Math.clamp(player.method_23321(),box.field_1321,box.field_1324);
        }
        var velocity=target.method_18798();
        var motion=player.method_18798();
        double horizontalTargetMotion=Math.hypot(velocity.field_1352,velocity.field_1350);
        double dx=x+jitter(0,t,-.15,.15)*(1+horizontalTargetMotion)-player.method_23317();
        double dz=z+jitter(2,t,-.15,.15)*(1+horizontalTargetMotion)-player.method_23321();
        double eye=player.method_23320(), dy=jitter(1,t,-.3,.25);
        double y=eye<box.field_1322 ? box.field_1322+dy*.5 : Math.min(eye,box.field_1325)-.275+dy;
        double distanceToTarget=player.method_5739(target);
        float yawError=wrap((float)Math.toDegrees(Math.atan2(dz,dx))-90-managedYaw);
        float pitchError=wrap((float)-Math.toDegrees(Math.atan2(y-eye,Math.hypot(dx,dz)))-managedPitch);
        float previousPitchStep=pitchStep, previousYawStep=yawStep;
        float integrationStep = 0.05f;
        boolean yawContinuingInSameDirection = Math.signum(yawError) == Math.signum(previousYawStep);
        double playerHorizontalSpeed = Math.sqrt(motion.field_1352 * motion.field_1352 + motion.field_1350 * motion.field_1350);
        float pitchProportionalGain = 0.45f * this.pitchProportionalScale;
        float pitchIntegralGain = 0.91f * this.pitchIntegralScale;
        float yawProportionalGain = (this.onTarget ? 0.05f : 0.1f) * this.yawProportionalScale;
        float yawIntegralGain = 0.33f * this.yawIntegralScale;
        double playerVerticalMotion = motion.field_1351;
        if (Math.abs(playerVerticalMotion) > 0.1) {
            pitchError *= (float)(1.0 + Math.random() * 0.32);
        }
        if (yawContinuingInSameDirection && Math.abs(yawError) < 20.0f) {
            yawProportionalGain *= 2.5f;
            previousYawStep *= (float)(1.0 + Math.min(horizontalTargetMotion + playerHorizontalSpeed, 0.25));
        }
        if (distanceToTarget < 0.8) {
            double distanceScale = distanceToTarget / 0.8;
            pitchError *= (float)(distanceScale * distanceScale);
            yawError *= (float)distanceScale;
        }
        float pitchControlError = pitchError - previousPitchStep
                + previousYawStep * integrationStep * (float)(Math.random() >= 0.5 ? -1 : 1);
        float yawControlError = yawError - previousYawStep;
        this.pitchIntegral += pitchControlError * integrationStep;
        this.yawIntegral += yawControlError * integrationStep;
        float pitchAdjustment = pitchProportionalGain * pitchControlError + pitchIntegralGain * this.pitchIntegral;
        float yawAdjustment = yawProportionalGain * yawControlError + yawIntegralGain * this.yawIntegral;
        if (Math.abs(yawError) > 120.0f) {
            this.yawIntegral = 0.0f;
            yawAdjustment = 0.0f;
        }
        float speed=auraSpeed(c[15]/10f,distanceToTarget);
        rotation.steer(managedYaw,managedPitch,managedYaw+yawError+yawAdjustment/3,
                managedPitch+pitchAdjustment,speed,sensitivity());
        double yaw=Math.toRadians(managedYaw), pitch=Math.toRadians(managedPitch);
        var start=player.method_33571();
        double length=distanceToTarget+2;
        var end=start.method_1031(-Math.sin(yaw)*Math.cos(pitch)*length,-Math.sin(pitch)*length,
            Math.cos(yaw)*Math.cos(pitch)*length);
        onTarget=box.method_992(start,end).isPresent();
        return onTarget;
    }

    private void aura(long t) {
        int[] c=cfg[AURA];
        if (c[11]!=0 && breakAllowed(AURA,18) && onBlock() && mc.field_1690.field_1886.method_1434()) {
            if (auraBreakStart==0) auraBreakStart=t;
            if (t-auraBreakStart>=c[12]) return;
        } else auraBreakStart=0;
        if (!allowedItem(AURA,c[13]) || c[4]!=0 && !mc.field_1690.field_1886.method_1434()) {
            auraTarget=-1;
            return;
        }
        double trackingRange=(c[0]+c[17])/10.0;
        var target=closest(trackingRange,c[1],c[7]);
        if (target==null) { auraTarget=-1; return; }
        int previous=c[6]==0 ? auraTarget : lastAuraHit;
        if (previous>=0) for (var e:level.method_18456()) {
            boolean same=e.method_5628()==previous;
            if ((c[6]==0 ? same : !same && target.method_5628()==previous) && player.method_5739(e)<=trackingRange
                    && Math.abs(wrap(facing(e)-player.method_36454()))<=c[1]*.5 && valid(e)) {
                target=e;
                break;
            }
        }
        if (c[5]!=0 && target.method_6039() && !canBreakShield()) return;
        if (!rotation.take(AURA,true,false)) {auraTarget=-1; return;}
        boolean ready=aligned(target,c,t);
        auraTarget=target.method_5628();
        if (!ready || player.method_5739(target)>c[0]/10.0 || t<next[AURA]) return;
        if (c[10]!=0) {
            boolean smash=player.method_23318()<player.field_5971 && player.field_6017>=1.5
                && (player.method_6047().method_31574(class_1802.field_49814)
                || on[MACE] && slot(class_1802.field_49814)>=0);
            if (!smash && player.method_7261(0)<1) return;
        } else if (player.method_7261(.5f)<c[2]/100f) return;
        lastAuraHit=auraTarget;
        next[AURA]=t+Math.max(c[3],c[10]!=0 ? 0 : 1000/Math.max(1,between(c[8],c[9])));
        attack(target);
    }

    private void use() {
        var hand=class_1268.field_5808;
        if (mc.field_1765 instanceof class_3965 hit && hit.method_17783()==class_239.class_240.field_1332
                && mc.field_1761.method_2896(player,hand,hit).method_23665()) {
            player.method_6104(hand);
        } else if (mc.field_1761.method_2919(player,hand).method_23665()) player.method_6104(hand);
    }

    // Modern-game branch of CrystalAura.calculateRawExplosionDamage.
    static float rawDamage(double normalizedDistance, float blockDensity) {
        if (normalizedDistance>1) return 0;
        double impact=(1.0-normalizedDistance)*blockDensity;
        return (float)((impact*impact+impact)/2.0*7.0*12.0+1.0);
    }

    static float reduceDamageByArmor(float damage,float armor,float armorToughness) {
        float toughnessScale=2.0f+armorToughness/4.0f;
        float effectiveArmor=Math.max(armor*.2f,Math.min(20.0f,armor-damage/toughnessScale));
        return damage*(1.0f-effectiveArmor/25.0f);
    }

    private V421Motion projection;
    private class_1511 predictedRemoval;
    private class_1657 lastStrike;
    private int strikeTicks;
    private class_243 projectedPosition;

    private float blockDensity(class_1657 entity,class_243 explosionPosition,class_243 at) {
        var bounds=entity.method_5829().method_989(at.field_1352-entity.method_23317(),
            at.field_1351-entity.method_23318(),at.field_1350-entity.method_23321());
        double minimumX=bounds.field_1323,minimumY=bounds.field_1322,minimumZ=bounds.field_1321;
        double maximumX=bounds.field_1320,maximumY=bounds.field_1325,maximumZ=bounds.field_1324;
        double xStep = 1.0 / ((maximumX - minimumX) * 2.0 + 1.0);
        double yStep = 1.0 / ((maximumY - minimumY) * 2.0 + 1.0);
        double zStep = 1.0 / ((maximumZ - minimumZ) * 2.0 + 1.0);
        double xOffset = (1.0 - Math.floor(1.0 / xStep) * xStep) / 2.0;
        double zOffset = (1.0 - Math.floor(1.0 / zStep) * zStep) / 2.0;
        if (!(xStep < 0.0 || yStep < 0.0 || zStep < 0.0)) {
            int unobstructedSamples = 0;
            int totalSamples = 0;
            for (double xFraction = 0.0; xFraction <= 1.0; xFraction += xStep) {
                for (double yFraction = 0.0; yFraction <= 1.0; yFraction += yStep) {
                    for (double zFraction = 0.0; zFraction <= 1.0; zFraction += zStep) {
                        double sampleX = minimumX+xFraction*(maximumX-minimumX);
                        double sampleY = minimumY+yFraction*(maximumY-minimumY);
                        double sampleZ = minimumZ+zFraction*(maximumZ-minimumZ);
                        var samplePoint = new class_243(sampleX + xOffset, sampleY, sampleZ + zOffset);
                        if (level.method_17742(new class_3959(samplePoint, explosionPosition, class_3959.class_3960.field_17558, class_3959.class_242.field_1348, entity)).method_17783()==class_239.class_240.field_1333) {
                            ++unobstructedSamples;
                        }
                        ++totalSamples;
                    }
                }
            }
            return (float)unobstructedSamples / (float)totalSamples;
        }
        return 0.0f;
    }

    // BlockPathPlanner with cleared input. Use Fabric's collision solver on a detached box.
    class_243 project(class_1657 target,boolean attacked,boolean placement) {
        double x=target.method_23317(),y=target.method_23318(),z=target.method_23321();
        double motionX=x-target.field_6038,motionY=y-target.field_5971,motionZ=z-target.field_5989;
        boolean ground=target.method_24828();
        if (attacked) {
            float attackVerticalVelocity = 0.4f;
            motionY = ground ? Math.min(0.4, motionY / 2.0 + (double)attackVerticalVelocity) : (double)attackVerticalVelocity;
            double playerDeltaX=player.method_23317()-x,playerDeltaZ=player.method_23321()-z;
            double horizontalDistance=Math.hypot(playerDeltaX,playerDeltaZ);
            if (placement && horizontalDistance>0) {
                motionX = motionX / 2.0 - playerDeltaX / horizontalDistance * 0.3;
                motionZ = motionZ / 2.0 - playerDeltaZ / horizontalDistance * 0.3;
            }
        }
        if (projection==null || projection.source!=target || projection.world!=level)
            projection=new V421Motion(level,target);
        return projection.simulate(motionX,motionY,motionZ);
    }

    private float explosionDamage(class_1657 target,class_243 pos) {
        var base=new class_243(target.method_23317(),target.method_23318(),target.method_23321());
        if (target!=player && projectedPosition!=null) base=projectedPosition;
        double distance=base.method_1022(pos)/12.0;
        return distance>1 ? 0 : rawDamage(distance,blockDensity(target,pos,base));
    }

    private boolean acceptable(class_243 pos,class_1657 target) {
        int[] c=cfg[CRYSTAL];
        float damage=reduceDamageByArmor(explosionDamage(player,pos),player.method_6096(),
            (float)player.method_45325(class_5134.field_23725));
        int protection=0;
        for (var part:new class_1304[]{class_1304.field_6169,class_1304.field_6174,class_1304.field_6172,class_1304.field_6166}) {
            var enchantments=player.method_6118(part).method_58657();
            for (var entry:enchantments.method_57534()) {
                String key=entry.method_55840();
                if ("minecraft:protection".equals(key)) protection+=enchantments.method_57536(entry);
                if ("minecraft:blast_protection".equals(key)) protection+=2*enchantments.method_57536(entry);
            }
        }
        damage*=1-Math.min(20,protection)/25f;
        if (damage>c[5] || c[4]!=0 && damage>=player.method_6032()+player.method_6067()) return false;
        return c[2]==1 || c[8]==0 || target!=null && explosionDamage(target,pos)/85f>=c[8]/100f;
    }

    // CrystalAuraPlacementSubModule.findAction / findActionAtYLevel.
    private class_3965 crystalBase(class_1657 target,double range) {
        var p=project(target,cfg[CRYSTAL][9]!=0 && lastStrike==target,true);
        var future=target.method_5829().method_989(p.field_1352-target.method_23317(),
            p.field_1351-target.method_23318(),p.field_1350-target.method_23321());
        double px=player.method_23317(), pz=player.method_23321();
        int bx=(int)Math.floor(px), bz=(int)Math.floor(pz), by=(int)Math.floor(player.method_23318());
        double tx=target.method_23317()-px, tz=target.method_23321()-pz;
        boolean close=player.method_5739(target)<=1.75;
        var eye=player.method_33571();
        int radius=(int)range;
        for (int y=by;y<=by+1;y++) {
            for (int pass=0;pass<(close?1:2);pass++) {
                for (int x=bx-radius;x<=bx+radius;x++) for (int z=bz-radius;z<=bz+radius;z++) {
                    if (x==bx && z==bz) continue;
                    if (!close && (tx*(x-px)+tz*(z-pz)<0)!=(pass==1)) continue;
                    var pos=new class_2338(x,y,z);
                    var state=level.method_8320(pos);
                    if (!state.method_27852(class_2246.field_10540) && !state.method_27852(class_2246.field_9987)) continue;
                    var top=new class_243(x+.5,y+1,z+.5);
                    if (eye.method_1022(top)>range || !level.method_8320(pos.method_10084()).method_26215()) continue;
                    float yaw=(float)Math.toDegrees(Math.atan2(z+.5-pz,x+.5-px))-90;
                    if (Math.abs(wrap(yaw-player.method_36454()))>cfg[CRYSTAL][7]*.5) continue;
                    var space=new class_238(x,y+1,z,x+1,y+3,z+1);
                    if (future.method_994(space) || !level.method_8335(null,space).isEmpty()) continue;
                    var hit=level.method_17742(new class_3959(eye,top.method_1031(0,-.001,0),
                        class_3959.class_3960.field_17558,class_3959.class_242.field_1348,player));
                    if (hit.method_17783()==class_239.class_240.field_1332 && pos.equals(hit.method_17777())
                            && acceptable(top,target)) return hit;
                }
            }
        }
        return null;
    }

    private boolean crystal(long t) {
        if (cfg[CRYSTAL][2] == 1 && !mc.field_1690.field_1904.method_1434()) return false;
        if (player.method_6032() <= cfg[CRYSTAL][3]) return false;
        int[] c=cfg[CRYSTAL];
        var target=closest(c[0]/10.0+6,c[7],c[10]);
        if (target==null && c[2]==0) return false;
        boolean attacked=target!=null && c[9]!=0 && lastStrike==target;
        projectedPosition=target==null ? null : project(target,attacked,false);
        class_1511 best = null;
        double range=cfg[CRYSTAL][0]/10.0;
        for (var entity : level.method_18112()) {
            if (!(entity instanceof class_1511 candidate) || !candidate.method_5805()) continue;
            if (c[2]==1 && (!(mc.field_1765 instanceof class_3966 pointed) || pointed.method_17782()!=candidate)) continue;
            double distance=player.method_5739(candidate);
            if (distance<=range && player.method_6057(candidate)
                    && Math.abs(wrap(facing(candidate)-player.method_36454()))<=c[7]*.5
                    && acceptable(new class_243(candidate.method_23317(),candidate.method_23318(),candidate.method_23321()),target)) {
                best=candidate;
                range=distance;
            }
        }
        if (best != null) {
            if (!rotation.take(CRYSTAL,true,false)) return false;
            if (c[2]==0 && c[13]>0 && !rotateTo(CRYSTAL,best.method_23317(),best.method_23318()+1,best.method_23321(),c[13]/10f,true))
                return true;
            mc.field_1761.method_2918(player,best);
            player.method_6104(class_1268.field_5808);
            if (c[14]==2 && !mc.method_1542()) predictedRemoval=best;
            if (c[14]==1 && target!=null) {
                var point=new class_243(best.method_23317(),best.method_23318(),best.method_23321());
                var base=class_2338.method_49637(point.field_1352,point.field_1351-.5,point.field_1350);
                var state=level.method_8320(base);
                if ((state.method_27852(class_2246.field_10540) || state.method_27852(class_2246.field_9987))
                        && explosionDamage(target,point)/85f>=c[15]/100f
                        && swap(CRYSTAL,slot(class_1802.field_8301),100)) {
                    var hit=new class_3965(point,class_2350.field_11036,base,false);
                    if (mc.field_1761.method_2896(player,class_1268.field_5808,hit).method_23665())
                        player.method_6104(class_1268.field_5808);
                }
            }
        } else {
            var hit=c[2]==0 && target!=null && slot(class_1802.field_8301)>=0 ? crystalBase(target,range) : null;
            if (hit==null) {
                if (!(mc.field_1765 instanceof class_3965 pointed) || !onBlock()) return false;
                var pointedState=level.method_8320(pointed.method_17777());
                if (c[2]==0 && (pointedState.method_27852(class_2246.field_10540)
                        || pointedState.method_27852(class_2246.field_9987))) return false;
                hit=pointed;
            }
            var state=level.method_8320(hit.method_17777());
            boolean base=state.method_27852(class_2246.field_10540) || state.method_27852(class_2246.field_9987);
            if (!base && c[6]==0) return false;
            var pos=base ? hit.method_17777() : hit.method_17777().method_10093(hit.method_17780());
            var center=class_243.method_24953(pos).method_1031(0,.5,0);
            if (player.method_33571().method_1022(center)>range || !acceptable(center,target)
                    || !rotation.take(CRYSTAL,true,false)) return false;
            if (c[2]==0 && c[13]>0 && !rotateTo(CRYSTAL,center.field_1352,center.field_1351,center.field_1350,c[13]/10f,true))
                return true;
            if (!swap(CRYSTAL,slot(base?class_1802.field_8301:class_1802.field_8281),100)) return false;
            if (!mc.field_1761.method_2896(player,class_1268.field_5808,hit).method_23665()) return false;
            player.method_6104(class_1268.field_5808);
        }
        next[CRYSTAL]=t+c[1]+between(c[11],c[12]);
        return true;
    }

    private int anchorRetries,anchorWait,anchorSlot;
    private boolean anchorConfirmed;

    private int anchorDelay() {
        return between(cfg[ANCHOR][0],cfg[ANCHOR][1]);
    }

    private int explosionSlot(int[] c) {
        if (c[10]==0) return c[8]==0 ? anchorSlot : c[8]-1;
        for (int i=0;i<9;i++) {
            var stack=player.method_31548().method_5438(i);
            if (switch(c[11]) {
                case 4 -> matches(entries[ANCHOR],i);
                case 0 -> stack.method_31574(class_1802.field_8288);
                case 1 -> stack.method_31574(class_1802.field_49814);
                case 2 -> stack.method_7909().method_7876().endsWith("_sword");
                default -> stack.method_7909().method_7876().endsWith("_axe");
            }) return i;
        }
        return anchorSlot;
    }

    private boolean beginAnchor() {
        if (anchor!=null) return true;
        boolean bind=cfg[ANCHOR][3]==0;
        if ((!bind && !player.method_6047().method_31574(class_1802.field_23141))
                || !onBlock() || slot(class_1802.field_8801)<0) return false;
        if (cfg[ANCHOR][6]!=0 && !rotation.take(ANCHOR,cfg[ANCHOR][9]!=0,false)) return false;
        placement=(class_3965)mc.field_1765;
        var pos=placement.method_17777();
        boolean existing=level.method_8320(pos).method_27852(class_2246.field_23152);
        anchorSlot=bind ? slot(class_1802.field_23141) : player.method_31548().method_67532();
        if (!swap(ANCHOR,anchorSlot,4000)) return false;
        anchor=existing ? pos : pos.method_10093(placement.method_17780());
        anchorTimeout=now()+3500;
        anchorRetries=anchorWait=0;
        anchorConfirmed=existing;
        next[ANCHOR]=existing ? now()+anchorDelay() : 0;
        if (bind && !existing) use();
        return true;
    }

    private void finishAnchor() {
        clear(ANCHOR);
        boundDone=cfg[ANCHOR][3]==0;
    }

    private void advanceAnchor(long t) {
        if (t>anchorTimeout || slotOwner!=ANCHOR || player.method_31548().method_67532()!=activeSlot) {
            finishAnchor();
            return;
        }
        if (cfg[ANCHOR][6]!=0 && !rotation.take(ANCHOR,cfg[ANCHOR][9]!=0,false)) return;
        if (t<next[ANCHOR]) return;
        var c=cfg[ANCHOR];
        var center=class_243.method_24953(anchor);
        if (center.method_1022(player.method_33571())>player.method_55754()+.8) { finishAnchor(); return; }
        var state=level.method_8320(anchor);
        if (replacing) {
            if (state.method_27852(class_2246.field_23152)) return;
            if (!swap(ANCHOR,slot(class_1802.field_23141),4000)) { finishAnchor(); return; }
            mc.field_1761.method_2896(player,class_1268.field_5808,placement);
            replacing=false;
            anchorSecond=true;
            anchorConfirmed=false;
            anchorWait=0;
            next[ANCHOR]=0;
            return;
        }
        if (!state.method_27852(class_2246.field_23152)) {
            if (++anchorWait<=4) return;
            if (c[3]!=0 || anchorConfirmed || ++anchorRetries>4) { finishAnchor(); return; }
            anchorWait=0;
            mc.field_1761.method_2896(player,class_1268.field_5808,placement);
            return;
        }
        if (!anchorConfirmed) {
            anchorConfirmed=true;
            next[ANCHOR]=t+anchorDelay();
            if (next[ANCHOR]>t) return;
        }
        if (c[5]!=0 && !coverPlaced) {
            if (!anchorCover) {
                var dir=class_2350.method_10142(player.method_23317()-center.field_1352,0,player.method_23321()-center.field_1350);
                cover=anchor.method_10093(dir);
                var base=cover.method_10074();
                if (!level.method_8320(cover).method_45474() || level.method_8320(base).method_45474()
                    || !swap(ANCHOR,slot(class_1802.field_8801),4000)) { finishAnchor(); return; }
                var top=new class_3965(class_243.method_24953(base).method_1031(0,.5,0),class_2350.field_11036,base,false);
                mc.field_1761.method_2896(player,class_1268.field_5808,top);
                anchorCover=true;
                next[ANCHOR]=t+Math.max(50,anchorDelay());
                return;
            }
            if (level.method_8320(cover).method_45474()) return;
            coverPlaced=true;
        }
        class_3965 hit=onBlock() ? (class_3965)mc.field_1765 : null;
        if (hit==null || !anchor.equals(hit.method_17777())) {
            if (c[6]==0) return;
            if (!rotateTo(ANCHOR,center.field_1352,center.field_1351+.3,center.field_1350,c[7]/10f,c[9]!=0)
                    || c[9]==0) return;
            hit=level.method_17742(new class_3959(player.method_33571(),center,
                class_3959.class_3960.field_17558,class_3959.class_242.field_1348,player));
            if (hit.method_17783()!=class_239.class_240.field_1332 || !anchor.equals(hit.method_17777())) return;
        }
        if (state.method_11654(class_4969.field_23153)==0) {
            if (!swap(ANCHOR,slot(class_1802.field_8801),4000)) { finishAnchor(); return; }
            if (mc.field_1761.method_2896(player,class_1268.field_5808,hit).method_23665())
                player.method_6104(class_1268.field_5808);
            next[ANCHOR]=t+anchorDelay();
        } else {
            if (c[2]!=0 && !anchorSecond && !player.method_6079().method_31574(class_1802.field_8801)) {
                int slot=explosionSlot(c);
                if (player.method_31548().method_5438(slot).method_31574(class_1802.field_8801)
                        || !swap(ANCHOR,slot,4000)) { finishAnchor(); return; }
                if (!mc.field_1761.method_2896(player,class_1268.field_5808,hit).method_23665()) { finishAnchor(); return; }
                player.method_6104(class_1268.field_5808);
                if (c[4]!=0 && !placement.method_17777().equals(anchor)) {
                    replacing=true;
                    next[ANCHOR]=t+anchorDelay();
                    return;
                }
            }
            finishAnchor();
        }
    }

    private void releaseMovement() {
        if (!silentMove) return;
        var k=mc.field_1690;
        var keys=new class_304[]{k.field_1894,k.field_1881,k.field_1913,k.field_1849};
        for (int i=0;i<keys.length;i++) if (movement[i]) restoreKey(keys[i]);
        silentMove=false;
    }

    private void closeInventory() {
        releaseMovement(); silentAt=0;
        if (inventoryOpened && mc.field_1755 == openedScreen && player == mc.field_1724 && mc.field_1755 != null)
            mc.field_1755.method_25419();
        inventoryOpened = false;
        openedScreen = null;
    }

    // AutoTotem.computeDelay, using OneStep's two persisted endpoints.
    private double computeDelay() {
        double min = Math.min(cfg[TOTEM][0],cfg[TOTEM][1]);
        double max = Math.max(cfg[TOTEM][0],cfg[TOTEM][1]);
        if (cfg[TOTEM][6]==0) return min + random.nextDouble()*(max-min);
        double range = Math.max(1.0, max - min);
        double center = min + range * 0.5;
        double stdDev = Math.max(1.0, range / 4.0);
        double result = center + this.random.nextGaussian() * stdDev;
        result = Math.max(min, Math.min(max, result));
        if (this.random.nextDouble() < 0.18) {
            double extraMin = Math.max(120.0, range * 1.25);
            double extraMax = Math.max(350.0, range * 3.25);
            result += extraMin + (extraMax - extraMin) * this.random.nextDouble();
        }
        return result;
    }

    private void totem() {
        var c=cfg[TOTEM];
        totemCount=player.method_6079().method_31574(class_1802.field_8288)?1:0;
        for (int i=0;i<36;i++) if (player.method_31548().method_5438(i).method_31574(class_1802.field_8288)) ++totemCount;
        if (silentMove && (mc.field_1755!=null || c[8]==0 || c[5]!=0)) releaseMovement();
        if (player.field_7512 != player.field_7498 || !player.field_7512.method_34255().method_7960()
                || (mc.field_1755 != null && !(mc.field_1755 instanceof class_490))) {
            releaseMovement();
            silentAt=next[TOTEM]=0;
            return;
        }
        if (player.method_6079().method_31574(class_1802.field_8288)) {
            closeInventory();
            next[TOTEM]=0;
            return;
        }
        int source=-1, count=0;
        for (int i=9;i<=44;i++) {
            int invSlot=i>=36 ? i-36 : i;
            if (!player.method_31548().method_5438(invSlot).method_31574(class_1802.field_8288)) continue;
            if (cfg[TOTEM][3]==0) { source=i; break; }
            if (random.nextInt(++count)==0) source=i;
        }
        if (source<0) { closeInventory(); next[TOTEM]=0; return; }
        if (mc.field_1755 == null) {
            if (c[2]==0 || c[5]!=0) { releaseMovement(); return; }
            if (c[8]!=0) {
                if (silentAt==0) silentAt=now()+between(c[9],c[10]);
                if (now()<silentAt) return;
                var k=mc.field_1690;
                var keys=new class_304[]{k.field_1894,k.field_1881,k.field_1913,k.field_1849};
                for (int i=0;i<keys.length;i++) {
                    if (!silentMove) movement[i]=keys[i].method_1434();
                    keys[i].method_23481(false);
                }
                silentMove=true;
            } else {
                if (now()<next[TOTEM]) return;
                openedScreen=new class_490(player);
                mc.method_1507((class_490)openedScreen);
                inventoryOpened=mc.field_1755 == openedScreen;
                next[TOTEM]=0;
                return;
            }
        }
        if (next[TOTEM] == 0) next[TOTEM]=now()+(long)computeDelay();
        if (now() < next[TOTEM]) return;
        mc.field_1761.method_2906(player.field_7512.field_7763,source,40,class_1713.field_7791,player);
        next[TOTEM]=now()+300;
        if (c[4]==0) { inventoryOpened=false; openedScreen=null; }
        closeInventory();
    }
}
