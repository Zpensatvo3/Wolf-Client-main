package one;

import java.io.*;
import java.nio.file.*;
import java.security.*;
import java.security.spec.*;
import java.util.*;

public final class Publish {
    public static void main(String[] a) throws Exception {
        if(a.length==2 && a[0].equals("keys")) {
            var pair=KeyPairGenerator.getInstance("Ed25519").generateKeyPair();
            Files.write(Path.of(a[1]+".key"),pair.getPrivate().getEncoded(),StandardOpenOption.CREATE_NEW);
            Files.write(Path.of(a[1]+".der"),pair.getPublic().getEncoded(),StandardOpenOption.CREATE_NEW);
            return;
        }
        if((a.length!=7 && a.length!=9) || (!Updates.VERSIONS.contains(a[2]) && !a[2].equals("launcher")) || Long.parseLong(a[3])<1 ||
            !a[4].matches("[a-zA-Z0-9._-]{1,32}"))
            throw new IllegalArgumentException("key feed game serial version dll notes");
        var key=KeyFactory.getInstance("Ed25519").generatePrivate(new PKCS8EncodedKeySpec(Files.readAllBytes(Path.of(a[0]))));
        var dir=Files.createDirectories(Path.of(a[1],a[2]));
        var dll=Path.of(a[5]);
        String hash=Updates.hash(dll);
        if(Files.size(dll)<1 || Files.size(dll)>Updates.LIMIT) throw new IOException("Invalid package size");
        var p=new Properties();
        p.setProperty("game",a[2]); p.setProperty("serial",a[3]); p.setProperty("version",a[4]);
        p.setProperty("hash",hash); p.setProperty("size",""+Files.size(dll)); p.setProperty("notes",Files.readString(Path.of(a[6])));
        if(a.length==9) {
            Path prior=Path.of(a[7]);
            var verifier=new Updates(dir.toUri(),Files.readAllBytes(Path.of(a[8])),prior.getParent());
            var old=verifier.verify(a[2],Files.readAllBytes(prior));
            if(old.serial()>=Long.parseLong(a[3]))throw new IOException("Non-increasing release serial");
            p.setProperty("history",History.encode(old));
        }
        var bytes=new ByteArrayOutputStream();
        p.store(bytes,null);
        if(bytes.size()>65536-64) throw new IOException("Release notes too large");
        var sig=Signature.getInstance("Ed25519");
        sig.initSign(key); sig.update(bytes.toByteArray());
        Files.copy(dll,dir.resolve(hash+(a[2].equals("launcher")?".jar":".dll")),StandardCopyOption.REPLACE_EXISTING);
        try(var out=Files.newOutputStream(dir.resolve("latest.tmp"))) {
            out.write(sig.sign()); bytes.writeTo(out);
        }
        Files.move(dir.resolve("latest.tmp"),dir.resolve("latest.bin"),StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
    }
}
