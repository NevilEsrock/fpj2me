package java.lang;
public final class StringBuffer extends AbstractStringBuilder {
    public StringBuffer() { super(16); }
    public StringBuffer(int cap) { super(cap); }
    public StringBuffer(String s) { super(s.length() + 16); appendStr(s); }
    public StringBuffer append(String s) { appendStr(s); return this; }
    public StringBuffer append(Object o) { appendStr(String.valueOf(o)); return this; }
    public StringBuffer append(char c) { appendChar(c); return this; }
    public StringBuffer append(char[] c) { appendChars(c); return this; }
    public StringBuffer append(char[] c, int off, int len) { if (off < 0 || len < 0 || off + len > c.length) throw new IndexOutOfBoundsException(); char[] t = new char[len]; System.arraycopy(c, off, t, 0, len); appendChars(t); return this; }
    public void getChars(int b, int e, char[] dst, int d) { toString().getChars(b, e, dst, d); }
    public StringBuffer append(int i) { appendStr(Integer.toString(i)); return this; }
    public StringBuffer append(long l) { appendStr(Long.toString(l)); return this; }
    public StringBuffer append(boolean b) { appendStr(b ? "true" : "false"); return this; }
    public StringBuffer append(float f) { appendStr(Float.toString(f)); return this; }
    public StringBuffer append(double d) { appendStr(Double.toString(d)); return this; }
    public StringBuffer insert(int at, String s) { insertStr(at, s); return this; }
    public StringBuffer insert(int at, char c) { insertStr(at, String.valueOf(c)); return this; }
    public StringBuffer insert(int at, int i) { insertStr(at, Integer.toString(i)); return this; }
    public StringBuffer insert(int at, Object o) { insertStr(at, String.valueOf(o)); return this; }
    public StringBuffer delete(int s, int e) { deleteRange(s, e); return this; }
    public StringBuffer deleteCharAt(int i) { if (i < 0 || i >= count) throw new StringIndexOutOfBoundsException(); deleteRange(i, i + 1); return this; }
    public StringBuffer reverse() { reverseChars(); return this; }
}
