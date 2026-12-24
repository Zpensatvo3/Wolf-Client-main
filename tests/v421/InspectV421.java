import java.util.*;
import java.util.jar.JarFile;
import java.nio.file.*;
import net.onestep.hybrid.AnchorTransformer;
import org.objectweb.asm.*;
import org.objectweb.asm.tree.*;

public class InspectV421 {
    static void verify(JarFile jar,String owner,String... required) throws Exception {
        var original=jar.getInputStream(jar.getJarEntry("net/minecraft/"+owner+".class")).readAllBytes();
        var node=new ClassNode();
        new ClassReader(AnchorTransformer.transform(original,12111)).accept(node,0);
        var callbacks=new HashMap<String,Integer>();
        for (MethodNode m : node.methods) for (var i:m.instructions)
            if (i instanceof MethodInsnNode call && call.owner.equals("net/onestep/hybrid/AnchorEvents"))
                callbacks.merge(call.name,1,Integer::sum);
        for (String name:required)
            if (callbacks.getOrDefault(name,0)!=(name.equals("freecamPick")?2:1)) throw new AssertionError(name+" "+callbacks);
        System.out.println("PASS Fabric 1.21.11 "+owner+" "+callbacks);
    }
    public static void main(String[] args) throws Exception {
        try(var jar=new JarFile(args[0])) {
            verify(jar,"class_310","preRender","onTick","beforeUse","beforeAttack","afterAttack");
            verify(jar,"class_746","freecamPick");
            verify(jar,"class_634","velocity");
            verify(jar,"class_897","renderState");
            verify(jar,"class_8673","combatAction");
        }
        var node=new ClassNode();
        new ClassReader(Files.readAllBytes(Path.of(args[1]))).accept(node,0);
        for(String sig:List.of("filters(ILjava/lang/String;Ljava/lang/String;)V","configure(ILjava/lang/String;Z[I)V","frame(ZLjava/lang/String;)V","stop()V","status()I","<init>()V"))
            if(node.methods.stream().noneMatch(m->(m.name+m.desc).equals(sig))) throw new AssertionError(sig);
        System.out.println("PASS embedded V421Game JNI signatures");
    }
}
