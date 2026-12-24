package net.onestep.hybrid;

import java.util.*;

// Small deterministic client view. Compile alongside the production source in a temp directory.
class class_2596<T> {}
class class_2828 extends class_2596<Object> {}
class class_2827 extends class_2596<Object> {}
class class_2824 extends class_2596<Object> {
    boolean attack=true;
    interface class_5908 {
        void method_34219(class_1268 hand);
        void method_34220(class_1268 hand,class_243 point);
        void method_34218();
    }
    void method_34209(class_5908 handler){if (attack) handler.method_34218(); else handler.method_34219(null);}
}
class class_2846 extends class_2596<Object> {
    static class class_2847 { static int field_12974=1; }
    int method_12363(){return 1;}
}
class class_634 {
    List<class_2596<?>> sent=new ArrayList<>();
    void method_52787(class_2596<?> packet){if (!AnchorEvents.combatAction(packet)) sent.add(packet);}
}
class class_310 {
    boolean single;
    boolean method_1542(){return single;}
    class_634 connection=new class_634();
    class_634 method_1562(){return connection;}
    static final class_310 instance = new class_310();
    static class_310 method_1551(){return instance;}
    class_746 field_1724=new class_746();
    class_638 field_1687=new class_638();
    class_636 field_1761=new class_636();
    class_315 field_1690=new class_315();
    class_490 field_1755;
    class_239 field_1765;
    class_1297 field_1692;
    boolean method_1569(){return true;}
    boolean method_18854(){return true;}
    class_746 method_1560(){return field_1724;}
    class_310 method_22683(){return this;}
    long method_4490(){return 0;}
    void method_1507(class_490 s){field_1755=s;}
}
class class_304 {
    boolean pressed, physical;
    boolean method_1434(){return pressed;}
    void method_23481(boolean v){pressed=v;}
    String method_1428(){return physical?"key.keyboard.w":"key.keyboard.unknown";}
}
class class_3675 {
    int code;
    static class_3675 method_15981(String s){var v=new class_3675(); v.code=s.endsWith(".w")?87:-1;return v;}
    int method_1444(){return code;}
    static boolean method_15987(class_310 w,int c){return c==87;}
}
class class_315 {
    class_315 method_42495(){return this;}
    Double method_41753(){return .5;}
    class_304 field_1913=new class_304(),field_1849=new class_304(),field_1881=new class_304();
    class_304 field_1894=new class_304(),field_1886=new class_304(),field_1903=new class_304(),
        field_1867=new class_304(),field_1904=new class_304();
}
class class_490 {
    class_490(class_746 p){}
    void method_25419(){class_310.instance.field_1755=null;}
}
class class_10017 {double field_53325,field_53327;}
class class_243 {
    boolean method_994(class_238 b){return false;}
    class_243 method_989(double x,double y,double z){return this;}
    class_243(){}
    class_243(double x,double y,double z){field_1352=x;field_1351=y;field_1350=z;}
    double field_1323,field_1322,field_1321,field_1320,field_1325,field_1324;
    class_243 method_1005(){return this;}
    class_243 method_1031(double x,double y,double z){return this;}
    static class_243 method_24953(class_2338 p){return new class_243();}

    double field_1352=1,field_1351=-1,field_1350=0;
    class_243 method_1019(class_243 v){return this;}
    class_243 method_1021(double d){return this;}
    double method_1022(class_243 v){return 3.05;}
    static boolean aligned=true;
    Optional<class_243> method_992(class_243 a,class_243 b){return aligned?Optional.of(a):Optional.empty();}
}
class class_1297 {
    static class class_5529 { static int field_26999; }
    double field_6038,field_5971,field_5989;
    boolean method_24828(){return true;}
    static class_243 method_20736(class_1297 e,class_243 v,class_243 box,class_638 level,List<?> collisions){
        if (level.floor && v.field_1351<0) v.field_1351=0;
        return v;
    }
    double method_23318(){return 0;}
    class_243 method_18798(){return new class_243();}
    float method_36454(){return 0;}
    double method_45325(int tag){return 0;}
    int method_6096(){return 0;}
    float method_6032(){return 20;}

    double x=0,z=3;
    boolean method_5805(){return true;}
    boolean method_7325(){return false;}
    class_1297 method_5477(){return this;}
    String getString(){return "Test";}
    int method_5628(){return 42;}
    double method_23317(){return x;}
    double method_23321(){return z;}
    double method_23320(){return 1.5;}
    class_243 method_5829(){return new class_243();}
}
class class_1511 extends class_1297 {}
class class_12206 {static int field_63759;}
class class_3486 { static final int field_15517=1,field_15518=2; }
class class_5635 {static boolean method_32355(class_1657 p){return false;}}
class class_745 extends class_1657 {
    class_638 level;
    class_243 velocity;
    class_745(class_638 level,Object profile){this.level=level;}
    void method_5814(double x,double y,double z){this.x=x;this.z=z;}
    void method_5660(boolean sneak){}
    void method_5857(class_243 box){}
    boolean method_5692(int tag,double speed){
        if(level.fluid!=tag)return false;
        velocity.field_1352+=speed*level.flow;
        return true;
    }
    double method_5861(int tag){return level.depth;}
    void method_24830(boolean ground){}
    class_2338 method_23314(){return new class_2338();}
    class_2338 method_43258(float f){return new class_2338();}
    class_2338 method_24515(){return new class_2338();}
    boolean method_6101(){return level.ladder;}
    void method_18799(class_243 v){velocity=v;}
    class_243 method_18798(){return velocity;}
    float method_23326(){return level.factor;}
    boolean method_5654(double x,double y,double z){return false;}
}
class class_1657 extends class_1297 {
    int effect;
    Object method_7334(){return this;}
    boolean method_5715(){return false;}
    boolean method_5624(){return false;}
    boolean method_6059(int id){return effect==id;}
    double method_56989(){return .08;}
    float method_5751(){return 1.62f;}
    class_243 method_26317(double g,boolean descending,class_243 v){v.field_1351-=g/16;return v;}
    class_1657 method_6112(int id){return effect==id?this:null;}
    int method_5578(){return 0;}
    boolean method_35053(){return false;}
    int field_6235;
    boolean blocking;
    boolean method_6039(){return blocking;}
}
class class_1294 {static final int field_5913=1,field_5905=2,field_5906=3,field_5900=4,field_5902=5;}
class class_746 extends class_1657 {
    boolean field_7478;
    int effect;
    boolean method_6059(int id){return effect==id;}
    class_746 method_31549(){return this;}
    class_1792 method_6118(class_1304 part){return new class_1792();}
    float method_6067(){return 0;}
    boolean method_5771(){return false;}
    double method_55754(){return 5;}

    boolean field_5976,ground=true;
    double field_6017=3;
    int slot,field_7763,swings;
    float yaw,pitch;
    class_746 field_7512=this,field_7498=this;
    class_1792[] inv=new class_1792[41];
    class_746(){z=0;}
    boolean method_6057(class_1297 t){return true;}
    boolean method_6115(){return false;}
    float method_36454(){return yaw;}
    float method_36455(){return pitch;}
    void method_36456(float v){yaw=v;}
    void method_36457(float v){pitch=v;}
    float method_5739(class_1297 e){return 3;}
    boolean method_5624(){return false;}
    boolean method_5715(){return true;}
    boolean method_5767(){return false;}
    boolean method_5799(){return false;}
    boolean method_24828(){return ground;}
    class_243 method_33571(){return new class_243();}
    class_243 method_5828(float f){return new class_243();}
    class_239 method_5745(double d,float f,boolean b){return new class_239();}
    class_243 method_18798(){return new class_243();}
    class_746 method_31548(){return this;}
    int method_67532(){return slot;}
    void method_61496(int s){slot=s;}
    class_1792 method_5438(int i){return inv[i]==null?new class_1792():inv[i];}
    class_1792 method_6047(){return method_5438(slot);}
    class_1792 method_6079(){return method_5438(40);}
    class_1792 method_34255(){return new class_1792();}
    float strength=1,lastOffset;
    float method_7261(float v){lastOffset=v;return strength;}
    float method_6032(){return 20;}
    void method_6104(Object hand){swings++;}
}
class class_1747 extends class_1792 {}
class class_9334 {static int field_50075=1;}
class class_7923 {
    static class_7923 field_41178=new class_7923();
    String method_10221(class_1792 item){return item.id;}
    int method_10206(class_1792 item){return 17;}
}
class class_1792 {
    String id="minecraft:diamond_sword";
    int method_7919(){return 7;}
    boolean method_57826(int key){return false;}
    class_1792 method_7964(){return this;}
    String getString(){return "Custom Blade";}
    class_1792 method_7909(){return this;}
    class_1792 method_58657(){return this;}
    Set<class_1792> method_57534(){return Set.of();}
    String method_55840(){return "";}
    int method_57536(class_1792 e){return 0;}
    String method_7876(){return "item.minecraft.diamond_sword";}

    boolean method_31574(class_1792 other){return this==other;}
    boolean method_7960(){return true;}
}
class class_1802 {
    static class_1792 field_8281=new class_1792();
    static class_1792 field_23141=new class_1792(),field_8801=new class_1792(),field_49814=new class_1792(),
        field_8255=new class_1792(),field_8301=new class_1792(),field_8288=new class_1792(),field_22025=new class_1792(),
        field_8556=new class_1792(),field_8475=new class_1792(),field_61341=new class_1792(),field_8062=new class_1792(),
        field_8825=new class_1792(),field_8406=new class_1792();
}
class class_239 {
    static class class_240 { static int field_1333=0,field_1332=1; }
    int method_17783(){return 0;}
    class_243 method_17784(){return new class_243();}
}
class class_3966 extends class_239 {
    class_1297 target;
    class_3966(class_1297 target,class_243 point){this.target=target;}
    class_1297 method_17782(){return target;}
}
class class_3965 extends class_239 {
    class_3965(){}
    class_3965(class_243 v,int side,class_2338 p,boolean b){pos=p;}

    class_2338 pos=new class_2338();
    class_2338 method_17777(){return pos;}
    int method_17780(){return 1;}
    int method_17783(){return 1;}
}
class class_9892 { static float method_61731(class_243 pos,class_1297 e){return 0;} }
class class_5134 { static int field_23724=0,field_23725=1,field_51582=2,field_51578=3; }
enum class_1304 { field_6169,field_6174,field_6172,field_6166 }
class class_2350 { static int field_11036=1; static int method_10142(double x,double y,double z){return 1;} }
record class_238(double a,double b,double c,double d,double e,double f) {}
record class_3959(class_243 eye,class_243 end,int shape,int fluid,class_1657 player) {
    static class class_3960 {static int field_17558;}
    static class class_242 {static int field_1348;}
}
class class_2338 {
    static class_2338 method_49637(double x,double y,double z){return new class_2338();}
    int y;
    class_2338(){}
    class_2338(int x,int y,int z){this.y=y;}
    class_2338 method_10084(){return this;}
    class_2338 method_10074(){return this;} class_2338 method_10093(int side){return this;}}
class class_1268 {static int field_5808=1,field_5810=2;}
class class_1713 {static int field_7791=2;}
class class_1937 {static int field_25180=1;}
class class_2246 {static int field_10540=1,field_9987=2,field_23152=3,field_27879=4;}
class class_4969 {static int field_23153=1;}
class class_2743 {
    int method_11818(){return 42;}
    class_243 method_73085(){var v=new class_243();v.field_1351=.3;return v;}
}
class class_638 {
    float slip=.6f,factor=1,bounce=0,depth=1;
    int fluid=0;
    boolean floor,ladder;
    class_638 method_26204(){return this;}
    float method_9499(){return slip;}
    int flow;
    class_638 method_75728(){return this;}
    boolean method_75694(int key){return false;}
    void method_9502(class_638 w,class_745 player){player.velocity.field_1351*=-bounce;}
    class_638 method_54719(){return this;}
    float method_54749(){return 50;}
    class_1297 method_8469(int id){return entities.isEmpty()?null:entities.get(0);}
    void method_2945(int id,int reason){entities.clear();}
    boolean occupied,obstructed;
    class_2338 last;
    boolean method_26215(){return true;}
    List<class_1297> method_8335(class_1297 e,class_238 b){return occupied?List.of(target):List.of();}
    class_3965 method_17742(class_3959 ray){return new class_3965(ray.end(),1,obstructed?new class_2338():last,false);}
    boolean method_45474(){return false;}
    class_1657 target=new class_1657();
    List<class_1297> entities=new ArrayList<>();
    int block,charge;
    List<class_1657> method_18456(){return List.of(target);}
    List<class_1297> method_18112(){return entities;}
    int method_27983(){return 0;}
    class_638 method_8320(class_2338 p){last=p;return this;}
    boolean method_27852(int b){return block==b;}
    int method_11654(int prop){return charge;}
}
class class_636 {
    int attacks,uses,swaps;
    void method_2918(class_746 p,class_1297 target){attacks++;}
    int usedSlot;
    class_636 method_2896(class_746 p,int hand,class_3965 hit){uses++;usedSlot=p.slot;return this;}
    class_636 method_2919(class_746 p,int hand){uses++;return this;}
    boolean method_23665(){return true;}
    void method_2906(int sync,int source,int dest,int action,class_746 p){
        assert source==12 && dest==40 && action==2;
        p.inv[40]=p.inv[source];swaps++;
    }
}

public class V421Test {
    static final V421Game game=new V421Game();
    static final class_310 mc=class_310.instance;
    static final class_746 p=mc.field_1724;
    static final class_638 world=mc.field_1687;
    static final class_315 keys=mc.field_1690;
    static final class_636 actions=mc.field_1761;
    static final String[] names={"AimAssist","AutoClicker","AutoMace","BlockHit","CrystalAura","HitFlick",
        "HitSelect","JumpReset","Reach","RightClicker","ShieldBreaker","SilentAura","Sprint","Triggerbot","WTap",
        "AutoAnchor","AutoTotem"};
    static void frame(){game.frame(true,"\n");}
    static void tick(){AnchorEvents.onTick(mc);}
    static void start(int i,int... v){
        game.stop();
        mc.field_1765=new class_3966(world.target,null);
        int[] a=Arrays.copyOf(v,24);
        game.configure(i,names[i],true,a); frame();
    }
    public static void main(String[] args) throws Exception {
        if(!V421Test.class.desiredAssertionStatus()) throw new AssertionError("Run with -ea");
        Object cameraStand=new Object();
        java.util.function.Predicate<Object> pick=e->e!=null;
        AnchorEvents.setFreecam(cameraStand,p);
        var freePick=AnchorEvents.freecamPick(pick,cameraStand);
        assert !freePick.test(p) && freePick.test(world.target) && !freePick.test(null);
        assert AnchorEvents.freecamPick(pick,p)==pick;
        AnchorEvents.setFreecam(null,null);
        assert AnchorEvents.freecamPick(pick,cameraStand)==pick;
        System.out.println("PASS Freecam ignores only own body, preserves other targets and restores vanilla picking");
        world.target.x=1;
        start(0,40,120,8,0); Thread.sleep(5); frame(); assert p.yaw<0;
        p.yaw=0;world.target.x=0;
        keys.field_1886.pressed=true;start(1,10,10);assert actions.attacks==1;keys.field_1886.pressed=false;
        p.inv[2]=class_1802.field_49814;p.ground=false;start(2,15,2);
        AnchorEvents.beforeAttack(mc);assert p.slot==2;p.ground=true;
        p.inv[40]=class_1802.field_8255;start(3,100,100,0,1,90,50);assert p.slot==0;
        AnchorEvents.afterAttack(mc);assert keys.field_1904.pressed;
        world.entities.add(new class_1511());start(4,45,100,0,10,1,19,0,180);tick();
        assert !keys.field_1904.pressed && actions.attacks==2;
        start(4,45,100,1,0,1,19,0,180);
        mc.field_1765=new class_3966(world.entities.get(0),null);
        tick();assert actions.attacks==2;
        keys.field_1904.pressed=true;mc.field_1765=null;tick();assert actions.attacks==2;
        keys.field_1904.pressed=false;
        world.entities.clear();world.block=class_2246.field_10540;p.inv[3]=class_1802.field_8301;
        int prior=actions.uses;
        world.occupied=true;start(4,45,100,0,10,1,19,0,360);tick();assert actions.uses==prior;
        world.occupied=false;world.obstructed=true;tick();assert actions.uses==prior;
        world.obstructed=false;tick();assert actions.uses==prior+1;
        world.block=0;p.inv[3]=null;
        var movement=new class_2828();var release=new class_2846();var attack=new class_2824();
        start(3,0,100,0,1,180,50,3,500,500);tick();tick();
        mc.connection.method_52787(release);mc.connection.method_52787(movement);
        assert mc.connection.sent.isEmpty();
        game.stop();assert mc.connection.sent.equals(List.of(release,movement));
        mc.connection.sent.clear();
        start(3,0,100,0,1,180,50,3,500,500);tick();tick();
        mc.connection.method_52787(release);
        mc.connection.method_52787(attack);
        assert mc.connection.sent.isEmpty();
        game.frame(true,"\ntest\n");tick();
        assert mc.connection.sent.equals(List.of(release,attack));
        mc.connection.sent.clear();
        start(5,90,100,0,0,0,0,0,0,1);AnchorEvents.beforeAttack(mc);assert p.yaw==90;
        mc.connection.method_52787(movement);assert mc.connection.sent.isEmpty();
        var interact=new class_2824();interact.attack=false;
        var keepAlive=new class_2827();
        mc.connection.method_52787(interact);mc.connection.method_52787(keepAlive);
        assert mc.connection.sent.isEmpty();
        mc.connection.method_52787(attack);assert mc.connection.sent.equals(List.of(movement,interact,keepAlive,attack));
        System.out.println("PASS BlockHit Lag shutdown and HitFlick Blink action order");
        AnchorEvents.afterAttack(mc);assert p.yaw==90;
        Thread.sleep(65);tick();assert p.yaw==0;
        mc.connection.sent.clear();
        start(5,90,100,0,0,0,0,0,0,1);AnchorEvents.beforeAttack(mc);
        for(int i=0;i<160;i++) mc.connection.method_52787(new class_2828());
        Thread.sleep(365);
        for (int i=0;i<6;i++) tick();
        assert mc.connection.sent.isEmpty();
        tick();assert mc.connection.sent.size()==160;
        mc.connection.sent.clear();
        start(3,0,100,0,1,180,50,3,500,500);tick();tick();
        mc.connection.method_52787(release);
        mc.connection.method_52787(keepAlive);
        assert mc.connection.sent.equals(List.of(keepAlive));
        class_634 original=mc.connection;
        mc.connection=new class_634();game.stop();
        assert original.sent.size()==1 && mc.connection.sent.isEmpty();
        start(3,100,100,0,1,180,50,3,0,0);
        mc.connection.method_52787(release);
        assert mc.connection.sent.isEmpty();
        mc.connection.method_52787(attack);
        assert mc.connection.sent.equals(List.of(release,attack));
        System.out.println("PASS Blink 160 packets, >350ms, seven ticks, Lag keepalive, zero delay and connection change");
        world.target.field_6235=6;start(6,100);assert AnchorEvents.beforeAttack(mc);
        world.target.field_6235=0;assert !AnchorEvents.beforeAttack(mc);
        start(7,100,100,0,0,100);p.effect=1;
        AnchorEvents.velocity(new class_2743());tick();assert !keys.field_1903.pressed;
        p.effect=0;AnchorEvents.velocity(new class_2743());tick();
        assert keys.field_1903.pressed;tick();assert !keys.field_1903.pressed;
        var render=new class_10017();
        for (int reverse=0;reverse<=1;++reverse) {
            start(8,350,0,100,0,325,0,0,1,reverse);
            render.field_53325=p.method_23317()+3;render.field_53327=p.method_23321();
            AnchorEvents.renderState(world.target,render);
            assert render.field_53325==p.method_23317()+(reverse==0?2.75:3.25);
            game.stop();double saved=render.field_53325;
            AnchorEvents.renderState(world.target,render);assert render.field_53325==saved;
        }
        start(8,315,0,100,0,315);var miss=new class_239();mc.field_1765=miss;frame();assert mc.field_1765 instanceof class_3966;
        game.stop();assert mc.field_1765==miss;
        keys.field_1904.pressed=true;int uses=actions.uses;start(9,8,12);assert actions.uses>uses;keys.field_1904.pressed=false;
        world.target.blocking=true;p.inv[4]=class_1802.field_8556;start(10,2);
        AnchorEvents.beforeAttack(mc);assert p.slot==4;p.slot=5;game.stop();assert p.slot==5;
        world.target.blocking=false;p.slot=0;
        assert actions.attacks==3 : "shield attack not sent";
        for(int n=0;n<100;n++){
            float speed=V421Game.auraSpeed(7,3);assert speed>=9.79f && speed<=21;
            assert V421Game.auraSpeed(7,.4)<=10.5;
        }
        float camera=p.yaw;
        class_243.aligned=false;
        start(11,40,180,100,100,0,0,0,0,6,13,0,0,0,0,0,70,1,10);
        tick();assert actions.attacks==3;
        class_243.aligned=true;
        tick();assert actions.attacks==4 && p.yaw==camera;
        keys.field_1894.pressed=keys.field_1894.physical=true;
        start(12,1);p.effect=2;tick();assert !keys.field_1867.pressed;
        p.field_7478=true;tick();assert keys.field_1867.pressed;p.field_7478=false;p.effect=0;
        start(13,0,0,0,100);assert !keys.field_1867.pressed;
        game.frame(true,"\ntest\n");tick();assert actions.attacks==4;
        frame();tick();assert actions.attacks==5;
        start(14,100,0,0,1);AnchorEvents.beforeAttack(mc);assert !keys.field_1894.pressed;
        tick();assert keys.field_1894.pressed;
        keys.field_1904.pressed=false;
        p.inv[1]=class_1802.field_23141;p.inv[3]=class_1802.field_8801;
        start(15,0,0,1,0,0,0,1,120,0,1);
        prior=actions.uses;
        tick();assert actions.uses==prior && (game.status()&131072)==0;
        mc.field_1765=new class_3965();tick();
        assert actions.uses==prior+1 && actions.usedSlot==1;
        mc.field_1765=null;world.block=3;
        for (int i=0;i<12 && p.slot!=3;i++) tick();
        assert p.slot==3 && actions.uses==prior+2;
        world.charge=1;tick();assert actions.usedSlot==1 && p.slot==0 && (game.status()&131072)!=0;
        tick();assert actions.uses==prior+3;
        p.inv[5]=class_1802.field_8288;start(15,0,0,1,0,0,0,1,120,0,1,1,0);
        mc.field_1765=new class_3965();tick();assert actions.usedSlot==5 && p.slot==0;
        p.inv[5]=null;p.inv[1]=null;world.charge=0;world.block=0;
        start(15,0,0,1,1);mc.field_1765=new class_3965();p.inv[0]=class_1802.field_23141;
        prior=actions.uses;tick();assert actions.uses==prior;
        assert !AnchorEvents.beforeUse(mc) && actions.uses==prior;
        world.block=3;tick();assert p.slot==3;world.charge=1;tick();
        assert p.slot==0 && (game.status()&131072)==0;
        System.out.println("PASS AutoAnchor bind without use, silent charge, whitelist, slot restore and vanilla placement");
        start(16,0,0,1,0,1);p.inv[12]=class_1802.field_8288;tick();assert mc.field_1755!=null;
        tick();Thread.sleep(370);tick();assert actions.swaps==1 && mc.field_1755==null;
        game.stop();tick();assert actions.swaps==1 && !AnchorEvents.beforeAttack(mc);
        assert V421Game.rawDamage(0,1)==85;
        assert V421Game.rawDamage(1.1,1)==0;
        assert Math.abs(V421Game.reduceDamageByArmor(20,20,0)-12)<.01;
        var timing=new V421Timing();
        assert timing.next(10,10,0)==100;
        for(int i=0;i<100;i++) for(int mode=0;mode<3;mode++) assert timing.next(12,6,mode)>0;
        int base=actions.attacks;
        world.target.blocking=true;
        start(10,2,1,1);assert AnchorEvents.beforeAttack(mc);assert p.slot==4;
        world.target.blocking=false;tick();assert p.slot==0 && actions.attacks==base;
        world.target.blocking=true;
        start(10,2,1,1);assert AnchorEvents.beforeAttack(mc);Thread.sleep(70);tick();
        assert actions.attacks==base+2;
        world.target.blocking=false;
        start(13,0,0,0,100,1);tick();assert actions.attacks==base+2;
        p.field_6235=8;tick();assert actions.attacks==base+3;p.field_6235=0;
        start(16,0,0,1,0,1,0,0,1,1);
        p.inv[40]=null;tick();assert actions.swaps==2 && mc.field_1755==null;
        assert keys.field_1894.pressed;
        game.stop();
        base=actions.attacks;
        p.strength=.25f;
        start(11,30,180,0,0,0,0,0,1,6,13,1);tick();assert actions.attacks==base;
        start(11,30,180,0,0,0,0,0,1,6,13,0);tick();assert actions.attacks==base+1;
        p.ground=false;p.field_5971=1;p.field_6017=.5;p.inv[2]=class_1802.field_49814;
        start(2,15,2,0,0,100,1,60,1,-15,0,0,0,0,0,1,-15);
        mc.field_1765=null;camera=p.yaw;
        p.lastOffset=0;
        for(int i=0;i<12 && p.lastOffset==0;i++) tick();
        assert actions.attacks==base+1 && p.lastOffset==1.5f;
        p.strength=1;tick();assert actions.attacks==base+2 && p.yaw==camera;
        game.stop();
        p.ground=true;p.field_5971=0;world.entities.add(new class_1511());world.block=1;
        mc.single=true;start(4,45,100,0,0,1,19,0,360,0,0,1,0,0,0,2);tick();
        assert world.entities.size()==1;
        mc.single=false;start(4,45,100,0,0,1,19,0,360,0,0,1,0,0,0,2);tick();
        assert world.entities.isEmpty();
        world.entities.add(new class_1511());p.inv[3]=class_1802.field_8301;
        prior=actions.uses;start(4,45,100,0,0,1,19,0,360,0,0,1,0,0,0,1,0);tick();
        assert actions.uses==prior+1;
        game.stop();
        var control=new V421Rotation(true);
        control.setPriority(2,5);control.setPriority(11,5);control.setPriority(15,8);
        assert control.take(11,true,false) && !control.take(2,true,false);
        assert control.take(15,true,false) && !control.take(11,true,false);
        control.drop(15);assert control.take(2,true,false);
        assert !control.take(15,false,false);control.drop(2);assert control.take(15,false,false);
        control.steer(179,0,-179,5,8,.5f);control.beginTick();
        assert control.getSensitivityTimeScale()==1;
        assert control.yaw()>179 && control.yaw()<=181.1 && control.pitch()>0;
        for (float sensitivity:new float[]{0,.5f,1}) {
            control.steer(0,0,120,0,8,sensitivity);control.beginTick();
            assert Math.abs(control.yaw()-15)<1 : control.yaw();
        }
        control.steer(0,0,120,0,8,.5f);
        for(int i=0;i<36;i++) control.advanceControllerUpdates(.5);
        assert Math.abs(control.yaw()-5.4)<.01;
        control.beginTick();
        assert Math.abs(control.yaw()-15)<.01;
        control.advanceControllerUpdates(55);
        float overshoot=control.yaw();
        control.beginTick();assert control.yaw()==overshoot;
        p.ground=true;p.field_5971=0;p.slot=0;
        p.inv[0]=new class_1792();p.inv[40]=new class_1792();p.inv[40].id="minecraft:iron_pickaxe";
        for(String rule:List.of("swords","slot1","17","custom blade","diamond sword:7","minecraft:diamond_sword","pickaxes")){
            prior=actions.uses;
            game.filters(9,"maces, "+rule,"");start(9,7,13,0,0,0,0,6);
            assert actions.uses==prior+1 : rule;
        }
        game.filters(9,"diamond sword:8,slot2","");prior=actions.uses;
        start(9,7,13,0,0,0,0,6);assert actions.uses==prior;
        p.x=0;world.target.x=1;world.target.field_6038=1;world.target.z=p.z;world.target.field_5989=p.z;
        var normal=game.project(world.target,false,false);
        var strike=game.project(world.target,true,false);
        var displaced=game.project(world.target,true,true);
        assert normal.field_1351<0 && strike.field_1351>.9;
        assert strike.field_1352==1 && displaced.field_1352>1.3;
        var sim=new V421Motion(world,world.target);
        world.floor=true;
        double standard=sim.simulate(1,0,0).field_1352;
        assert Math.abs(standard-(2+.546+.546*.546))<1e-5;
        world.slip=.989f;
        assert sim.simulate(1,0,0).field_1352>standard;
        world.slip=.6f; world.factor=.4f;
        assert sim.simulate(1,0,0).field_1352<standard;
        world.factor=1;world.bounce=1;
        assert sim.simulate(0,-1,0).field_1351>1;
        world.floor=false;world.fluid=1;
        double water=sim.simulate(1,0,0).field_1352;
        world.flow=1;
        assert sim.simulate(1,0,0).field_1352>water;
        world.flow=0;
        world.target.effect=class_1294.field_5900;
        assert sim.simulate(1,0,0).field_1352>water;
        world.target.effect=0;world.fluid=2;
        assert sim.simulate(1,0,0).field_1352<water;
        world.fluid=0;world.ladder=true;
        assert sim.simulate(0,-1,0).field_1351>-.46;
        world.ladder=false;world.target.effect=class_1294.field_5902;
        assert sim.simulate(0,0,0).field_1351>0;
        world.target.effect=class_1294.field_5906;
        assert sim.simulate(0,0,0).field_1351>normal.field_1351;
        assert world.target.x==1;
        System.out.println("PASS surface friction, speed, landing bounce, water, lava, climbing, slow falling and levitation");
        game.stop();
        System.out.println("PASS rotation arbitration, item groups, slot, metadata, offhand and three-step projection");
        System.out.println("PASS SilentAura perfect swing vs APS and AutoMace silent aim with cooldown offset");
        System.out.println("PASS click timing, crystal damage, delayed shield, first hit and silent totem");
        System.out.println("PASS 17 module paths, friend filter, input restoration, user slot override and shutdown");
    }
}
