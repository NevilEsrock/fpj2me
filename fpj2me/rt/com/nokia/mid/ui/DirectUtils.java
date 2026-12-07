package com.nokia.mid.ui;
import javax.microedition.lcdui.*;
public class DirectUtils {
    public static DirectGraphics getDirectGraphics(Graphics g) { return new DG(g); }
    public static Graphics getDrawGraphics(Image img) { return img.getGraphics(); }
    public static Image createImage(int w, int h, int argb) {
        Image i = Image.createImage(w, h);
        Graphics g = i.getGraphics();
        g.setColor(argb & 0xffffff);
        g.fillRect(0, 0, w, h);
        return i;
    }
    public static Image createImage(byte[] d, int off, int len) {
        Image s = Image.createImage(d, off, len);
        Image i = Image.createImage(s.getWidth(), s.getHeight());
        i.getGraphics().drawImage(s, 0, 0, Graphics.TOP | Graphics.LEFT);
        return i;
    }
    static final class DG implements DirectGraphics {
        final Graphics g; int argb = 0xff000000;
        DG(Graphics g) { this.g = g; }
        public void setARGBColor(int c) { argb = c; g.setColor(c & 0xffffff); }
        public int getAlphaComponent() { return argb >>> 24; }
        public int getNativePixelFormat() { return TYPE_USHORT_565_RGB; }
        public void drawImage(Image img, int x, int y, int anchor, int m) {
            int t = 0;
            switch (m & 0x1ff) { case 90: t = 5; break; case 180: t = 3; break; case 270: t = 6; break; }
            if ((m & FLIP_HORIZONTAL) != 0) t = t == 0 ? 2 : (t == 3 ? 1 : t);
            if ((m & FLIP_VERTICAL) != 0) t = t == 0 ? 1 : (t == 3 ? 2 : t);
            g.drawRegion(img, 0, 0, img.getWidth(), img.getHeight(), t, x, y, anchor);
        }
        private int[] conv(int n) { return new int[n]; }
        public void drawPixels(int[] p, boolean tr, int off, int scan, int x, int y, int w, int h, int m, int f) {
            if (f == TYPE_INT_8888_ARGB) g.drawRGB(p, off, scan, x, y, w, h, tr);
            else { int[] a = new int[w * h]; for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) a[j * w + i] = p[off + j * scan + i] | 0xff000000; g.drawRGB(a, 0, w, x, y, w, h, false); }
        }
        public void drawPixels(short[] p, boolean tr, int off, int scan, int x, int y, int w, int h, int m, int f) {
            int[] a = new int[w * h];
            for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
                int v = p[off + j * scan + i] & 0xffff, c;
                if (f == TYPE_USHORT_4444_ARGB) c = ((v >> 12) * 17 << 24) | (((v >> 8) & 15) * 17 << 16) | (((v >> 4) & 15) * 17 << 8) | ((v & 15) * 17);
                else if (f == TYPE_USHORT_1555_ARGB) c = ((v & 0x8000) != 0 ? 0xff000000 : 0) | (((v >> 10) & 31) * 255 / 31 << 16) | (((v >> 5) & 31) * 255 / 31 << 8) | ((v & 31) * 255 / 31);
                else if (f == TYPE_USHORT_555_RGB) c = 0xff000000 | (((v >> 10) & 31) * 255 / 31 << 16) | (((v >> 5) & 31) * 255 / 31 << 8) | ((v & 31) * 255 / 31);
                else if (f == TYPE_USHORT_444_RGB) c = 0xff000000 | (((v >> 8) & 15) * 17 << 16) | (((v >> 4) & 15) * 17 << 8) | ((v & 15) * 17);
                else c = 0xff000000 | (((v >> 11) & 31) * 255 / 31 << 16) | (((v >> 5) & 63) * 255 / 63 << 8) | ((v & 31) * 255 / 31);
                a[j * w + i] = c;
            }
            g.drawRGB(a, 0, w, x, y, w, h, tr);
        }
        private static native void dpx(byte[] p, byte[] mask, int[] out, int off, int scan, int w, int h, int bits, int mode, int m);
        private static int[] scratch = new int[0];
        public void drawPixels(byte[] p, byte[] mask, int off, int scan, int x, int y, int w, int h, int m, int f) {
            int bits = f == TYPE_BYTE_1_GRAY || f == TYPE_BYTE_1_GRAY_VERTICAL ? 1 : f == TYPE_BYTE_2_GRAY ? 2 : f == TYPE_BYTE_4_GRAY ? 4 : 8;
            int mode = f == TYPE_BYTE_1_GRAY_VERTICAL ? 1 : f == TYPE_BYTE_332_RGB ? 2 : 0;
            if (scratch.length < w * h) scratch = new int[w * h];
            dpx(p, mask, scratch, off, scan, w, h, bits, mode, m);
            int rot = m & 0x1ff, rw = w, rh = h;
            if (rot == 90 || rot == 270) { rw = h; rh = w; }
            g.drawRGB(scratch, 0, rw, x, y, rw, rh, mask != null);
        }
        private boolean vis() { return (argb >>> 24) != 0; }
        private void col(int c) { argb = c; g.setColor(c & 0xffffff); }
        public void drawPolygon(int[] xs, int xo, int[] ys, int yo, int n, int c) {
            if (n < 2) return; col(c); if (!vis()) return;
            g.fpAlpha(argb >>> 24);
            for (int i = 0; i < n; i++) { int j = (i + 1) % n; g.drawLine(xs[xo + i], ys[yo + i], xs[xo + j], ys[yo + j]); }
            g.fpAlpha(255);
        }
        public void drawTriangle(int x1, int y1, int x2, int y2, int x3, int y3, int c) {
            col(c); if (!vis()) return;
            g.fpAlpha(argb >>> 24);
            g.drawLine(x1, y1, x2, y2); g.drawLine(x2, y2, x3, y3); g.drawLine(x3, y3, x1, y1);
            g.fpAlpha(255);
        }
        public void fillPolygon(int[] xs, int xo, int[] ys, int yo, int n, int c) {
            if (n < 3) return; col(c); if (!vis()) return;
            g.fpAlpha(argb >>> 24);
            g.fpPolygon(xs, xo, ys, yo, n);
            g.fpAlpha(255);
        }
        public void fillTriangle(int x1, int y1, int x2, int y2, int x3, int y3, int c) {
            col(c); if (!vis()) return;
            g.fpAlpha(argb >>> 24);
            g.fpTriangle(x1, y1, x2, y2, x3, y3);
            g.fpAlpha(255);
        }
        public void getPixels(int[] p, int off, int scan, int x, int y, int w, int h, int f) { }
        public void getPixels(short[] p, int off, int scan, int x, int y, int w, int h, int f) { }
        public void getPixels(byte[] p, byte[] mask, int off, int scan, int x, int y, int w, int h, int f) { }
    }
}
