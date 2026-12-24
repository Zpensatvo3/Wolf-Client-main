package one;

import javafx.scene.canvas.Canvas;
import javafx.scene.paint.*;
import javafx.scene.shape.*;
import java.util.Random;
import static java.lang.Math.*;

final class Art {
    static SVGPath bolt() {
        SVGPath s=new SVGPath();
        s.setContent("M11.251.068a.5.5 0 0 1 .227.58L9.677 6.5H13a.5.5 0 0 1 .364.843l-8 8.5a.5.5 0 0 1-.842-.49L6.323 9.5H3a.5.5 0 0 1-.364-.843l8-8.5a.5.5 0 0 1 .615-.09z");
        s.setFill(Color.WHITE);s.setScaleX(1.42);s.setScaleY(1.42);
        return s;
    }
    static Canvas landscape() {
        int w=626,h=196;
        var canvas=new Canvas(w,h);
        var g=canvas.getGraphicsContext2D();
        var random=new Random(111);
        var pixels=g.getPixelWriter();
        for(int x=0;x<w;x++) {
            double bend=67+sin(x*.013)*23+sin(x*.032)*9-x*.038;
            double ray=.84+.1*sin(x*.1)+.04*sin(x*.34)+random.nextDouble()*.07;
            for(int y=0;y<h;y++) {
                double glow=exp(-pow((y-115)/70.,2));
                double light=exp(-pow((x-460)/230.,2));
                double waves=exp(-pow((y-bend)/(y<bend?54:13),2))*ray;
                double green=exp(-pow((y-bend-33)/20.,2))*ray;
                double noise=random.nextDouble()*.012;
                pixels.setColor(x,y,Color.color(.04+noise+light*(.31*waves+.04*glow),
                    .052+noise+light*(.21*glow+.29*waves+.28*green),
                    .11+noise+light*(.31*glow+.56*waves+.19*green)));
            }
        }
        for(int i=0;i<310;i++){
            double x=random.nextDouble()*w,y=random.nextDouble()*130,r=.4+random.nextDouble()*1.4;
            g.setFill(Color.rgb(235,248,255,random.nextDouble()*.8));g.fillOval(x,y,r,r);
        }
        g.setFill(new RadialGradient(0,0,484,52,47,false,CycleMethod.NO_CYCLE,
            new Stop(0,Color.web("#e3faff88")),new Stop(1,Color.TRANSPARENT)));
        g.fillOval(437,5,94,94);
        g.setFill(Color.web("#ecf9ff"));
        g.beginPath();g.moveTo(478,36);g.bezierCurveTo(507,28,511,79,475,65);
        g.bezierCurveTo(493,67,497,42,478,36);g.fill();
        for(int layer=0;layer<4;layer++){
            g.setFill(Color.web(new String[]{"#234567","#162e4d","#101e35","#090f1e"}[layer]));
            double rough=0;
            for(int x=0;x<w;x++){
                rough=rough*.92+(random.nextDouble()-.5)*3;
                double ridge=abs(sin(x*.019+layer*1.6)+.33*sin(x*.061+layer))*22;
                double y=139+layer*17-ridge+rough-abs(x-365)*.084;
                g.fillRect(x,y,1,h);
                if(layer>=2 && random.nextDouble()<.45){
                    double t=random.nextDouble()*11+2;
                    g.fillPolygon(new double[]{x-2,x,x+2},new double[]{y+3,y-t,y+3},3);
                }
            }
        }
        g.setFill(new LinearGradient(0,0,1,0,true,CycleMethod.NO_CYCLE,
            new Stop(0,Color.web("#0c0b19ed")),new Stop(.62,Color.TRANSPARENT)));
        g.fillRect(0,0,w,h);
        var clip=new Rectangle(w,h);clip.setArcHeight(28);clip.setArcWidth(28);canvas.setClip(clip);
        return canvas;
    }
}
