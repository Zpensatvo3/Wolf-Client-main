package net.onestep.hybrid;

import net.minecraft.*;
import java.util.List;

/**
 * Detached player for BlockInEntityMovementController's cleared-input prediction.
 * Never added to the world. Landing callbacks only change the simulation.
 */
final class V421Motion extends class_745 {
    final class_638 world;
    final class_1657 source;

    V421Motion(class_638 world,class_1657 source) {
        super(world,source.method_7334());
        this.world=world;
        this.source=source;
    }

    class_243 simulate(double vx,double vy,double vz) {
        double x=source.method_23317(),y=source.method_23318(),z=source.method_23321();
        boolean ground=source.method_24828();
        var box=source.method_5829();
        method_5814(x,y,z);
        method_5660(source.method_5715());
        method_24830(ground);
        for (int predictionTick = 0; predictionTick < 3; ++predictionTick) {
            // Sample the full projected hitbox, including currents at the edges.
            method_5857(box);
            method_18799(new class_243(vx,vy,vz));
            boolean water=method_5692(class_3486.field_15517,.014);
            boolean fastLava=world.method_75728().method_75694(class_12206.field_63759);
            boolean lava=method_5692(class_3486.field_15518,fastLava ? .007 : .007/3);
            double depth=lava ? method_5861(class_3486.field_15518) : 0;
            var pushed=method_18798();
            vx=pushed.field_1352;
            vy=pushed.field_1351;
            vz=pushed.field_1350;
            if (Math.abs(vx)<.003) vx=0;
            if (Math.abs(vy)<.003) vy=0;
            if (Math.abs(vz)<.003) vz=0;
            boolean descending=vy<=0;
            double gravity=source.method_56989();
            if (descending && source.method_6059(class_1294.field_5906)) gravity=Math.min(gravity,.01);
            var groundPos=method_23314();
            float slipperiness=ground ? world.method_8320(groundPos).method_26204().method_9499() : 1.0f;
            float horizontalDrag = slipperiness * 0.91f;
            boolean climb=method_6101();
            if (!water && !lava && climb) {
                vx=Math.clamp(vx,-.15f,.15f);
                vz=Math.clamp(vz,-.15f,.15f);
                vy=Math.max(vy,-.15f);
                if (vy<0 && source.method_5715()) vy=0;
            }
            var delta=class_1297.method_20736(source,new class_243(vx,vy,vz),box,world,List.of());
            box=box.method_989(delta.field_1352,delta.field_1351,delta.field_1350);
            double previousY=y;
            x+=delta.field_1352; y+=delta.field_1351; z+=delta.field_1350;
            method_5814(x,y,z);
            method_5857(box);
            boolean collidedX=Math.abs(vx-delta.field_1352)>=1e-5;
            boolean collidedZ=Math.abs(vz-delta.field_1350)>=1e-5;
            boolean horizontal=collidedX || collidedZ;
            boolean landed=vy!=delta.field_1351;
            boolean wasGround=ground;
            if (vy!=0) ground=landed && vy<0;
            method_24830(ground);
            if (collidedX) vx=0;
            if (collidedZ) vz=0;
            if (landed) {
                method_18799(new class_243(vx,vy,vz));
                var landing=world.method_8320(method_43258(.2f)).method_26204();
                landing.method_9502(world,this);
                var after=method_18798();
                vx=after.field_1352; vy=after.field_1351; vz=after.field_1350;
            }
            float factor=method_23326();
            factor+=(1-factor)*(float)source.method_45325(class_5134.field_51582);
            vx*=factor;
            vz*=factor;
            if (water || lava) {
                if (water) {
                    float waterDrag=source.method_5624() ? .9f : .8f;
                    float fluidEfficiency=(float)source.method_45325(class_5134.field_51578);
                    if (!wasGround) fluidEfficiency *= 0.5f;
                    if (fluidEfficiency>0) waterDrag += (0.54600006f - waterDrag) * fluidEfficiency;
                    if (source.method_6059(class_1294.field_5900)) waterDrag=0.96f;
                    if (horizontal && method_6101()) vy=.2;
                    vx*=waterDrag; vz*=waterDrag;
                } else {
                    vx*=.5; vz*=.5;
                }
                if (water || depth<=(source.method_5751()<.4 ? 0 : .4)) {
                    vy=source.method_26317(gravity,descending,new class_243(vx,vy*.8f,vz)).field_1351;
                } else vy*=.5;
                if (lava) vy-=gravity/4;
                if (horizontal && method_5654(vx,vy+.6f-y+previousY,vz)) vy=.3f;
            } else {
                if (horizontal && (method_6101() || world.method_8320(method_24515()).method_27852(class_2246.field_27879)
                        && class_5635.method_32355(source))) vy=.2;
                var levitation=source.method_6112(class_1294.field_5902);
                if (levitation!=null) vy+=(.05*(levitation.method_5578()+1)-vy)*.2;
                else vy-=gravity;
                if (!source.method_35053()) {
                    vx*=horizontalDrag; vy*=.98f; vz*=horizontalDrag;
                }
            }
        }
        return new class_243(x,y,z);
    }
}
