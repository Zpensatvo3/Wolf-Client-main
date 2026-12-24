package one;

import javafx.animation.TranslateTransition;
import javafx.geometry.*;
import javafx.scene.control.*;
import javafx.scene.layout.*;
import javafx.scene.shape.SVGPath;
import javafx.util.Duration;

final class Changelog extends VBox {
    private final Button client=new Button("Client"),launcher=new Button("Launcher");
    private final Region pill=new Region();
    private final Label context=new Label();
    private final VBox cards=new VBox(10);
    private final ScrollPane pane=new ScrollPane(cards);
    private final TranslateTransition slide=new TranslateTransition(Duration.millis(200),pill);
    private boolean app;
    private String game="";
    private Updates.Release clientData,launcherData;

    Changelog(){
        super(19);
        setMinSize(0,0);setPrefSize(626,450);pane.setPrefViewportWidth(580);pane.setPrefViewportHeight(320);
        for(Button b:new Button[]{client,launcher}){
            b.setMinSize(108,34);b.getStyleClass().add("log-tab");
        }
        pill.setMinSize(108,34);pill.setMaxSize(108,34);pill.getStyleClass().add("log-pill");
        var tabs=new StackPane(pill,new HBox(client,launcher));
        tabs.setAlignment(Pos.CENTER_LEFT);
        tabs.getStyleClass().add("log-tabs");
        var spacer=new Region();HBox.setHgrow(spacer,Priority.ALWAYS);
        context.getStyleClass().add("dim");
        var top=new HBox(tabs,spacer,context);top.setAlignment(Pos.CENTER_LEFT);
        pane.setFitToWidth(true);pane.setHbarPolicy(ScrollPane.ScrollBarPolicy.NEVER);
        pane.setMinHeight(0);VBox.setVgrow(pane,Priority.ALWAYS);
        cards.setPadding(new Insets(0,6,5,0));
        getChildren().addAll(top,pane);
        client.setOnAction(e->select(false));
        launcher.setOnAction(e->select(true));
    }
    void select(boolean next){
        if(app==next)return;
        app=next;
        slide.stop();slide.setFromX(pill.getTranslateX());slide.setToX(app?108:0);slide.play();
        render();
    }
    void client(String target,Updates.Release data){
        if(game.equals(target) && java.util.Objects.equals(clientData,data))return;
        game=target;clientData=data;
        if(!app)render();
    }
    void launcher(Updates.Release data){
        launcherData=data;
        if(app)render();
    }
    private void render(){
        client.setOpacity(app?.65:1);launcher.setOpacity(app?1:.65);
        var entries=History.entries(app?"launcher":game,app?launcherData:clientData);
        context.setText((app?"Launcher":"Fabric "+game)+"    /    "+entries.size()+(entries.size()==1?" release":" releases"));
        cards.getChildren().clear();pane.setVvalue(0);
        if(entries.isEmpty()) cards.getChildren().add(new Label("No release notes for this version yet."));
        for(var item:entries){
            boolean latest=cards.getChildren().isEmpty();
            var title=new Label((app?"Launcher":"OneStep")+" v"+item.version());
            title.getStyleClass().add("log-title");
            var spacer=new Region();HBox.setHgrow(spacer,Priority.ALWAYS);
            var tag=new Label(latest?"Latest":"");
            if(latest)tag.getStyleClass().add("log-tag");
            var caret=new SVGPath();caret.setContent("M1 1 L6 6 L11 1");
            caret.setStyle("-fx-stroke:#bcb9ca;-fx-stroke-width:1.7;-fx-fill:transparent;");
            var header=new HBox(14,title,tag,spacer,caret);header.setAlignment(Pos.CENTER_LEFT);
            var button=new Button("",header);button.setMaxWidth(Double.MAX_VALUE);
            button.setAccessibleText(title.getText());button.getStyleClass().add("log-heading");
            header.setPrefWidth(548);button.setMinWidth(0);
            var body=new Label(item.notes().strip());body.setWrapText(true);body.setMinWidth(0);body.setPrefWidth(553);
            body.getStyleClass().add("log-copy");body.setMinHeight(Region.USE_PREF_SIZE);
            body.managedProperty().bind(body.visibleProperty());
            body.setVisible(latest);
            caret.rotateProperty().bind(javafx.beans.binding.Bindings.when(body.visibleProperty()).then(180).otherwise(0));
            button.setOnAction(e->body.setVisible(!body.isVisible()));
            var card=new VBox(6,button,body);card.getStyleClass().add(latest?"release-card":"card");
            cards.getChildren().add(card);
        }
    }
}
