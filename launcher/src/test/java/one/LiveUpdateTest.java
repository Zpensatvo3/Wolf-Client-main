package one;

import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;
import javafx.application.Platform;
import javafx.scene.control.*;
import javafx.stage.Stage;

public class LiveUpdateTest {
    public static void main(String[] args) throws Exception {
        Path root=Path.of(System.getenv("LOCALAPPDATA"));
        if(!root.getFileName().toString().startsWith("OneStepTest-")) throw new IllegalArgumentException();
        Path dir=Files.createDirectories(root.resolve("OneStep/Client/1.21.11"));
        Files.writeString(dir.resolve("OneStep.dll"),"old version",StandardOpenOption.CREATE_NEW);
        Files.write(dir.resolve("installed"),List.of("1","old","original"),StandardOpenOption.CREATE_NEW);
        var started=new CompletableFuture<Stage>();
        Platform.startup(()->{
            try {
                var app=new Launcher();
                Stage s=new Stage();
                app.start(s);
                started.complete(s);
            }catch(Throwable e){started.completeExceptionally(e);}
        });
        try {
            Stage stage=started.get(15,TimeUnit.SECONDS);
            for(int i=0;i<100 && !Files.exists(dir.resolve("previous.dll"));i++)Thread.sleep(500);
            Thread.sleep(600);
            if(!Files.readString(dir.resolve("previous.dll")).equals("old version") ||
                !Updates.hash(dir.resolve("OneStep.dll")).equals(args[0])) throw new AssertionError();
            var seen=new CompletableFuture<Boolean>();
            Platform.runLater(()->{
                try {
                    var scene=stage.getScene();
                    Button notification=(Button)scene.getRoot().lookupAll(".button").stream()
                        .filter(x->x instanceof Button b && b.getText().startsWith("Updated to ")).findFirst().orElseThrow();
                    notification.fire();
                    scene.getRoot().applyCss();scene.getRoot().layout();
                    seen.complete(scene.getRoot().lookupAll(".label").stream()
                        .anyMatch(x->x instanceof Label l && l.getText().contains(args[1])));
                } catch(Throwable t){seen.completeExceptionally(t);}
            });
            if(!seen.get(5,TimeUnit.SECONDS))throw new AssertionError("Missing changelog");
            System.out.println("PASS automatic startup update, backup, notification and changelog");
        } finally {Platform.exit();}
    }
}
