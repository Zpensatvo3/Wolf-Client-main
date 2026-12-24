package one;

import java.nio.file.*;
import java.security.*;
import java.util.Comparator;

public class UpdateTest {
    static final String GAME="1.21.11";
    static void publish(Path d,int id) throws Exception {
        Files.writeString(d.resolve("client"),"test payload "+id);
        Publish.main(new String[]{d.resolve("test.key").toString(),d.resolve("feed").toString(),GAME,
            ""+id,"dev."+id,d.resolve("client").toString(),d.resolve("notes").toString()});
    }
    public static void main(String[] args) throws Exception {
        Path d=Files.createTempDirectory("updates-test");
        try {
            Publish.main(new String[]{"keys",d.resolve("test").toString()});
            Files.writeString(d.resolve("notes"),"Türkçe");
            publish(d,1);
            Path feed=d.resolve("feed"),folder=feed.resolve(GAME),meta=folder.resolve("latest.bin");
            var u=new Updates(feed.toUri(),Files.readAllBytes(d.resolve("test.der")),d.resolve("local"));
            var first=u.check(GAME);
            assert first.notes().equals("Türkçe");
            byte[] old=Files.readAllBytes(meta);
            u.install(first,n->{});
            assert u.current(first);
            assert u.installed(GAME).equals("dev.1");
            publish(d,2);
            var second=u.check(GAME);
            Files.writeString(folder.resolve(second.hash()+".dll"),"test payload X");
            try {u.install(second,n->{});throw new AssertionError();}catch(SignatureException expected){}
            assert u.current(first);
            publish(d,2);
            u.install(second,n->{});
            assert u.current(second);
            assert Updates.hash(u.folder(GAME).resolve("previous.dll")).equals(first.hash());
            Files.write(meta,old);
            try {u.check(GAME);throw new AssertionError();}catch(SecurityException expected){}
            old[0]^=1;
            Files.write(meta,old);
            try {u.check(GAME);throw new AssertionError();}catch(SignatureException expected){}
            assert u.current(second);
            assert u.cached(GAME).equals(second);
            Files.write(u.folder(GAME).resolve("release.bin"),old);
            assert u.cached(GAME)==null;
            Files.writeString(u.active(GAME),"damaged file");
            assert !u.current(second);
            publish(d,2);
            u.install(u.check(GAME),n->{});
            assert u.current(second);
            for(int id=3;id<=5;id++){
                Files.writeString(d.resolve("notes"),"History "+id);
                Publish.main(new String[]{d.resolve("test.key").toString(),feed.toString(),GAME,
                    ""+id,"dev."+id,d.resolve("client").toString(),d.resolve("notes").toString(),
                    meta.toString(),d.resolve("test.der").toString()});
            }
            var latest=u.check(GAME);
            assert latest.history().size()==3;
            assert latest.history().getFirst().notes().equals("History 4");
            assert latest.history().getLast().equals(new History.Entry("dev.2",second.notes()));
            assert History.entries("launcher",latest).stream().noneMatch(e->e.version().startsWith("dev."));
            assert u.cached(GAME).equals(latest);
            System.out.println("PASS signed history, ordering, channel separation and cache");
            System.out.println("PASS install, notes, corruption, backup, rollback, signature, repair");
        } finally {
            try(var walk=Files.walk(d)){
                for(Path p:walk.sorted(Comparator.reverseOrder()).toList()) Files.delete(p);
            }
        }
    }
}
