package javax.microedition.m3g;
final class N3 {
    static native void clear(short[] pix, short[] depth, int stride, int x0, int y0, int x1, int y1, int argb, int cc, int dc);
    static native void bg(short[] pix, int stride, int x0, int y0, int x1, int y1, int vx, int vy, int vw, int vh, short[] ip, byte[] ia, int iw, int ih, int cx, int cy, int cw, int ch, int rx, int ry);
    static native void render(short[] pix, short[] depth, int[] cfg, float[] fl, short[] ps, byte[] pb, byte[] col, short[] ts, byte[] tb, short[] tex, byte[] texA, int[] idx, int[] strips);
}
