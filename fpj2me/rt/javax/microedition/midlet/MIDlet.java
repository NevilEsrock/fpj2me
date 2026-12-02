package javax.microedition.midlet;
public abstract class MIDlet {
    static java.util.Hashtable props = new java.util.Hashtable();
    static MIDlet current;
    protected MIDlet() { current = this; }
    protected abstract void startApp() throws MIDletStateChangeException;
    protected abstract void pauseApp();
    protected abstract void destroyApp(boolean unconditional) throws MIDletStateChangeException;
    public final void notifyDestroyed() { System.exit(0); }
    public final void notifyPaused() {}
    public final void resumeRequest() {}
    public final String getAppProperty(String key) { return (String) props.get(key); }
    public final boolean platformRequest(String url) throws javax.microedition.io.ConnectionNotFoundException { return false; }
    public final int checkPermission(String p) { return 1; }
    void start0() throws MIDletStateChangeException { startApp(); }
}
