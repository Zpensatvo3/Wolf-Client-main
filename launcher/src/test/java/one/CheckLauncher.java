package one;

import java.nio.file.*;
import java.net.URI;
import java.util.Comparator;

public final class CheckLauncher {
    public static void main(String[] args) throws Exception {
        if(args[0].equals("--previous")){
            var u=new Updates(Path.of(".").toUri(),Files.readAllBytes(Path.of(args[1])),Path.of(args[2]).getParent());
            var old=u.verify("launcher",Files.readAllBytes(Path.of(args[2])));
            if(SelfUpdate.number(old.version())>=SelfUpdate.number(SelfUpdate.VERSION) ||
                old.serial()>=Long.parseLong(args[3])) throw new IllegalArgumentException("Increase launcher version and check clock");
            return;
        }
        Path d=Files.createTempDirectory("onestep-jar-test");
        try {
            var u=new Updates(URI.create(args[0]),Files.readAllBytes(Path.of(args[1])),d);
            var self=new SelfUpdate(u);
            if(!SelfUpdate.VERSION.equals(self.stage("0.0.0")) ||
               !Updates.hash(self.newer("0.0.0")).equals(args[2]) ||
               self.newer(SelfUpdate.VERSION)!=null) throw new AssertionError();
            System.out.println("PASS launcher signed package "+SelfUpdate.VERSION+" "+args[2]);
        } finally {
            try(var walk=Files.walk(d)){
                for(var path:walk.sorted(Comparator.reverseOrder()).toList())Files.delete(path);
            }
        }
    }
}
