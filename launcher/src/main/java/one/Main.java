package one;

public final class Main {
    public static void main(String[] args) {
        try {
            var updater=SelfUpdate.production();
            if(updater!=null && updater.launchNewer())return;
        } catch(Exception ex) {
            System.err.println("Starting bundled launcher: "+ex.getMessage());
        }
        javafx.application.Application.launch(Launcher.class,args);
    }
}
