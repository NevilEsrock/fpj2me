package javax.microedition.lcdui;
public class TextField extends Item {
    public static final int ANY = 0, EMAILADDR = 1, NUMERIC = 2, PHONENUMBER = 3, URL = 4, DECIMAL = 5, PASSWORD = 0x10000, UNEDITABLE = 0x20000, SENSITIVE = 0x40000, NON_PREDICTIVE = 0x80000, INITIAL_CAPS_WORD = 0x100000, INITIAL_CAPS_SENTENCE = 0x200000;
    private String text; private int max, cons;
    public TextField(String label, String text, int max, int constraints) { super(label); this.text = text == null ? "" : text; this.max = max; cons = constraints; }
    public String getString() { return text; } public void setString(String s) { text = s == null ? "" : s; }
    public int getChars(char[] d) { text.getChars(0, text.length(), d, 0); return text.length(); }
    public void setChars(char[] d, int off, int len) { text = new String(d, off, len); }
    public void insert(String s, int pos) { text = text.substring(0, pos) + s + text.substring(pos); }
    public void delete(int off, int len) { text = text.substring(0, off) + text.substring(off + len); }
    public int getMaxSize() { return max; } public int setMaxSize(int m) { max = m; return m; }
    public int size() { return text.length(); } public int getCaretPosition() { return text.length(); }
    public void setConstraints(int c) { cons = c; } public int getConstraints() { return cons; }
    int height(Graphics g, int w) { return (label != null ? Screen.F.getHeight() : 0) + Screen.F.getHeight() + 4; }
    void paintItem(Graphics g, int y, int w, boolean sel) {
        g.setColor(0); if (label != null) { g.drawString(label, 2, y, Graphics.TOP | Graphics.LEFT); y += Screen.F.getHeight(); }
        g.drawRect(2, y, w - 6, Screen.F.getHeight() + 2); g.drawString(text, 4, y + 1, Graphics.TOP | Graphics.LEFT);
    }
}
