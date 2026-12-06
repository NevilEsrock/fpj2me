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
        public void drawPixels(byte[] p, byte[] mask, int off, int scan, int x, int y, int w, int h, int m, int f) {
            int[] a = new int[w * h];
            int bits = f == TYPE_BYTE_1_GRAY || f == TYPE_BYTE_1_GRAY_VERTICAL ? 1 : f == TYPE_BYTE_2_GRAY ? 2 : f == TYPE_BYTE_4_GRAY ? 4 : 8;
            boolean vert = f == TYPE_BYTE_1_GRAY_VERTICAL;
            for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
                int v, al = 255;
                if (bits == 8) {
                    int k = off + j * scan + i; v = p[k] & 0xff;
                    if (mask != null && mask[k] == 0) al = 0;
                    v = f == TYPE_BYTE_332_RGB ? 0 : v;
                    a[j * w + i] = f == TYPE_BYTE_332_RGB ? (al << 24) | (((p[k] & 0xff) >> 5) * 255 / 7 << 16) | ((((p[k] & 0xff) >> 2) & 7) * 255 / 7 << 8) | ((p[k] & 3) * 85) : (al << 24) | (v * 0x010101);
                    continue;
                }
                int per = 8 / bits;
                if (vert) {   // 8 pixels per byte down a column; the offset counts pixels
                    int yy = off / scan + j, xx = off % scan + i, k = (yy >> 3) * scan + xx, bi = yy & 7;
                    v = (p[k] >> bi) & 1; if (mask != null && ((mask[k] >> bi) & 1) == 0) al = 0;
                } else {
                    int pix = off + j * scan + i; int k = pix / per, sh = (per - 1 - pix % per) * bits;
                    v = (p[k] >> sh) & ((1 << bits) - 1);
                    if (mask != null && ((mask[k] >> sh) & ((1 << bits) - 1)) == 0) al = 0;
                }
                if (bits == 1) v ^= 1;   // Nokia 1-bit gray: a set bit is black (matches J2ME Loader on real game data)
                int g8 = v * 255 / ((1 << bits) - 1);
                a[j * w + i] = (al << 24) | g8 * 0x010101;
            }
            int rw = w, rh = h;
            if ((m & 8192) != 0) for (int j = 0; j < h; j++) for (int i = 0; i < w / 2; i++) { int t = a[j * w + i]; a[j * w + i] = a[j * w + w - 1 - i]; a[j * w + w - 1 - i] = t; }
            if ((m & 16384) != 0) for (int j = 0; j < h / 2; j++) for (int i = 0; i < w; i++) { int t = a[j * w + i]; a[j * w + i] = a[(h - 1 - j) * w + i]; a[(h - 1 - j) * w + i] = t; }
            int rot = m & 0x1ff;
            if (rot == 90 || rot == 180 || rot == 270) {
                int[] r = new int[w * h];
                if (rot == 180) { for (int q = 0; q < w * h; q++) r[w * h - 1 - q] = a[q]; }
                else { rw = h; rh = w; for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { if (rot == 90) r[i * h + (h - 1 - j)] = a[j * w + i]; else r[(w - 1 - i) * h + j] = a[j * w + i]; } }
                a = r;
            }
            g.drawRGB(a, 0, rw, x, y, rw, rh, mask != null);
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
