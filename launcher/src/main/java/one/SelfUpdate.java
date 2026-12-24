package one;

import java.io.*;
import java.net.URI;
import java.nio.file.*;
import java.util.jar.JarFile;
import java.util.concurrent.TimeUnit;
import static java.nio.file.StandardCopyOption.*;
import static java.nio.charset.StandardCharsets.UTF_8;

/** Keep the original shortcut valid even while Windows locks the running JAR. */
final class SelfUpdate {
    static final String VERSION=resource("launcher-version.txt");
    private static final String CHANNEL="launcher";
    private final Updates updates;
    private final Path dir;
    private final Path receipt;
    private static String resource(String name) {
        try(var in=SelfUpdate.class.getResourceAsStream("/"+name)){
            return new String(in.readAllBytes(),UTF_8).trim();
        } catch(IOException e){throw new UncheckedIOException(e);}
    }
    static SelfUpdate production() throws Exception {
        String feed=resource("feed.txt");
        if(feed.isEmpty() || System.getProperty("preview")!=null) return null;
        Path root=Path.of(System.getenv().getOrDefault("LOCALAPPDATA",System.getProperty("user.home")),"OneStep");
        try(var in=SelfUpdate.class.getResourceAsStream("/release.der")){
            return new SelfUpdate(new Updates(URI.create(feed),in.readAllBytes(),root));
        }
    }
    SelfUpdate(Updates updates) {
        this.updates=updates;
        dir=updates.folder(CHANNEL);
        receipt=dir.resolve("active.bin");
    }
    static long number(String v){
        if(!v.matches("(0|[1-9][0-9]{0,4})(\\.(0|[1-9][0-9]{0,4})){2}"))
            throw new IllegalArgumentException("Expected major.minor.patch");
        long n=0;
        for(String part:v.split("\\.")) n=100000*n+Long.parseLong(part);
        return n;
    }
    private Path jar(Updates.Release r){return dir.resolve(r.hash()+".jar");}
    private Updates.Release active() throws Exception {
        if(!Files.isRegularFile(receipt))return null;
        try(var in=Files.newInputStream(receipt)){
            return updates.verify(CHANNEL,in.readNBytes(65537));
        }
    }
    private boolean valid(Updates.Release r) throws Exception {
        Path path=jar(r);
        if(!Files.isRegularFile(path,LinkOption.NOFOLLOW_LINKS) || Files.size(path)!=r.size() ||
            !Updates.hash(path).equals(r.hash())) return false;
        try(var pack=new JarFile(path.toFile())){
            if(!"one.Main".equals(pack.getManifest().getMainAttributes().getValue("Main-Class")))return false;
            try(var in=pack.getInputStream(pack.getJarEntry("launcher-version.txt"))){
                return new String(in.readAllBytes(),UTF_8).trim().equals(r.version());
            }
        }
    }
    Updates.Release notes() {
        try {
            var file=dir.resolve("notes.bin");
            if(!Files.isRegularFile(file))return active();
            try(var in=Files.newInputStream(file)){
                return updates.verify(CHANNEL,in.readNBytes(65537));
            }
        } catch(Exception e){return null;}
    }
    // Commit the signed pointer only after the complete, immutable JAR is verified.
    String stage(String running) throws Exception {
        byte[] bytes;
        try(var in=updates.open("launcher/latest.bin")){bytes=in.readNBytes(65537);}
        var next=updates.verify(CHANNEL,bytes);
        if(number(next.version())<number(running))return null;
        if(next.version().equals(running)) {
            Files.createDirectories(dir);
            Path tmp=Files.createTempFile(dir,"notes-",".tmp");
            try {
                Files.write(tmp,bytes);
                Files.move(tmp,dir.resolve("notes.bin"),ATOMIC_MOVE,REPLACE_EXISTING);
            } finally {Files.deleteIfExists(tmp);}
            return null;
        }
        Files.createDirectories(dir);
        try(var lockFile=java.nio.channels.FileChannel.open(dir.resolve("update.lock"),
                StandardOpenOption.CREATE,StandardOpenOption.WRITE);var lock=lockFile.lock()){
            var old=active();
            if(old!=null && (number(next.version())<number(old.version()) || next.serial()<old.serial() ||
                (next.version().equals(old.version()) && !next.hash().equals(old.hash()))))
                throw new SecurityException("Launcher rollback rejected");
            Path tmp=Files.createTempFile(dir,"launcher-",".part");
            try {
                if(!valid(next)) {
                    updates.download(next,tmp,".jar",ignored->{});
                    Files.move(tmp,jar(next),ATOMIC_MOVE,REPLACE_EXISTING);
                    if(!valid(next))throw new SecurityException("Invalid launcher package");
                }
                Files.write(tmp,bytes);
                Files.move(tmp,receipt,ATOMIC_MOVE,REPLACE_EXISTING);
                return next.version();
            } finally {Files.deleteIfExists(tmp);}
        }
    }
    Path newer(String running) throws Exception {
        var r=active();
        return r!=null && number(r.version())>number(running) && valid(r) ? jar(r) : null;
    }
    boolean launchNewer() throws Exception {
        Path next=newer(VERSION);
        if(next==null)return false;
        Path java=Path.of(System.getProperty("java.home"),"bin","javaw.exe");
        if(!Files.exists(java))java=java.resolveSibling("java.exe");
        var child=new ProcessBuilder(java.toString(),"-jar",next.toString()).inheritIO().start();
        return !child.waitFor(900,TimeUnit.MILLISECONDS);
    }
}
