package one;

import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.security.*;
import java.security.spec.*;
import java.util.*;
import java.util.function.LongConsumer;
import static java.nio.file.StandardCopyOption.*;

final class Updates {
    static final List<String> VERSIONS = List.of("26.1.2","26.1.1","26.1","1.21.11","1.21.8","1.21.4","1.21.1");
    static final long LIMIT = 128L << 20;
    record Release(String game, long serial, String version, String hash, long size, String notes, List<History.Entry> history) {}
    final URI base;
    final PublicKey key;
    final Path root;

    Updates(URI base, byte[] key, Path root) throws Exception {
        if (!Set.of("https","file","embedded").contains(base.getScheme()) || !base.toString().endsWith("/"))
            throw new IOException("Invalid release location");
        this.base=base;
        this.root=root;
        this.key=KeyFactory.getInstance("Ed25519").generatePublic(new X509EncodedKeySpec(key));
    }
    InputStream open(String name) throws IOException {
        if ("embedded".equals(base.getScheme())) {
            var in=Updates.class.getResourceAsStream("/feed/"+name);
            if(in==null) throw new FileNotFoundException(name);
            return in;
        }
        boolean github="github.com".equalsIgnoreCase(base.getHost());
        String prefix=name.startsWith("launcher/") ? "onestep-" : "onestep-fabric-";
        URI uri=base.resolve(github ? prefix+name : name);
        for(int hop=0;hop<=1;hop++) {
            var c=uri.toURL().openConnection();
            c.setUseCaches(false);
            c.setConnectTimeout(8000);
            c.setReadTimeout(15000);
            if(!(c instanceof HttpURLConnection h)) return c.getInputStream();
            h.setRequestProperty("User-Agent","OneStepLauncher/"+SelfUpdate.VERSION);
            h.setRequestProperty("Cache-Control","no-cache");
            h.setInstanceFollowRedirects(false);
            int code=h.getResponseCode();
            if(code==200) return h.getInputStream();
            String location=h.getHeaderField("Location");
            h.disconnect();
            if(code==404) throw new FileNotFoundException(name);
            if(!github || hop!=0 || location==null || !Set.of(301,302,303,307,308).contains(code))
                throw new IOException("Server status "+code);
            uri=uri.resolve(location);
            if(!"https".equals(uri.getScheme()) || uri.getUserInfo()!=null || uri.getPort()!=-1 ||
               !"release-assets.githubusercontent.com".equalsIgnoreCase(uri.getHost()))
                throw new SecurityException("Untrusted download host");
        }
        throw new IOException("Too many redirects");
    }
    static String hash(Path path) throws Exception {
        var digest=MessageDigest.getInstance("SHA-256");
        try(var in=new DigestInputStream(Files.newInputStream(path),digest)) {
            in.transferTo(OutputStream.nullOutputStream());
        }
        return HexFormat.of().formatHex(digest.digest());
    }
    Release check(String game) throws Exception {
        if (!VERSIONS.contains(game)) throw new IOException("Unsupported version");
        byte[] signed;
        try(var in=open(game+"/latest.bin")) { signed=in.readNBytes(65537); }
        Release release=verify(game,signed);
        Path dir=Files.createDirectories(folder(game));
        Path tmp=Files.createTempFile(dir,"release-",".part");
        try {
            Files.write(tmp,signed);
            Files.move(tmp,dir.resolve("release.bin"),ATOMIC_MOVE,REPLACE_EXISTING);
        } finally { Files.deleteIfExists(tmp); }
        return release;
    }
    Release cached(String game) {
        try {
            if(!VERSIONS.contains(game)) return null;
            try(var in=Files.newInputStream(folder(game).resolve("release.bin"))) {
                return verify(game,in.readNBytes(65537));
            }
        } catch(Exception ignored) { return null; }
    }
    Release verify(String game, byte[] signed) throws Exception {
        var sig=Signature.getInstance("Ed25519");
        sig.initVerify(key);
        if (signed.length<=64 || signed.length>65536) throw new SignatureException();
        sig.update(signed,64,signed.length-64);
        if(!sig.verify(signed,0,64)) throw new SignatureException();
        var p=new Properties();
        p.load(new ByteArrayInputStream(signed,64,signed.length-64));
        var r=new Release(game,Long.parseLong(p.getProperty("serial")),p.getProperty("version"),
            p.getProperty("hash"),Long.parseLong(p.getProperty("size")),p.getProperty("notes",""),History.decode(p.getProperty("history","")));
        if(!game.equals(p.getProperty("game")) || !r.hash.matches("[0-9a-f]{64}") ||
            r.size<1 || r.size>LIMIT || r.serial<1 || !r.version.matches("[a-zA-Z0-9._-]{1,32}"))
            throw new IOException("Invalid release");
        guard(r);
        return r;
    }
    Path folder(String game) { return root.resolve(game); }
    Path active(String game) { return folder(game).resolve("OneStep.dll"); }
    String installed(String game) throws IOException {
        Path meta=folder(game).resolve("installed");
        return Files.exists(meta) && Files.isRegularFile(active(game)) ? Files.readAllLines(meta).get(1) : "Not installed";
    }
    private void guard(Release r) throws IOException {
        Path meta=folder(r.game).resolve("installed");
        if(Files.exists(meta)) {
            var lines=Files.readAllLines(meta);
            long id=Long.parseLong(lines.getFirst());
            if(id>r.serial || (id==r.serial && !lines.get(2).equals(r.hash)))
                throw new SecurityException("Outdated or conflicting release");
        }
    }
    boolean current(Release r) throws Exception {
        Path f=active(r.game);
        return Files.isRegularFile(f) && Files.size(f)==r.size && hash(f).equals(r.hash);
    }
    void install(Release r,LongConsumer progress) throws Exception {
        Path dir=Files.createDirectories(folder(r.game)), dst=active(r.game);
        Path tmp=Files.createTempFile(dir,"download-", ".part");
        try {
            if(!current(r)) {
                download(r,tmp,".dll",progress);
                guard(r);
                if(Files.exists(dst)) Files.copy(dst,dir.resolve("previous.dll"),REPLACE_EXISTING);
                Files.move(tmp,dst,ATOMIC_MOVE,REPLACE_EXISTING);
            }
            guard(r);
            Files.write(dir.resolve("installed.tmp"),List.of(""+r.serial,r.version,r.hash),StandardCharsets.UTF_8);
            Files.move(dir.resolve("installed.tmp"),dir.resolve("installed"),ATOMIC_MOVE,REPLACE_EXISTING);
        } finally { Files.deleteIfExists(tmp); }
    }
    byte[] fetchBytes(Release r, LongConsumer progress) throws Exception {
        MessageDigest digest=MessageDigest.getInstance("SHA-256");
        ByteArrayOutputStream out=new ByteArrayOutputStream((int)Math.min(Integer.MAX_VALUE,Math.max(65536,r.size)));
        try(var in=open(r.game+"/"+r.hash+".dll")) {
            byte[] buffer=new byte[65536];
            long total=0;
            for(int n;(n=in.read(buffer))!=-1;) {
                total+=n;
                if(total>r.size) throw new SignatureException();
                digest.update(buffer,0,n);
                out.write(buffer,0,n);
                progress.accept(total);
            }
            if(total!=r.size || !HexFormat.of().formatHex(digest.digest()).equals(r.hash)) throw new SignatureException();
        }
        return out.toByteArray();
    }
    void download(Release r, Path tmp, String extension, LongConsumer progress) throws Exception {
        try(var in=open(r.game+"/"+r.hash+extension);var out=Files.newOutputStream(tmp)) {
            byte[] buffer=new byte[65536];
            long count=0;
            for(int n;(n=in.read(buffer))!=-1;) {
                count+=n;
                if(count>r.size) throw new SecurityException("Invalid size");
                out.write(buffer,0,n);
                progress.accept(count);
            }
        }
        if(Files.size(tmp)!=r.size || !hash(tmp).equals(r.hash)) throw new SignatureException();
    }
}
