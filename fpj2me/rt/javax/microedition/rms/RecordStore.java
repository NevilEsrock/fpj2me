package javax.microedition.rms;
import java.io.*;
import java.util.*;
public class RecordStore {
    public static final int AUTHMODE_PRIVATE = 0, AUTHMODE_ANY = 1;
    private static Hashtable open = new Hashtable();
    private String name; private Vector ids = new Vector(); private Vector data = new Vector(); private int nextId = 1, version, openCount; private boolean isOpen; private Vector listeners = new Vector();
    private RecordStore(String n) { name = n; }
    private static String file(String n) { StringBuffer b = new StringBuffer(); for (int i = 0; i < n.length(); i++) { char c = n.charAt(i); b.append((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ? c : '_'); } return b.toString(); }
    public static RecordStore openRecordStore(String name, boolean create) throws RecordStoreException {
        if (name == null || name.length() == 0 || name.length() > 32) throw new IllegalArgumentException();
        RecordStore s = (RecordStore) open.get(name);
        if (s == null) {
            byte[] raw = Fs.read(file(name));
            if (raw == null && !create) throw new RecordStoreNotFoundException(name);
            s = new RecordStore(name);
            if (raw != null) s.load(raw); else s.save();
            open.put(name, s);
        }
        s.openCount++; s.isOpen = true; return s;
    }
    public static RecordStore openRecordStore(String name, boolean create, int mode, boolean writable) throws RecordStoreException { return openRecordStore(name, create); }
    public static RecordStore openRecordStore(String name, String vendor, String suite) throws RecordStoreException { return openRecordStore(name, false); }
    private void load(byte[] raw) {
        try {
            DataInputStream in = new DataInputStream(new ByteArrayInputStream(raw));
            nextId = in.readInt(); version = in.readInt(); int n = in.readInt();
            for (int i = 0; i < n; i++) { int id = in.readInt(); int len = in.readInt(); byte[] b = new byte[len]; in.readFully(b); ids.addElement(new Integer(id)); data.addElement(b); }
        } catch (IOException e) { ids.removeAllElements(); data.removeAllElements(); }
    }
    private void save() {
        try {
            ByteArrayOutputStream bo = new ByteArrayOutputStream(); DataOutputStream o = new DataOutputStream(bo);
            o.writeInt(nextId); o.writeInt(version); o.writeInt(ids.size());
            for (int i = 0; i < ids.size(); i++) { byte[] b = (byte[]) data.elementAt(i); o.writeInt(((Integer) ids.elementAt(i)).intValue()); o.writeInt(b.length); o.write(b, 0, b.length); }
            Fs.write(file(name), bo.toByteArray());
        } catch (IOException e) {}
    }
    public void closeRecordStore() throws RecordStoreException {
        check(); if (--openCount <= 0) { isOpen = false; open.remove(name); listeners.removeAllElements(); }
    }
    public static void deleteRecordStore(String name) throws RecordStoreException {
        RecordStore s = (RecordStore) open.get(name);
        if (s != null && s.openCount > 0) throw new RecordStoreException("store is open");
        if (!Fs.exists(file(name))) throw new RecordStoreNotFoundException(name);
        Fs.delete(file(name));
    }
    public static String[] listRecordStores() { return null; }
    private void check() throws RecordStoreNotOpenException { if (!isOpen) throw new RecordStoreNotOpenException(); }
    private int index(int id) throws InvalidRecordIDException { for (int i = 0; i < ids.size(); i++) if (((Integer) ids.elementAt(i)).intValue() == id) return i; throw new InvalidRecordIDException("" + id); }
    public String getName() throws RecordStoreNotOpenException { check(); return name; }
    public int getVersion() throws RecordStoreNotOpenException { check(); return version; }
    public long getLastModified() throws RecordStoreNotOpenException { check(); return 0; }
    public int getNumRecords() throws RecordStoreNotOpenException { check(); return ids.size(); }
    public int getSize() throws RecordStoreNotOpenException { check(); int n = 0; for (int i = 0; i < data.size(); i++) n += ((byte[]) data.elementAt(i)).length; return n; }
    public int getSizeAvailable() throws RecordStoreNotOpenException { check(); return 1 << 20; }
    public int getNextRecordID() throws RecordStoreException { check(); return nextId; }
    public int addRecord(byte[] d, int off, int len) throws RecordStoreException {
        check(); byte[] b = new byte[len]; if (d != null && len > 0) System.arraycopy(d, off, b, 0, len);
        int id = nextId++; ids.addElement(new Integer(id)); data.addElement(b); version++; save();
        for (int i = 0; i < listeners.size(); i++) ((RecordListener) listeners.elementAt(i)).recordAdded(this, id);
        return id;
    }
    public void deleteRecord(int id) throws RecordStoreException { check(); int i = index(id); ids.removeElementAt(i); data.removeElementAt(i); version++; save(); for (int k = 0; k < listeners.size(); k++) ((RecordListener) listeners.elementAt(k)).recordDeleted(this, id); }
    public int getRecordSize(int id) throws RecordStoreException { check(); return ((byte[]) data.elementAt(index(id))).length; }
    public int getRecord(int id, byte[] buf, int off) throws RecordStoreException { check(); byte[] b = (byte[]) data.elementAt(index(id)); if (buf.length - off < b.length) throw new ArrayIndexOutOfBoundsException(); System.arraycopy(b, 0, buf, off, b.length); return b.length; }
    public byte[] getRecord(int id) throws RecordStoreException { check(); byte[] b = (byte[]) data.elementAt(index(id)); byte[] r = new byte[b.length]; System.arraycopy(b, 0, r, 0, b.length); return r; }
    public void setRecord(int id, byte[] d, int off, int len) throws RecordStoreException {
        check(); int i = index(id); byte[] b = new byte[len]; if (d != null && len > 0) System.arraycopy(d, off, b, 0, len);
        data.setElementAt(b, i); version++; save(); for (int k = 0; k < listeners.size(); k++) ((RecordListener) listeners.elementAt(k)).recordChanged(this, id);
    }
    public void addRecordListener(RecordListener l) { if (!listeners.contains(l)) listeners.addElement(l); }
    public void removeRecordListener(RecordListener l) { listeners.removeElement(l); }
    public RecordEnumeration enumerateRecords(RecordFilter f, RecordComparator c, boolean keep) throws RecordStoreNotOpenException {
        check(); Vector sel = new Vector();
        for (int i = 0; i < ids.size(); i++) { byte[] b = (byte[]) data.elementAt(i); if (f == null || f.matches(b)) sel.addElement(new Object[] { ids.elementAt(i), b }); }
        if (c != null) for (int i = 1; i < sel.size(); i++) { Object[] x = (Object[]) sel.elementAt(i); int j = i - 1; while (j >= 0 && c.compare((byte[]) ((Object[]) sel.elementAt(j))[1], (byte[]) x[1]) > 0) { sel.setElementAt(sel.elementAt(j), j + 1); j--; } sel.setElementAt(x, j + 1); }
        return new Enum(this, sel);
    }
    static class Enum implements RecordEnumeration {
        RecordStore st; Vector sel; int pos = 0;
        Enum(RecordStore s, Vector v) { st = s; sel = v; }
        public int numRecords() { return sel.size(); }
        public byte[] nextRecord() throws RecordStoreException { if (pos >= sel.size()) throw new InvalidRecordIDException(); return st.getRecord(((Integer) ((Object[]) sel.elementAt(pos++))[0]).intValue()); }
        public int nextRecordId() throws RecordStoreException { if (pos >= sel.size()) throw new InvalidRecordIDException(); return ((Integer) ((Object[]) sel.elementAt(pos++))[0]).intValue(); }
        public byte[] previousRecord() throws RecordStoreException { if (pos <= 0) throw new InvalidRecordIDException(); return st.getRecord(((Integer) ((Object[]) sel.elementAt(--pos))[0]).intValue()); }
        public int previousRecordId() throws RecordStoreException { if (pos <= 0) throw new InvalidRecordIDException(); return ((Integer) ((Object[]) sel.elementAt(--pos))[0]).intValue(); }
        public boolean hasNextElement() { return pos < sel.size(); } public boolean hasPreviousElement() { return pos > 0; }
        public void reset() { pos = 0; } public void rebuild() {} public void keepUpdated(boolean k) {} public boolean isKeptUpdated() { return false; } public void destroy() {}
    }
}
