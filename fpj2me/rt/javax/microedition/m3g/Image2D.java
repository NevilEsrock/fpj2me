package javax.microedition.m3g;
import javax.microedition.lcdui.Image;
import javax.microedition.lcdui.M3GBridge;
public class Image2D extends Object3D {
    public static final int ALPHA = 96, LUMINANCE = 97, LUMINANCE_ALPHA = 98, RGB = 99, RGBA = 100;
    int fmt, w, h; boolean mutable; short[] pix; byte[] al;   // RGB565 colour (+ alpha plane)
    public Image2D(int format, int width, int height) {
        this(format, width, height, null);
        mutable = true;
        for (int i = 0; i < pix.length; i++) pix[i] = (short) 0xffff;
        if (al != null) for (int i = 0; i < al.length; i++) al[i] = (byte) 0xff;
    }
    public Image2D(int format, Object image) {
        if (image == null) throw new NullPointerException();
        if (!(image instanceof Image)) throw new IllegalArgumentException();
        if (format < 96 || format > 100) throw new IllegalArgumentException();
        Image im = (Image) image; fmt = format; w = im.getWidth(); h = im.getHeight();
        short[] p = M3GBridge.pix(im); byte[] a = M3GBridge.alpha(im);
        pix = new short[w * h]; System.arraycopy(p, 0, pix, 0, w * h);
        if (format == ALPHA || format == LUMINANCE_ALPHA || format == RGBA) { al = new byte[w * h]; if (a != null) System.arraycopy(a, 0, al, 0, w * h);
            else if (format == ALPHA) for (int i = 0; i < al.length; i++) { int c = pix[i]; int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31; al[i] = (byte) (((r << 3 | r >> 2) * 77 + (g << 2 | g >> 4) * 150 + (b << 3 | b >> 2) * 29) >> 8); }   // no alpha in the source: alpha = luminance
            else for (int i = 0; i < al.length; i++) al[i] = (byte) 0xff;
            if (format == ALPHA) for (int i = 0; i < pix.length; i++) pix[i] = (short) 0xffff; }
    }
    public Image2D(int format, int width, int height, byte[] image) {
        if (format < 96 || format > 100 || width <= 0 || height <= 0) throw new IllegalArgumentException();
        fmt = format; w = width; h = height; pix = new short[w * h];
        if (format == ALPHA || format == LUMINANCE_ALPHA || format == RGBA) al = new byte[w * h];
        if (image != null) set(0, 0, w, h, image, false);
    }
    public Image2D(int format, int width, int height, byte[] image, byte[] palette) {
        if (image == null || palette == null) throw new NullPointerException();
        if (format < 96 || format > 100 || width <= 0 || height <= 0) throw new IllegalArgumentException();
        fmt = format; w = width; h = height; pix = new short[w * h];
        if (format == ALPHA || format == LUMINANCE_ALPHA || format == RGBA) al = new byte[w * h];
        int bpp = bpp(format); byte[] full = new byte[w * h * bpp];
        for (int i = 0; i < w * h; i++) { int idx = image[i] & 0xff; for (int k = 0; k < bpp; k++) full[i * bpp + k] = palette[idx * bpp + k]; }
        set(0, 0, w, h, full, false);
    }
    static int bpp(int f) { return f == ALPHA || f == LUMINANCE ? 1 : f == LUMINANCE_ALPHA ? 2 : f == RGB ? 3 : 4; }
    public void set(int x, int y, int width, int height, byte[] image) { if (image == null) throw new NullPointerException(); if (!mutable) throw new IllegalStateException(); set(x, y, width, height, image, true); }
    private void set(int x, int y, int width, int height, byte[] d, boolean chk) {
        if (x < 0 || y < 0 || width < 0 || height < 0 || x + width > w || y + height > h || d.length < width * height * bpp(fmt)) throw new IllegalArgumentException();
        int bp = bpp(fmt), q = 0;
        for (int j = 0; j < height; j++) for (int i = 0; i < width; i++) {
            int o = (y + j) * w + x + i, r, g, b, a = 255;
            switch (fmt) {
                case ALPHA: r = g = b = 255; a = d[q] & 0xff; break;
                case LUMINANCE: r = g = b = d[q] & 0xff; break;
                case LUMINANCE_ALPHA: r = g = b = d[q] & 0xff; a = d[q + 1] & 0xff; break;
                case RGB: r = d[q] & 0xff; g = d[q + 1] & 0xff; b = d[q + 2] & 0xff; break;
                default: r = d[q] & 0xff; g = d[q + 1] & 0xff; b = d[q + 2] & 0xff; a = d[q + 3] & 0xff; break;
            }
            q += bp;
            pix[o] = (short) (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            if (al != null) al[o] = (byte) a;
        }
    }
    public boolean isMutable() { return mutable; }
    public int getFormat() { return fmt; }
    public int getWidth() { return w; }
    public int getHeight() { return h; }
}
