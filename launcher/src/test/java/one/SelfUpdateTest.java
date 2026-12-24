package one;

import java.nio.file.*;
import java.security.SignatureException;
import java.util.Comparator;
import java.util.jar.*;

public final class SelfUpdateTest {
    static void publish(Path dir,String v,int serial) throws Exception {
        Manifest mf=new Manifest();
        mf.getMainAttributes().putValue("Manifest-Version","1.0");
        mf.getMainAttributes().putValue("Main-Class","one.Main");
        try(var jar=new JarOutputStream(Files.newOutputStream(dir.resolve("app.jar")),mf)){
            jar.putNextEntry(new JarEntry("launcher-version.txt"));
            jar.write(v.getBytes(java.nio.charset.StandardCharsets.UTF_8));
            jar.closeEntry();
        }
        Publish.main(new String[]{dir.resolve("test.key").toString(),dir.resolve("feed").toString(),
            "launcher",""+serial,v,dir.resolve("app.jar").toString(),dir.resolve("notes").toString()});
    }
    public static void main(String[] args) throws Exception {
        Path d=Files.createTempDirectory("onestep-self-test");
        try {
            Publish.main(new String[]{"keys",d.resolve("test").toString()});
            Files.writeString(d.resolve("notes"),"Test");
            publish(d,"1.2.9",1);
            var u=new Updates(d.resolve("feed").toUri(),Files.readAllBytes(d.resolve("test.der")),d.resolve("install"));
            var self=new SelfUpdate(u);
            Path manifest=d.resolve("feed/launcher/latest.bin");
            byte[] previous=Files.readAllBytes(manifest);
            assert self.stage("1.2.8").equals("1.2.9");
            Path first=self.newer("1.2.8");
            assert first!=null && self.newer("1.2.9")==null;
            assert self.stage("1.2.9")==null;
            publish(d,"1.2.10",2);
            var hash=Updates.hash(d.resolve("app.jar"));
            var payload=d.resolve("feed/launcher/"+hash+".jar");
            Files.writeString(payload,"damaged");
            try{self.stage("1.2.9");throw new AssertionError();}catch(SignatureException expected){}
            assert first.equals(self.newer("1.2.8"));
            Files.copy(d.resolve("app.jar"),payload,StandardCopyOption.REPLACE_EXISTING);
            assert self.stage("1.2.9").equals("1.2.10");
            var second=self.newer("1.2.9");
            assert Updates.hash(second).equals(hash);
            Files.write(manifest,previous);
            try{self.stage("1.2.8");throw new AssertionError();}catch(SecurityException expected){}
            previous[0]^=1;
            Files.write(manifest,previous);
            try{self.stage("1.2.9");throw new AssertionError();}catch(SignatureException expected){}
            assert second.equals(self.newer("1.2.9"));
            Files.writeString(second,"corrupt");
            assert self.newer("1.2.9")==null;
            System.out.println("PASS launcher upgrade, numeric versions, offline cache, corruption, signature, rollback");
        } finally {
            try(var walk=Files.walk(d)){
                for(var path:walk.sorted(Comparator.reverseOrder()).toList())Files.delete(path);
            }
        }
    }
}
