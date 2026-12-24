package net.minecraft;
import java.lang.reflect.*;
import java.util.*;
import net.onestep.hybrid.WorldBridge;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientTickEvents;

public final class ShieldBreakerBridgeTest {
    static int checks;
    static Field f(String name) throws Exception { Field f=WorldBridge.class.getDeclaredField(name);f.setAccessible(true);return f; }
    static void set(Object b,String name,Object value) throws Exception {f(name).set(b,value);}
    static Method m(Class<?> type,String name,Class<?>... args) throws Exception {Method m=type.getDeclaredMethod(name,args);m.setAccessible(true);return m;}
    static Field member(Class<?> type,String name) throws Exception {Field f=type.getDeclaredField(name);f.setAccessible(true);return f;}
    static void check(boolean value,String why) {++checks;if(!value)throw new AssertionError(why);}
    static final Object ROCKET = class_1802.field_8639;
    static String[] bindings;
    static class Bridge extends WorldBridge {
        int preHitSlot, original=-1, selected=-1;
        boolean returnPending;
        void restore() {
            class_310 c=class_310.field_1700;
            if (selected>=0 && c.field_1724.inv.slot==selected) {
                c.field_1724.inv.slot=original;
                try { c.field_1761.sync(); } catch (IllegalStateException ignored) {}
            }
            selected=original=-1;returnPending=false;
        }
        boolean allowed=true,filter=true,owned;
        int returnDelay=50;boolean back=true;
        long generation=1,manual;
        Bridge() throws Exception {super(ShieldBreakerBridgeTest.class.getClassLoader(),12111,bindings);inject(this);}
        @Override protected long shieldService(int op,Object p,Object w,Object e,long generation) {
            if(!allowed || generation!=this.generation)return op==3?-1:0;
            if(op==0)return e==null || filter?1:0;
            if(op==3)return manual;
            return 0;
        }
        @Override protected long triggerService(int op,Object p,Object w,Object e,int value,long epoch) {
            if(op==4){returnPending=selected>=0;return 1;}
            if(op==5){owned=false;if(selected>=0 && !returnPending)restore();return 1;}
            if(op==7)return selected==value && preHitSlot>0 ? 1:0;
            if(op==12){
                Inventory inv=((class_1657)p).inv;
                if(inv.stack(inv.slot).item!=ROCKET || value!=preHitSlot)return -1;
                int pick=value-1;
                if(!(inv.stack(pick).item instanceof Sword)){
                    for(pick=0;pick<9 && !(inv.stack(pick).item instanceof Sword);pick++){}
                    if(pick==9)return -1;
                }
                original=inv.slot;selected=inv.slot=pick;
                try {class_310.field_1700.field_1761.sync();}
                catch(IllegalStateException failure){restore();throw failure;}
                return pick;
            }
            if(!allowed)return op==8?-1:0;
            if(op==0)return filter?1:0;
            if(op==1){owned=true;return 1;}
            if(op==8)return manual;
            if(op==11)return preHitSlot;
            return -1;
        }
    }
    static void inject(Bridge b) throws Exception {
        boolean[] prepared=(boolean[])f("prepared").get(b);prepared[4]=prepared[9]=true;
        set(b,"shieldSync",m(class_636.class,"sync"));
        set(b,"triggerLiving",class_1309.class);set(b,"triggerPlayerType",class_1657.class);
        set(b,"triggerMob",Mob.class);set(b,"triggerAnimal",Animal.class);set(b,"triggerAxe",Axe.class);set(b,"triggerSword",Sword.class);
        set(b,"triggerHitType",class_3966.class);set(b,"triggerCrosshair",member(class_310.class,"field_1765"));set(b,"triggerHitEntity",member(class_3966.class,"entity"));
        set(b,"triggerSelected",member(Inventory.class,"slot"));set(b,"triggerFall",member(class_1297.class,"fall"));set(b,"triggerTicks",member(class_1309.class,"ticks"));
        set(b,"triggerYaw",member(class_1297.class,"yaw"));set(b,"triggerPos",member(class_1297.class,"pos"));
        set(b,"triggerX",member(Vec.class,"x"));set(b,"triggerZ",member(Vec.class,"z"));
        set(b,"triggerAlive",m(class_1297.class,"alive"));set(b,"triggerInvisible",m(class_1297.class,"invisible"));
        set(b,"triggerUsing",m(class_1309.class,"using"));set(b,"triggerInventory",m(class_1657.class,"inventory"));
        set(b,"triggerStack",m(Inventory.class,"stack",int.class));set(b,"triggerEmpty",m(Stack.class,"empty"));set(b,"triggerItem",m(Stack.class,"item"));
        set(b,"triggerCooldown",m(class_1309.class,"cooldown",float.class));set(b,"triggerGround",m(class_1297.class,"ground"));
        set(b,"triggerCooldowns",m(class_1657.class,"cooldowns"));set(b,"triggerIsCooling",m(Cooldowns.class,"cooling",Stack.class));
        for(String name:new String[]{"triggerWater","triggerSwimming","triggerFlying","triggerClimbing","triggerRiding","triggerSprinting"})set(b,name,m(class_1297.class,"no"));
        set(b,"triggerBlind",m(class_1309.class,"blind",Object.class));set(b,"triggerBlindness",new Object());
        set(b,"triggerBlocking",m(class_1309.class,"blocking"));set(b,"triggerId",m(class_1297.class,"id"));
        set(b,"triggerCamera",m(class_310.class,"camera"));set(b,"triggerBlockRange",m(class_1657.class,"range"));set(b,"triggerEntityRange",m(class_1657.class,"range"));
        set(b,"triggerPick",m(class_746.class,"pick",class_1297.class,double.class,double.class,float.class));
        set(b,"triggerAttack",m(class_636.class,"attack",class_1657.class,class_1297.class));set(b,"triggerSwing",m(class_1657.class,"swing",Object.class));set(b,"triggerHand",new Object());
        set(b,"triggerSimulationPrepared",true);set(b,"triggerMouse",member(class_310.class,"mouse"));set(b,"triggerMouseLeft",member(Mouse.class,"left"));
        set(b,"triggerBindings",member(Binding.class,"all"));set(b,"triggerBindingPressed",member(Binding.class,"pressed"));set(b,"triggerBindingCount",member(Binding.class,"queued"));
        set(b,"triggerBindingKey",member(Binding.class,"key"));set(b,"triggerKeyCode",m(Key.class,"code"));set(b,"triggerKeyCategory",m(Key.class,"category"));set(b,"triggerMouseKeyType",Key.MOUSE);
        Constructor<?> ctor=Input.class.getDeclaredConstructor(int.class,int.class);ctor.setAccessible(true);set(b,"triggerMouseInputConstructor",ctor);
        set(b,"triggerMouseCallback",m(Mouse.class,"callback",long.class,Input.class,int.class));
        set(b,"triggerGlfwMouse",m(InputApi.class,"poll",long.class,int.class));
        set(b,"triggerGetWindow",m(class_310.class,"window"));set(b,"triggerGetHandle",m(Window.class,"handle"));
        Method hook=WorldBridge.class.getDeclaredMethod("prepareTickLifecycle");hook.setAccessible(true);hook.invoke(b);
    }
    static class_310 setup() {
        ClientTickEvents.START_CLIENT_TICK.clear();Binding.all.clear();Binding.all.put("attack",new Binding());Binding.all.put("other",new Binding());
        class_310 c=new class_310();class_310.field_1700=c;
        c.field_1724.inv.stacks[0]=new Stack(new Sword());c.field_1724.inv.stacks[3]=new Stack(new Axe());
        class_1657 e=new class_1657();e.pos=new Vec(0,2);e.yaw=180;e.blocking=true;
        c.field_1765=new class_3966(e);c.fresh=e;return c;
    }
    static void publish(Bridge b) throws Exception {b.tickShield(true,b.generation,3,b.returnDelay,b.back);}
    static void step(Bridge b) throws Exception {publish(b);ClientTickEvents.fire(class_310.field_1700);}
    static void recover(class_310 c){c.field_1724.cd=1;c.field_1724.ticks+=40;}
    static void trigger(Bridge b) throws Exception {b.tickTrigger(true,1,b.manual,.98f,.98f,0,0,1,0,false,true,false);}
    static void completeSwap(Bridge b,class_310 c) throws Exception {
        check(c.field_1761.attacks==0 && b.selected>=0,"preparation selects without attacking");
        ++c.field_1724.ticks;
        f("triggerNotBefore").setLong(b,1);
        trigger(b);ClientTickEvents.fire(c);
        check(b.returnPending && c.field_1724.inv.slot==b.selected,"sword held through attack tick");
        b.restore();
    }
    public static void main(String[] args) throws Exception {
        bindings=new String[args.length*2];
        for (int i=0; i<args.length; i++) bindings[2*i]=bindings[2*i+1]=args[i];
        // 1. Never breaks shield without user clicking.
        class_310 c=setup();Bridge b=new Bridge();
        for(int i=0;i<5;i++){++c.field_1724.ticks;step(b);}
        check(c.field_1761.attacks==0 && c.field_1761.syncs==0 && c.field_1724.inv.slot==0,"never auto-attacks or swaps without click");

        // 2. Manual click swaps locally (zero sync in WndProc), holds across click tick, restores on next START_CLIENT_TICK after returnDelay.
        b.returnDelay=0;publish(b);
        check(b.prepareShieldManual(),"manual click prepares axe");
        check(c.field_1724.inv.slot==3 && c.field_1761.syncs==0,"local swap only in WndProc (no Post packet)");
        ClientTickEvents.fire(c); // Same tick as click: must wait for handleInputEvents/attackEntity!
        check(c.field_1724.inv.slot==3 && c.field_1761.syncs==0,"does not restore before attack tick executes");
        ++c.field_1724.ticks;ClientTickEvents.fire(c); // Next START_CLIENT_TICK
        check(c.field_1724.inv.slot==0 && c.field_1761.syncs==1,"restores original slot on next START_CLIENT_TICK");

        // 3. Return delay respected across ticks.
        c=setup();b=new Bridge();b.returnDelay=60;publish(b);
        check(b.prepareShieldManual(),"manual click with 60ms delay");
        ++c.field_1724.ticks;ClientTickEvents.fire(c);
        check(c.field_1724.inv.slot==3,"holds axe before returnDelay elapses");
        Thread.sleep(75);
        ++c.field_1724.ticks;ClientTickEvents.fire(c);
        check(c.field_1724.inv.slot==0 && c.field_1761.syncs==1,"restores after returnDelay on tick");

        // 4. Switch Back off keeps axe.
        c=setup();b=new Bridge();b.back=false;publish(b);
        check(b.prepareShieldManual() && c.field_1724.inv.slot==3,"swaps to axe with switchBack off");
        Thread.sleep(70);++c.field_1724.ticks;ClientTickEvents.fire(c);
        check(c.field_1724.inv.slot==3 && c.field_1761.syncs==0,"switchBack off keeps axe");

        // 5. Render-frame cancelShield defers restore to START_CLIENT_TICK (never sends Post sync).
        c=setup();b=new Bridge();b.returnDelay=200;publish(b);
        check(b.prepareShieldManual(),"prepare before cancel");
        b.cancelShield();
        check(c.field_1724.inv.slot==3 && c.field_1761.syncs==0,"cancelShield in render frame defers sync");
        ++c.field_1724.ticks;ClientTickEvents.fire(c);
        check(c.field_1724.inv.slot==0 && c.field_1761.syncs==1,"deferred restore runs on next START_CLIENT_TICK");

        // 6. Already holding axe or missing axe returns false.
        c=setup();b=new Bridge();c.field_1724.inv.slot=3;publish(b);
        check(!b.prepareShieldManual(),"already holding axe needs no swap");
        c=setup();b=new Bridge();c.field_1724.inv.stacks[3]=new Stack(null);publish(b);
        check(!b.prepareShieldManual() && c.field_1724.inv.slot==0,"no axe in hotbar");

        // 7. Guards: facing, filter, using, missing target, invisible.
        for(int invalid=0;invalid<5;invalid++) {
            c=setup();b=new Bridge();
            if(invalid==0)((class_1657)c.fresh).yaw=0;
            if(invalid==1)b.filter=false;
            if(invalid==2)c.field_1724.using=true;
            if(invalid==3)c.fresh=null;
            if(invalid==4)((class_1657)c.fresh).invisible=true;
            publish(b);check(!b.prepareShieldManual() && c.field_1724.inv.slot==0,"guard "+invalid);
        }

        // 8. Manual slot override & world change never overwrite new selection.
        c=setup();b=new Bridge();b.returnDelay=0;publish(b);
        check(b.prepareShieldManual(),"prepare for manual override");
        c.field_1724.inv.slot=5;++c.field_1724.ticks;ClientTickEvents.fire(c);
        check(c.field_1724.inv.slot==5 && c.field_1761.syncs==0,"manual slot change is never overwritten");

        c=setup();b=new Bridge();b.returnDelay=0;publish(b);
        check(b.prepareShieldManual(),"prepare for world change");
        c.field_1724=new class_746();c.field_1687=new class_638();++c.field_1724.ticks;ClientTickEvents.fire(c);
        check(c.field_1724.inv.slot==0 && c.field_1761.syncs==0,"new world/player never receives old restore");

        // 9. Triggerbot integration when Triggerbot is active.
        c=setup();b=new Bridge();b.returnDelay=0;publish(b);trigger(b);ClientTickEvents.fire(c);
        check(c.field_1724.inv.slot==3 && c.field_1761.attacks==0,"Triggerbot prepares axe");
        ++c.field_1724.ticks; // Slot sync reset the local charge. Do not refill it.
        f("triggerNotBefore").setLong(b,1);publish(b);trigger(b);ClientTickEvents.fire(c);
        check(c.field_1761.attacks==1 && c.field_1761.slots.equals(List.of(3)),"Triggerbot attacks once with axe");
        ++c.field_1724.ticks;ClientTickEvents.fire(c);
        check(c.field_1724.inv.slot==0,"Triggerbot attack restores slot on next tick");

        c=setup();b=new Bridge();c.field_1724.inv.slot=3;publish(b);
        b.tickTrigger(true,1,b.manual,.98f,.98f,0,0,2,0,false,true,false);
        ClientTickEvents.fire(c);
        check(c.field_1761.slots.equals(List.of(3)) && c.field_1761.syncs==0,"already held axe attacks without swapping");

        for (int change=0;change<3;change++) {
            c=setup();b=new Bridge();publish(b);trigger(b);ClientTickEvents.fire(c);
            if (change==0) ((class_1657)c.fresh).blocking=false;
            if (change==1) c.field_1724.inv.slot=5;
            if (change==2) ++b.manual;
            ++c.field_1724.ticks;f("triggerNotBefore").setLong(b,1);
            publish(b);trigger(b);ClientTickEvents.fire(c);
            ++c.field_1724.ticks;ClientTickEvents.fire(c); // Deferred restoration.
            check(c.field_1761.attacks==0 && c.field_1724.inv.slot==(change==1?5:0),
                "cancel prepared axe on shield, slot or manual input change "+change);
        }

        // 10. Triggerbot cancellation defers restore to START_CLIENT_TICK.
        c=setup();b=new Bridge();publish(b);trigger(b);ClientTickEvents.fire(c);
        int syncsBeforeCancel=c.field_1761.syncs;
        b.cancelTrigger();
        check(c.field_1761.syncs==syncsBeforeCancel,"Triggerbot cancel in render frame defers slot sync");
        ++c.field_1724.ticks;ClientTickEvents.fire(c);
        check(c.field_1724.inv.slot==0 && c.field_1761.syncs==syncsBeforeCancel+1,"Triggerbot cancel restores on next START_CLIENT_TICK");

        b.stop();check(!(boolean)f("shieldActive").get(b) && f("shieldPlayer").get(b)==null,"stop clears references");
        for (int preferred : new int[]{0,8}) {
            c=setup();b=new Bridge();((class_1657)c.fresh).blocking=false;
            b.preHitSlot=preferred;
            trigger(b);ClientTickEvents.fire(c);
            check(c.field_1761.slots.equals(List.of(0)) && c.field_1761.syncs==0,
                "ordinary sword attack with pre-hit preference "+preferred);
        }
        c=setup();b=new Bridge();((class_1657)c.fresh).blocking=false;
        c.field_1724.inv.slot=5;c.field_1724.inv.stacks[5]=new Stack(ROCKET);
        b.preHitSlot=1;c.field_1761.failReturn=true;
        trigger(b);ClientTickEvents.fire(c);
        completeSwap(b,c);
        check(c.field_1761.attacks==1 && c.field_1724.inv.slot==5,"restore failure retains local rocket");
        b.preHitSlot=0;c.field_1724.inv.slot=0;c.field_1761.failReturn=false;
        recover(c);f("triggerNotBefore").setLong(b,1);
        trigger(b);ClientTickEvents.fire(c);
        check(c.field_1761.slots.equals(List.of(0,0)),"return sync failure does not block next sword attack");
        for (int scenario=0; scenario<6; scenario++) {
            c=setup();b=new Bridge();((class_1657)c.fresh).blocking=false;
            c.field_1724.inv.slot=5;c.field_1724.inv.stacks[5]=new Stack(ROCKET);
            b.preHitSlot=8;
            if (scenario==1) c.field_1724.inv.stacks[7]=new Stack(new Sword());
            if (scenario==2) c.field_1724.cd=.4f;
            if (scenario==3) c.field_1724.inv.stacks[0]=new Stack(null);
            if (scenario==4) b.preHitSlot=0;
            if (scenario==5) c.field_1761.failSync=true;
            trigger(b);ClientTickEvents.fire(c);
            if(scenario<2) completeSwap(b,c);
            check(c.field_1724.inv.slot==5,"pre-hit retains rocket slot "+scenario);
            if (scenario<2) {
                check(c.field_1761.attacks==1 && c.field_1761.slots.get(0)==(scenario==1?7:0)
                    && c.field_1761.syncs==2,"one sword strike and restore "+scenario);
            } else check(c.field_1761.attacks==0 && c.field_1761.syncs==(scenario==5?1:0),"pre-hit guard "+scenario);
        }
        // No Triggerbot toggle or generation change after a failed rocket swap.
        recover(c);
        f("triggerNotBefore").setLong(b,1);
        trigger(b);ClientTickEvents.fire(c);
        check(c.field_1761.attacks==0,"failed rocket swap is not replayed");
        c.field_1724.inv.slot=0;
        trigger(b);ClientTickEvents.fire(c);
        check(c.field_1761.slots.equals(List.of(0)),"sword works while failed pre-hit is still enabled");
        recover(c);f("triggerNotBefore").setLong(b,1);b.preHitSlot=0;
        trigger(b);ClientTickEvents.fire(c);
        check(c.field_1761.slots.equals(List.of(0,0)),"sword works after turning off pre-hit alone");
        recover(c);f("triggerNotBefore").setLong(b,1);b.preHitSlot=8;c.field_1724.inv.slot=5;
        trigger(b);ClientTickEvents.fire(c);
        ++c.field_1724.ticks;f("triggerNotBefore").setLong(b,1);
        trigger(b);ClientTickEvents.fire(c);b.restore();
        check(c.field_1761.slots.equals(List.of(0,0,0)) && c.field_1724.inv.slot==5,"fresh pre-hit after toggle");
        f("triggerFailed").setBoolean(b,true);
        recover(c);c.field_1724.inv.slot=0;b.preHitSlot=0;
        f("triggerNotBefore").setLong(b,1);
        trigger(b);ClientTickEvents.fire(c);
        check(c.field_1761.attacks==3,"ordinary failure still suspends current activation");
        b.deactivateTrigger();
        b.tickTrigger(true,2,b.manual,.98f,.98f,0,0,1,0,false,true,false);
        ClientTickEvents.fire(c);
        check(c.field_1761.attacks==4,"sword works after re-enabling Triggerbot");
        for (int mode=0;mode<3;mode++) {
            c=setup();b=new Bridge();((class_1657)c.fresh).blocking=false;
            c.field_1724.inv.slot=5;c.field_1724.inv.stacks[5]=new Stack(ROCKET);b.preHitSlot=1;
            trigger(b);ClientTickEvents.fire(c);
            if(mode==0)b.preHitSlot=0;
            if(mode==1)c.field_1724.inv.slot=4;
            if(mode==2)c.fresh=null;
            ++c.field_1724.ticks;f("triggerNotBefore").setLong(b,1);
            trigger(b);ClientTickEvents.fire(c);
            check(c.field_1761.attacks==0 && c.field_1724.inv.slot==(mode==1?4:5),"cancel prepared sword "+mode);
        }
        System.out.println("PASS Shield Breaker Java: "+checks+" checks");
    }
}
class class_310 {
    static class_310 field_1700;class_746 field_1724=new class_746();class_638 field_1687=new class_638();class_437 field_1755;class_315 field_1690=new class_315();class_636 field_1761=new class_636();class_239 field_1765;class_1297 fresh;Mouse mouse=new Mouse();Window window=new Window();
    public boolean method_18854(){return true;}public class_1297 camera(){return field_1724;}public Window window(){return window;}
}
class class_638 {} class class_437 {} class class_315 {} class class_239 {}
class class_3966 extends class_239 {class_1297 entity;class_3966(class_1297 e){entity=e;}}
class Vec {double x,z;Vec(double x,double z){this.x=x;this.z=z;}}
class class_1297 {boolean alive=true,invisible;float yaw;double fall;Vec pos=new Vec(0,0);public boolean method_5805(){return alive;}public boolean alive(){return alive;}public boolean invisible(){return invisible;}public boolean ground(){return true;}public boolean no(){return false;}public int id(){return 7;}}
class class_1309 extends class_1297 {float cd=1;int ticks=30;boolean using,blocking;public boolean using(){return using;}public boolean blocking(){return blocking;}public float cooldown(float delta){return cd;}public boolean blind(Object x){return false;}}
class class_1657 extends class_1309 {Inventory inv=new Inventory();Cooldowns cooldowns=new Cooldowns();public Inventory inventory(){return inv;}public Cooldowns cooldowns(){return cooldowns;}public double range(){return 3;}public void swing(Object hand){}}
class Cooldowns {public boolean cooling(Stack s){return false;}}
class class_746 extends class_1657 {public static class_239 pick(class_1297 p,double b,double e,float delta){return new class_3966(class_310.field_1700.fresh);}}
class Mob extends class_1309 {} class Animal extends Mob {} class Axe {} class Sword {}
class Stack {Object item;Stack(Object i){item=i;}public boolean empty(){return item==null;}public Object item(){return item;}}
class Inventory {int slot;Stack[] stacks=new Stack[9];Inventory(){Arrays.setAll(stacks,i->new Stack(null));}public Stack stack(int i){return stacks[i];}}
class class_1792 {}
class class_1802 { public static final class_1792 field_8639 = new class_1792(); }
class class_636 {public void method_2911(){sync();} int syncs,attacks;boolean failSync,failReturn;List<Integer> slots=new ArrayList<>();public void sync(){if(failSync || (failReturn && syncs==1)){failSync=false;throw new IllegalStateException("slot sync failure");}++syncs;class_310.field_1700.field_1724.cd=0;class_310.field_1700.field_1724.ticks=0;}public void attack(class_1657 p,class_1297 e){++attacks;slots.add(p.inv.slot);p.cd=0;p.ticks=0;}}
class Window {public long handle(){return 7;}}
class Input {Input(int button,int mods){}}
class Key {static final Object MOUSE=new Object();public int code(){return 0;}public Object category(){return MOUSE;}}
class Binding {static Map<String,Binding> all=new HashMap<>();Key key=new Key();boolean pressed;int queued;}
class Mouse {boolean left;int downs,ups;public void callback(long handle,Input input,int action){if(action==1)++downs;else ++ups;left=action==1;for(Binding b:Binding.all.values()){b.pressed=left;if(left)++b.queued;}}}
class InputApi {public static int poll(long handle,int button){return 0;}}
