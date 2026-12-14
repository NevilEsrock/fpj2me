package javax.microedition.midlet;
import java.io.*;
import java.util.*;
/** fpjvm entry point: java javax.microedition.midlet.Launcher [index] - runs MIDlet-N of the jar manifest(s) on the classpath. */
public class Launcher {
    public static void main(String[] args) throws Exception {
        int which = 1;
        if (args.length > 0) which = Integer.parseInt(args[0]);
        String cn = null;
        InputStream in = new Object().getClass().getResourceAsStream("/META-INF/MANIFEST.MF");
        if (in != null) {
            byte[] b = new byte[in.available()]; int n = 0;
            while (n < b.length) { int c = in.read(b, n, b.length - n); if (c < 0) break; n += c; }
            String text = new String(b, 0, n);
            int i = 0; String last = null;
            Vector lines = new Vector();
            while (i < text.length()) {
                int e = text.indexOf('\n', i); if (e < 0) e = text.length();
                String ln = text.substring(i, e); if (ln.endsWith("\r")) ln = ln.substring(0, ln.length() - 1);
                if (ln.startsWith(" ") && lines.size() > 0) lines.setElementAt(((String) lines.lastElement()) + ln.substring(1), lines.size() - 1); else lines.addElement(ln);
                i = e + 1;
            }
            for (int k = 0; k < lines.size(); k++) {
                String ln = (String) lines.elementAt(k); int c = ln.indexOf(':');
                if (c > 0) MIDlet.props.put(ln.substring(0, c).trim(), ln.substring(c + 1).trim());
            }
        }
        if (args.length > 1) {   /* .jad contents and app_properties from the config: "key: value" or "key=value" lines */
            String t = args[1]; int i = 0;
            while (i < t.length()) {
                int e = t.indexOf('\n', i); if (e < 0) e = t.length();
                String ln = t.substring(i, e); if (ln.endsWith("\r")) ln = ln.substring(0, ln.length() - 1);
                int c = ln.indexOf(':'), d = ln.indexOf('=');
                if (c < 0 || (d >= 0 && d < c)) c = d;
                if (c > 0) MIDlet.props.put(ln.substring(0, c).trim(), ln.substring(c + 1).trim());
                i = e + 1;
            }
        }
        String ent = (String) MIDlet.props.get("MIDlet-" + which);
        if (ent == null) { System.out.println("No MIDlet-" + which + " in manifest"); return; }
        int c1 = ent.lastIndexOf(',');
        cn = ent.substring(c1 + 1).trim();
        System.out.println("Starting MIDlet " + cn);
        Class k = Class.forName(cn); Object o = k.alloc0(); k.ctor0(o);   /* constructor runs as ordinary bytecode so it may block (join, sleep) */
        MIDlet m = (MIDlet) o;
        m.start0();
        for (;;) { try { Thread.sleep(1000); } catch (InterruptedException e) {} }
    }
}
