package one;

import java.net.URI;
import java.nio.file.*;
import java.util.Comparator;

// Verify the public download using precisely the launcher's update path.
public final class CheckRelease {
    public static void main(String[] args) throws Exception {
        Path d=Files.createTempDirectory("onestep-live-check");
        try {
            var u=new Updates(URI.create(args[0]), Files.readAllBytes(Path.of(args[1])),d);
            var r=u.check(args[2]);
            if(!r.hash().equals(args[3]) || !r.version().equals(args[4]) || r.notes().isBlank())
                throw new IllegalStateException("Unexpected published release");
            u.install(r,n->{});
            if(!u.current(r) || !r.equals(u.cached(args[2]))) throw new IllegalStateException("Install failed");
            System.out.println("PASS verified release, notes and installation: "+r.version()+" "+r.hash());
        } finally {
            try(var files=Files.walk(d)) {
                for(var path:files.sorted(Comparator.reverseOrder()).toList()) Files.delete(path);
            }
        }
    }
}
