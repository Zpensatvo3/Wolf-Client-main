package one;

import javafx.application.*;
import javafx.animation.*;
import javafx.geometry.*;
import javafx.scene.*;
import javafx.scene.control.*;
import javafx.scene.layout.*;
import javafx.scene.paint.Color;
import javafx.scene.shape.StrokeLineCap;
import javafx.scene.shape.StrokeLineJoin;
import javafx.scene.shape.Circle;
import javafx.scene.shape.SVGPath;
import javafx.scene.text.*;
import javafx.stage.*;
import javafx.util.Duration;
import java.io.*;
import java.net.*;
import java.nio.file.*;
import java.security.SignatureException;
import java.util.*;
import java.util.concurrent.*;
import java.util.prefs.Preferences;

public final class Launcher extends Application {
    private final Changelog log=new Changelog();
    private final VBox page=new VBox(16);
    private final ComboBox<String> versions=new ComboBox<>();
    private final Button action=new Button(), notice=new Button();
    private String previousVersion;
    private final Label clientVersion=new Label(), launcherStatus=new Label();
    private final Button restart=new Button();
    private final Label status=new Label(), installed=new Label(), title=new Label(), notes=new Label(), release=new Label();
    private final ProgressBar progress=new ProgressBar();
    private final CheckBox automatic=new CheckBox("Install client updates automatically");
    private final List<Button> nav=new ArrayList<>();
    private final ExecutorService worker=Executors.newSingleThreadExecutor(Thread.ofPlatform().daemon().factory());
    private final Node art=Art.landscape();
    private final String[] pages={"Home","Versions","Changelog","Settings"};
    private final String[] icons={
        "M2 8 L9 2 16 8 V16 H11 V11 H7 V16 H2 Z",
        "M1 5 L9 1 17 5 9 9 Z M1 9 L9 13 17 9 M1 13 L9 17 17 13",
        "M3 2 H15 V16 H3 Z M6 6 H12 M6 9 H12 M6 12 H10",
        "M2 4 H6 M10 4 H16 M2 9 H10 M14 9 H16 M2 14 H4 M8 14 H16 M6 2 V6 M13 7 V11 M7 12 V16"};
    private final Preferences prefs=Preferences.userRoot().node("OneStep/Launcher");
    private Font normal,bold;
    private double dx,dy;
    private boolean local,preview;
    private Updates updates;
    private Updates.Release available;
    private String game;
    private Path data;
    private int currentPage;

    private Font font(boolean strong,int size) {
        return new Font((strong?bold:normal).getName(),size);
    }
    private Label label(String text,int size,String style) {
        var l=new Label(text);l.setFont(font(size>=14,size));
        if(!style.isEmpty())l.getStyleClass().add(style);
        return l;
    }
    private static Region space() {
        var r=new Region(); HBox.setHgrow(r,Priority.ALWAYS); VBox.setVgrow(r,Priority.ALWAYS);return r;
    }
    private static HBox row(double gap,Node... nodes) {
        var box=new HBox(gap,nodes);box.setAlignment(Pos.CENTER_LEFT);return box;
    }
    private static SVGPath icon(String d,String color) {
        var s=new SVGPath();s.setContent(d);s.setFill(null);s.setStroke(Color.web(color));
        s.setStrokeLineCap(StrokeLineCap.ROUND);s.setStrokeLineJoin(StrokeLineJoin.ROUND);s.setStrokeWidth(1.55);
        return s;
    }
    private static <T extends Region> T card(T node) {node.getStyleClass().add("card");return node;}
    private Button button(String text,String path,Runnable run) {
        var b=new Button(text,icon(path,"#cccbd8"));b.setOnAction(e->run.run());return b;
    }
    private void show(int index) {
        currentPage=index;
        title.setText(pages[index]);
        for(int i=0;i<nav.size();i++) {
            var b=nav.get(i);b.getStyleClass().remove("selected");
            if(index==i)b.getStyleClass().add("selected");
            ((SVGPath)b.getGraphic()).setStroke(Color.web(index==i?"#ba87ff":"#9998aa"));
        }
        page.getChildren().clear();
        if(index==0) {
            var copy=new VBox(8,row(7,new Circle(3.5,Color.web("#ba8aff")),label("FABRIC    /    WINDOWS  X64",11,"")),
                label("OneStep Client",35,""),release);
            copy.setAlignment(Pos.CENTER_LEFT);copy.setPadding(new Insets(0,0,0,27));
            page.getChildren().add(new StackPane(art,copy));
        }
        if(index==0) {
            var manage=button("Versions","M2 6 H12 M7 1 L12 6 7 11",()->show(1));
            var selection=row(12,new VBox(5,label("OneStep Client",15,""),installed),space(),manage,action);
            page.getChildren().add(card(new VBox(11,selection,progress,status)));
        }
        if(index==1) {
            var mark=new StackPane(Art.bolt());
            mark.setMinSize(46,46);mark.setMaxSize(46,46);
            mark.setStyle("-fx-background-color:#8f43fc;-fx-background-radius:14");
            var header=row(16,mark,new VBox(5,clientVersion,installed),space(),action);
            var client=new VBox(17,row(8,new Circle(3.5,Color.web("#bc90ff")),label("CLIENT RELEASE",11,"accent"),
                space(),label("Windows x64",12,"dim")),header,progress,row(8,status,space(),
                button("Release notes","M2 6 H12 M7 1 L12 6 7 11",()->show(2))));
            client.getStyleClass().add("release-card");
            var compatibility=card(row(14,icon(icons[1],"#bc91ff"),
                new VBox(5,label("Minecraft compatibility",15,""),label("Fabric loader",12,"dim")),space(),versions));
            var launcher=card(row(14,icon("M1 2 H17 V13 H1 Z M9 13 V17 M5 17 H13","#bc91ff"),
                new VBox(5,label("OneStep Launcher",15,""),launcherStatus),space(),label("v"+SelfUpdate.VERSION,14,"accent")));
            page.getChildren().addAll(client,label("Compatibility",14,"dim"),compatibility,
                label("Application",14,"dim"),launcher);
        } else if(index==2) {
            page.getChildren().add(log);
            VBox.setVgrow(log,Priority.ALWAYS);
        } else if(index==0) {
            var heading=row(9,label("Latest changes",16,""),space(),label("Fabric  "+game,12,"dim"));
            heading.getChildren().add(button("","M1 6 H13 M8 1 L13 6 8 11",()->{log.select(false);show(2);}));
            var scroll=new ScrollPane(notes);scroll.setFitToWidth(true);scroll.setHbarPolicy(ScrollPane.ScrollBarPolicy.NEVER);
            VBox.setVgrow(scroll,Priority.ALWAYS);
            page.getChildren().add(new VBox(8,heading,scroll));
            VBox.setVgrow(page.getChildren().getLast(),Priority.ALWAYS);
        } else {
            var refresh=button("Check for updates","M14 6 A7 7 0 1 0 14 11 M14 1 V6 H9",()->{
                show(0);
                check(false);
            });
            refresh.disableProperty().bind(versions.disabledProperty());
            var folder=button("Open client folder","M1 3 H7 L9 5 H17 V15 H1 Z",this::openFolder);
            var path=label(data.resolve(game).toString(),12,"dim");path.setWrapText(true);
            page.getChildren().addAll(label("Updates",18,""),card(new VBox(12,automatic,
                label("Launcher updates install separately on the next start.",12,"dim"),refresh)),
                label("Storage",18,""),card(new VBox(9,path,folder)),
                label(local?"Release source  ·  Local preview":"Release source  ·  HTTPS",13,"dim"));
        }
        page.setSpacing(15);
        var fade=new FadeTransition(Duration.millis(180),page);fade.setFromValue(.45);fade.setToValue(1);fade.play();
        var slide=new TranslateTransition(Duration.millis(210),page);slide.setFromY(6);slide.setToY(0);slide.play();
    }
    private void openFolder(){
        try { getHostServices().showDocument(Files.createDirectories(data.resolve(game)).toUri().toString()); }
        catch(IOException e) { new Alert(Alert.AlertType.ERROR,"Cannot open the client folder.").show(); }
    }
    private void busy(boolean value){
        action.setDisable(value);versions.setDisable(value);automatic.setDisable(value);
    }
    private void ready(String text,String path,Runnable next){
        busy(false);action.setText(text);action.setGraphic(icon(path,"#ffffff"));action.setOnAction(e->next.run());
    }
    private void failed(Exception e) {
        e.printStackTrace();
        Platform.runLater(()->{
            progress.setProgress(0);
            status.setText(e instanceof FileNotFoundException||e instanceof NoSuchFileException?"No release available for this version.":
                e instanceof SignatureException || e instanceof SecurityException?"Verification failed. Update rejected.":
                e instanceof FileSystemException?"Check file permissions and close the client.":"Update unavailable. Check the release source.");
            ready("Check again","M14 6 A7 7 0 1 0 14 11 M14 1 V6 H9",()->check(false));
        });
    }
    private void checkLauncher() {
        if(local || preview) {
            launcherStatus.setText(local?"Local preview":"Automatic updates");
            return;
        }
        launcherStatus.setText("Checking for updates...");
        Thread.startVirtualThread(()->{
            try {
                var service=SelfUpdate.production();
                var cached=service.notes();
                if(cached!=null) Platform.runLater(()->log.launcher(cached));
                String next=service.stage(SelfUpdate.VERSION);
                var latest=service.notes();
                if(latest!=null) Platform.runLater(()->log.launcher(latest));
                Platform.runLater(()->{
                    if(next==null) {
                        launcherStatus.setText("Up to date");
                        return;
                    }
                    launcherStatus.setText("v"+next+" ready for the next launch");
                    restart.setText("Restart to update");
                    restart.setManaged(true); restart.setVisible(true);
                    restart.setOnAction(e->{
                        busy(true);
                        Thread.startVirtualThread(()->{
                            try {
                                if(service.launchNewer()){Platform.exit();return;}
                            } catch(Exception ex){ex.printStackTrace();}
                            Platform.runLater(()->{
                                launcherStatus.setText("Restart failed. Try again.");
                                busy(false);
                            });
                        });
                    });
                });
            } catch(Exception ex) {
                Platform.runLater(()->launcherStatus.setText("Could not verify launcher update"));
            }
        });
    }
    private void displayRelease(Updates.Release r,boolean cached) {
        log.client(game,r);
        String name="OneStep v"+r.version();
        clientVersion.setText(name);
        release.setText(name+"    /    Fabric "+game+(cached?"  (cached)":""));
        notes.setText(r.notes().strip());
    }
    private void notifyRelease(String text) {
        notice.setText(text);
        notice.setVisible(!text.isEmpty());
        notice.setManaged(notice.isVisible());
    }
    private void check(boolean auto) {
        notifyRelease("");
        previousVersion=null;
        action.setGraphic(null);
        busy(true);action.setText("Checking…");status.setText("Checking for updates…");progress.setProgress(-1);
        installed.setText("Fabric  ·  "+game);release.setText("OneStep Client");notes.setText("No release notes available.");
        log.client(game,null);
        available=null;clientVersion.setText("OneStep Client");
        worker.execute(()->{
            try {
                var version=updates.installed(game);
                var cached=updates.cached(game);
                Platform.runLater(()->{
                    installed.setText(version.equals("Not installed") ? version : "Installed  /  v"+version);
                    if(cached!=null) displayRelease(cached,true);
                });
                var r=updates.check(game);
                boolean same=updates.current(r);
                if(same)updates.install(r,n->{});
                Platform.runLater(()->{
                    available=r;displayRelease(r,false);
                    if(!version.equals("Not installed") && (!same || !version.equals(r.version()))) {
                        previousVersion=version;
                        notifyRelease((version.equals(r.version())?"Repair available":"Update available")+"  "+r.version());
                    }
                    if(same) complete();
                    else if(auto && automatic.isSelected() && !version.equals("Not installed")) download();
                    else {
                        progress.setProgress(0);
                        status.setText(String.format(Locale.ROOT,"Verified release   ·   %.1f MB",r.size()/1e6));
                        ready(version.equals("Not installed")?"Install client":"Update client","M8 1 V11 M3 6 L8 11 13 6 M1 13 V16 H15 V13",this::download);
                    }
                });
            }catch(Exception ex){failed(ex);}
        });
    }
    private void complete(){
        if(previousVersion!=null)
            notifyRelease((previousVersion.equals(available.version())?"Repaired":"Updated to")+"  "+available.version()+"   /   Changelog");
        installed.setText("Installed  /  v"+available.version());progress.setProgress(1);
        status.setText("Up to date   ·   File verified");
        ready("Inject","M3 2 L14 8 L3 14 Z",this::inject);
    }
    private void inject(){
        var r=available;
        if(r==null){status.setText("No release selected.");return;}
        busy(true);action.setText("Injecting…");action.setGraphic(null);
        status.setText("Downloading & verifying in memory…");progress.setProgress(-1);
        worker.execute(()->{
            try {
                byte[] dll=updates.fetchBytes(r,count->{
                    if(r.size()>0) Platform.runLater(()->progress.setProgress((double)count/r.size()));
                });
                Platform.runLater(()->{status.setText("Injecting into Minecraft…");progress.setProgress(-1);});
                long pid=Injector.inject(dll);
                Platform.runLater(()->{
                    progress.setProgress(1);
                    status.setText("Injected into Minecraft (PID "+pid+")");
                    ready("Inject","M3 2 L14 8 L3 14 Z",this::inject);
                });
            }catch(Exception e){
                Platform.runLater(()->{
                    progress.setProgress(0);
                    status.setText(e.getMessage()!=null?e.getMessage():"Injection failed.");
                    ready("Inject","M3 2 L14 8 L3 14 Z",this::inject);
                });
            }
        });
    }
    private void download(){
        status.setText("Downloading "+available.version()+"...");
        busy(true);action.setText("Installing…");action.setGraphic(null);
        var r=available;
        worker.execute(()->{
            try {
                long start=System.nanoTime();
                long[] last={0};
                updates.install(r,count->{
                    long now=System.nanoTime();
                    if(now-last[0]<80_000_000 && count<r.size())return;
                    last[0]=now;
                    double rate=count*1e9/Math.max(1,now-start);
                    Platform.runLater(()->{
                        progress.setProgress((double)count/r.size());
                        status.setText(String.format(Locale.ROOT,"%d%%   ·   %.1f MB/s   ·   %.0f s left",100*count/r.size(),rate/1e6,(r.size()-count)/rate));
                    });
                });
                Platform.runLater(this::complete);
            }catch(Exception e){failed(e);}
        });
    }
    @Override public void start(Stage stage) throws Exception {
        String shot=System.getProperty("preview");
        preview=shot!=null;
        String source=new String(getClass().getResourceAsStream("/feed.txt").readAllBytes()).trim();
        local=source.isEmpty();

        data=preview?Files.createTempDirectory("launcher-preview"):Path.of(System.getenv().getOrDefault("LOCALAPPDATA",System.getProperty("user.home")),"OneStep",local?"Preview":"Client");
        try(var der=getClass().getResourceAsStream("/release.der")){
            if(der==null)throw new IOException("Missing release public key");
            updates=new Updates(local?URI.create("embedded:/feed/"):URI.create(source),der.readAllBytes(),data);
        }
        normal=Font.loadFont(getClass().getResourceAsStream("/Inter-Text.ttf"),13);
        bold=Font.loadFont(getClass().getResourceAsStream("/Inter-SemiBold.ttf"),13);
        game=preview?"1.21.11":prefs.get("version","1.21.11");
        if(!Updates.VERSIONS.contains(game))game="1.21.11";
        versions.getItems().addAll(Updates.VERSIONS);versions.setValue(game);versions.setPrefWidth(126);
        versions.setOnAction(e->{game=versions.getValue();prefs.put("version",game);show(currentPage);check(true);});
        automatic.setSelected(!preview && prefs.getBoolean("auto."+local,!local));
        automatic.setOnAction(e->prefs.putBoolean("auto."+local,automatic.isSelected()));
        action.getStyleClass().add("primary");action.setFont(font(true,13));
        for(Label l:List.of(status,installed)){l.getStyleClass().add("dim");l.setFont(font(false,12));}
        release.setFont(font(false,13));release.setTextFill(Color.web("#dbdaeb"));
        notes.setWrapText(true);notes.getStyleClass().add("dim");notes.setLineSpacing(6);notes.setFont(font(false,13));
        progress.setMaxWidth(Double.MAX_VALUE);progress.setPrefHeight(4);
        var logo=new StackPane(Art.bolt());logo.setStyle("-fx-background-color:#9345ff;-fx-background-radius:11;");
        logo.setMinSize(36,36);logo.setMaxSize(36,36);
        var brand=row(11,logo,label("OneStep",19,""));brand.setPadding(new Insets(0,0,28,7));
        var side=new VBox(6,brand);side.setMinWidth(185);side.setPrefWidth(185);side.setMaxWidth(185);side.getStyleClass().add("side");
        for(int i=0;i<pages.length;i++){
            int id=i;var b=button(pages[i],icons[i],()->show(id));nav.add(b);b.getStyleClass().add("nav");side.getChildren().add(b);
        }
        var footer=new VBox(6,row(7,new Circle(3,Color.web(local?"#bd8eff":"#68d9b0")),label(local?"Local preview":"Release channel",12,"")),
            label("Launcher  "+SelfUpdate.VERSION,11,"micro"));footer.setPadding(new Insets(0,0,0,11));
        clientVersion.setFont(font(true,23));
        launcherStatus.getStyleClass().add("dim");
        launcherStatus.setFont(font(false,12));
        restart.setManaged(false);restart.setVisible(false);
        restart.getStyleClass().add("selected");
        restart.disableProperty().bind(versions.disabledProperty());
        side.getChildren().addAll(space(),restart,footer);
        title.setFont(font(true,15));
        var close=button("","M1 1 L12 12 M12 1 L1 12",stage::close);close.getStyleClass().add("close");
        notice.getStyleClass().add("selected");
        notice.setStyle("-fx-text-fill:#cfa8ff");
        notice.setMaxWidth(360);
        notice.setOnAction(e->{log.select(false);show(2);});
        var top=row(4,title,space(),notice,button("","M1 7 H13",()->stage.setIconified(true)),close);
        top.setMinHeight(60);top.setPrefHeight(60);
        page.setMinSize(0,0);
        top.setOnMousePressed(e->{dx=e.getScreenX()-stage.getX();dy=e.getScreenY()-stage.getY();});
        top.setOnMouseDragged(e->{stage.setX(e.getScreenX()-dx);stage.setY(e.getScreenY()-dy);});
        var body=new VBox(top,page);body.setMinWidth(0);body.setPadding(new Insets(0,24,19,24));VBox.setVgrow(page,Priority.ALWAYS);
        HBox.setHgrow(body,Priority.ALWAYS);
        var scene=new Scene(new HBox(side,body),861,550,Color.TRANSPARENT);
        scene.getStylesheets().add(getClass().getResource("/style.css").toExternalForm());
        stage.initStyle(StageStyle.TRANSPARENT);stage.setScene(scene);stage.setTitle("OneStep Launcher");stage.setResizable(false);
        if(preview && Boolean.getBoolean("launcherNotes"))log.select(true);
        show(preview ? Integer.getInteger("page",0) : 0);stage.show();stage.getIcons().add(logo.snapshot(null,null));check(true);checkLauncher();
        if(preview) {
            var pause=new PauseTransition(Duration.seconds(local?1.2:5));
            pause.setOnFinished(e->{
                try {
                    javax.imageio.ImageIO.write(javafx.embed.swing.SwingFXUtils.fromFXImage(scene.snapshot(null),null),"png",new File(shot));
                }catch(Exception ex){ex.printStackTrace();}
                Platform.exit();
            });pause.play();
        }
    }
    @Override public void stop(){worker.shutdownNow();}
}
