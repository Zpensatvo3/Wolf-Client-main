package one;

import java.io.*;
import java.util.*;
import java.util.zip.*;
import static java.nio.charset.StandardCharsets.UTF_8;

final class History {
    record Entry(String version,String notes) {}

    static String encode(Updates.Release previous) throws IOException {
        var bytes=new ByteArrayOutputStream();
        try(var out=new DataOutputStream(new GZIPOutputStream(bytes))) {
            out.writeInt(previous.history().size()+1);
            out.writeUTF(previous.version());
            out.writeUTF(previous.notes());
            for(var item:previous.history()) {
                out.writeUTF(item.version());
                out.writeUTF(item.notes());
            }
        }
        return Base64.getEncoder().encodeToString(bytes.toByteArray());
    }
    static List<Entry> decode(String text) throws IOException {
        if(text.isEmpty())return List.of();
        try(var in=new DataInputStream(new GZIPInputStream(new ByteArrayInputStream(Base64.getDecoder().decode(text))))) {
            int count=in.readInt();
            if(count<0 || count>4096)throw new IOException("Invalid history size");
            var entries=new ArrayList<Entry>();
            for(int i=0;i<count;i++) entries.add(new Entry(in.readUTF(),in.readUTF()));
            return List.copyOf(entries);
        }
    }
    static List<Entry> entries(String channel, Updates.Release release) {
        var list=new LinkedHashMap<String,String>();
        if(channel.equals("launcher")) add(list,SelfUpdate.VERSION,"/launcher-notes.txt");
        if(release!=null && channel.equals(release.game())){
            list.putIfAbsent(release.version(),release.notes());
            for(var entry:release.history())list.putIfAbsent(entry.version(),entry.notes());
        }
        if(channel.equals("launcher")){
            add(list,"1.2.0","/history/launcher-1.2.0.txt");
            add(list,"1.1.0","/history/launcher-1.1.0.txt");
        } else if(channel.equals("1.21.11")){
            add(list,"0.1.0","/history/client-0.1.0.txt");
            add(list,"2026.12.24.1","/history/client-2026.12.24.1.txt");
        }
        return list.entrySet().stream().map(e->new Entry(e.getKey(),e.getValue())).toList();
    }
    private static void add(Map<String,String> entries,String version,String path) {
        try(var in=History.class.getResourceAsStream(path)){
            if(in!=null)entries.putIfAbsent(version,new String(in.readAllBytes(),UTF_8).strip());
        } catch(IOException e){throw new UncheckedIOException(e);}
    }
}
