package javax.microedition.io;
public class Connector {
    public static final int READ = 1, WRITE = 2, READ_WRITE = 3;
    public static Connection open(String name) throws java.io.IOException { return open(name, READ_WRITE, false); }
    public static Connection open(String name, int mode) throws java.io.IOException { return open(name, mode, false); }
    public static Connection open(String name, int mode, boolean t) throws java.io.IOException {
        if (name != null && name.startsWith("sensor:")) { Connection c = javax.microedition.sensor.Virtual.open(name); if (c != null) return c; }
        throw new ConnectionNotFoundException(name);
    }
    public static java.io.InputStream openInputStream(String n) throws java.io.IOException { throw new ConnectionNotFoundException(n); }
    public static java.io.DataInputStream openDataInputStream(String n) throws java.io.IOException { throw new ConnectionNotFoundException(n); }
    public static java.io.OutputStream openOutputStream(String n) throws java.io.IOException { throw new ConnectionNotFoundException(n); }
    public static java.io.DataOutputStream openDataOutputStream(String n) throws java.io.IOException { throw new ConnectionNotFoundException(n); }
}
