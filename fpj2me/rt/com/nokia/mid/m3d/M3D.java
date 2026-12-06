package com.nokia.mid.m3d;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

/**
 * Nokia M3D (Series 40 "Nokia 3D" API): a small fixed-point OpenGL ES 1.0 style interface, implemented here
 * as a plain-Java software rasterizer (colour + depth buffer, flat colour or texture, back-face culling).
 * Written from the call patterns of old games; unsupported state is accepted and ignored.
 */
public class M3D {
    public static final int COLOR_BUFFER_BIT = 16384, DEPTH_BUFFER_BIT = 256;
    private int w, h;
    private int[] col; private int[] dep;
    private int clearArgb = 0xffffffff;
    private int vx, vy, vw, vh;
    private float[][] mvStack = new float[16][16]; private int mvTop;
    private float[][] prStack = new float[4][16]; private int prTop;
    private boolean projMode;
    private int curColor = 0xffffffff;
    private boolean depthTest, cull, tex2d, vArr, tArr;
    private int cullMode = 1029;
    private byte[] vp, tp; private int vSize = 3, vStride, tSize = 2, tStride;
    private Texture bound;

    public static M3D createInstance() { M3D m = new M3D(); m.ident(m.mvStack[0]); m.ident(m.prStack[0]); return m; }

    private static void ident(float[] m) { for (int i = 0; i < 16; i++) m[i] = 0; m[0] = m[5] = m[10] = m[15] = 1f; }
    private float[] cur() { return projMode ? prStack[prTop] : mvStack[mvTop]; }

    public void setupBuffers(int flags, int width, int height) {
        w = width; h = height; col = new int[w * h]; dep = new int[w * h]; vx = 0; vy = 0; vw = w; vh = h;
        if (mvStack[0][0] == 0) { ident(mvStack[0]); ident(prStack[0]); }
    }
    public void removeBuffers() { col = null; dep = null; }
    public void clearColor4ub(byte r, byte g, byte b, byte a) { clearArgb = ((a & 255) << 24) | ((r & 255) << 16) | ((g & 255) << 8) | (b & 255); }
    public void clear(int mask) {
        if (col == null) return;
        if ((mask & COLOR_BUFFER_BIT) != 0) fillInts(col, clearArgb);
        if ((mask & DEPTH_BUFFER_BIT) != 0) fillInts(dep, 0x7fffffff);
    }
    private static void fillInts(int[] a, int v) {   // doubling arraycopy: a handful of bytecodes instead of one per pixel
        int n = a.length; if (n == 0) return; a[0] = v;
        for (int k = 1; k < n; k <<= 1) System.arraycopy(a, 0, a, k, Math.min(k, n - k));
    }
    public void color4ub(byte r, byte g, byte b, byte a) { curColor = ((a & 255) << 24) | ((r & 255) << 16) | ((g & 255) << 8) | (b & 255); }
    public void viewport(int x, int y, int width, int height) { vx = x; vy = y; vw = width; vh = height; }
    public void enable(int cap) { if (cap == 2929) depthTest = true; else if (cap == 2884) cull = true; else if (cap == 3553) tex2d = true; }
    public void disable(int cap) { if (cap == 2929) depthTest = false; else if (cap == 2884) cull = false; else if (cap == 3553) tex2d = false; }
    public void enableClientState(int a) { if (a == 32884) vArr = true; else if (a == 32888) tArr = true; }
    public void disableClientState(int a) { if (a == 32884) vArr = false; else if (a == 32888) tArr = false; }
    public void cullFace(int m) { cullMode = m; }
    public void bindTexture(int target, Texture t) { bound = t; }
    public void vertexPointerub(int size, int stride, byte[] p) { vSize = size; vStride = stride; vp = p; }
    public void texCoordPointerub(int size, int stride, byte[] p) { tSize = size; tStride = stride; tp = p; }

    public void matrixMode(int m) { projMode = (m == 5889); }
    public void loadIdentity() { ident(cur()); }
    public void pushMatrix() {
        if (projMode) { if (prTop + 1 < prStack.length) { System.arraycopy(prStack[prTop], 0, prStack[prTop + 1], 0, 16); prTop++; } }
        else if (mvTop + 1 < mvStack.length) { System.arraycopy(mvStack[mvTop], 0, mvStack[mvTop + 1], 0, 16); mvTop++; }
    }
    public void popMatrix() { if (projMode) { if (prTop > 0) prTop--; } else if (mvTop > 0) mvTop--; }

    /** m = m * t (column-major, as in OpenGL). */
    private void mul(float[] t) {
        float[] m = cur(); float[] r = new float[16];
        for (int c = 0; c < 4; c++) for (int rr = 0; rr < 4; rr++) {
            float s = 0; for (int k = 0; k < 4; k++) s += m[k * 4 + rr] * t[c * 4 + k];
            r[c * 4 + rr] = s;
        }
        System.arraycopy(r, 0, m, 0, 16);
    }
    public void translatexi(int x, int y, int z) { float[] t = new float[16]; ident(t); t[12] = x / 65536f; t[13] = y / 65536f; t[14] = z / 65536f; mul(t); }
    public void scalexi(int x, int y, int z) { float[] t = new float[16]; ident(t); t[0] = x / 65536f; t[5] = y / 65536f; t[10] = z / 65536f; mul(t); }
    public void rotatexi(int angle, int x, int y, int z) {
        float a = angle / 65536f * 0.017453292f, ax = x / 65536f, ay = y / 65536f, az = z / 65536f;
        float len = (float) Math.sqrt(ax * ax + ay * ay + az * az); if (len == 0) return;
        ax /= len; ay /= len; az /= len;
        float c = (float) Math.cos(a), s = (float) Math.sin(a), k = 1 - c;
        float[] t = new float[16];
        t[0] = ax * ax * k + c; t[1] = ay * ax * k + az * s; t[2] = az * ax * k - ay * s;
        t[4] = ax * ay * k - az * s; t[5] = ay * ay * k + c; t[6] = az * ay * k + ax * s;
        t[8] = ax * az * k + ay * s; t[9] = ay * az * k - ax * s; t[10] = az * az * k + c; t[15] = 1;
        mul(t);
    }
    public void frustumxi(int l, int r, int b, int t, int n, int f) {
        float fl = l / 65536f, fr = r / 65536f, fb = b / 65536f, ft = t / 65536f, fn = n / 65536f, ff = f / 65536f;
        float[] m = new float[16];
        m[0] = 2 * fn / (fr - fl); m[5] = 2 * fn / (ft - fb);
        m[8] = (fr + fl) / (fr - fl); m[9] = (ft + fb) / (ft - fb); m[10] = -(ff + fn) / (ff - fn); m[11] = -1;
        m[14] = -2 * ff * fn / (ff - fn);
        mul(m);
    }

    public void drawArrays(int mode, int first, int count) {
        if (!vArr || vp == null || mode != 4) return;
        int[] idx = new int[count]; for (int i = 0; i < count; i++) idx[i] = first + i;
        draw(idx, count);
    }
    public void drawElementsub(int mode, int count, byte[] indices) {
        if (!vArr || vp == null || mode != 4) return;
        if (count > indices.length) count = indices.length;
        int[] idx = new int[count]; for (int i = 0; i < count; i++) idx[i] = indices[i] & 255;
        draw(idx, count);
    }

    // clip-space triangle vertex: x,y,z,w, u,v
    private void draw(int[] idx, int count) {
        if (col == null) return;
        float[] mv = mvStack[mvTop], pr = prStack[prTop];
        float[] m = new float[16];
        for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) {
            float s = 0; for (int k = 0; k < 4; k++) s += pr[k * 4 + r] * mv[c * 4 + k];
            m[c * 4 + r] = s;
        }
        int vstep = vStride != 0 ? vStride : vSize, tstep = tStride != 0 ? tStride : tSize;
        boolean useTex = tex2d && tArr && tp != null && bound != null;
        float[] t0 = new float[6], t1 = new float[6], t2 = new float[6];
        for (int i = 0; i + 2 < count; i += 3) {
            fill(t0, idx[i], vstep, tstep, m, useTex); fill(t1, idx[i + 1], vstep, tstep, m, useTex); fill(t2, idx[i + 2], vstep, tstep, m, useTex);
            clipDraw(t0, t1, t2, useTex);
        }
    }
    private void fill(float[] o, int i, int vstep, int tstep, float[] m, boolean useTex) {
        int p = i * vstep; float x = vp[p], y = vp[p + 1], z = vSize > 2 ? vp[p + 2] : 0;   // vertex bytes are signed
        o[0] = m[0] * x + m[4] * y + m[8] * z + m[12];
        o[1] = m[1] * x + m[5] * y + m[9] * z + m[13];
        o[2] = m[2] * x + m[6] * y + m[10] * z + m[14];
        o[3] = m[3] * x + m[7] * y + m[11] * z + m[15];
        if (useTex) { int q = i * tstep; o[4] = (tp[q] & 255) / 255f; o[5] = (tp[q + 1] & 255) / 255f; }
    }
    private static void lerp(float[] a, float[] b, float t, float[] o) { for (int i = 0; i < 6; i++) o[i] = a[i] + (b[i] - a[i]) * t; }

    /** clip against the near plane (z > -w) then project and rasterize. */
    private void clipDraw(float[] a, float[] b, float[] c, boolean useTex) {
        float da = a[2] + a[3], db = b[2] + b[3], dc = c[2] + c[3];
        if (da <= 0 && db <= 0 && dc <= 0) return;
        if (da > 0 && db > 0 && dc > 0) { raster(a, b, c, useTex); return; }
        float[][] in = { a, b, c }; float[] d = { da, db, dc };
        float[][] out = new float[4][]; int n = 0;
        for (int i = 0; i < 3; i++) {
            int j = (i + 1) % 3; float[] p = in[i], q = in[j];
            if (d[i] > 0) out[n++] = p;
            if ((d[i] > 0) != (d[j] > 0)) { float[] v = new float[6]; lerp(p, q, d[i] / (d[i] - d[j]), v); out[n++] = v; }
        }
        if (n >= 3) raster(out[0], out[1], out[2], useTex);
        if (n == 4) raster(out[0], out[2], out[3], useTex);
    }

    private static native void rast(int[] col, int[] dep, int w, int h, float[] a, float[] b, float[] c, int flags, int[] tex, int tw, int th, int base, int vx, int vy, int vw, int vh);
    private void raster(float[] a, float[] b, float[] c, boolean useTex) {
        rast(col, dep, w, h, a, b, c, (cull ? 1 : 0) | (cullMode == 1029 ? 2 : 0) | (useTex ? 4 : 0) | (depthTest ? 8 : 0), useTex ? bound.argb : null, useTex ? bound.w : 0, useTex ? bound.h : 0, curColor, vx, vy, vw, vh);
    }
    private void rasterJava(float[] a, float[] b, float[] c, boolean useTex) {
        float[][] v = { a, b, c }; float[] sx = new float[3], sy = new float[3], sz = new float[3], iw = new float[3];
        for (int i = 0; i < 3; i++) {
            float ww = v[i][3]; if (ww <= 0.0001f) ww = 0.0001f; iw[i] = 1f / ww;
            sx[i] = vx + (v[i][0] * iw[i] * 0.5f + 0.5f) * vw;
            sy[i] = h - (vy + (v[i][1] * iw[i] * 0.5f + 0.5f) * vh);
            sz[i] = v[i][2] * iw[i];
        }
        float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);   // screen y is flipped: CCW in GL is negative here
        if (area == 0) return;
        if (cull) { boolean front = area < 0; if (cullMode == 1029 ? !front : front) return; }
        int minx = (int) Math.floor(Math.min(sx[0], Math.min(sx[1], sx[2]))), maxx = (int) Math.ceil(Math.max(sx[0], Math.max(sx[1], sx[2])));
        int miny = (int) Math.floor(Math.min(sy[0], Math.min(sy[1], sy[2]))), maxy = (int) Math.ceil(Math.max(sy[0], Math.max(sy[1], sy[2])));
        if (minx < 0) minx = 0; if (miny < 0) miny = 0; if (maxx > w) maxx = w; if (maxy > h) maxy = h;
        if (minx >= maxx || miny >= maxy) return;
        float inv = 1f / area;
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0, u2 = 0, v2 = 0;
        if (useTex) { u0 = a[4] * iw[0]; v0 = a[5] * iw[0]; u1 = b[4] * iw[1]; v1 = b[5] * iw[1]; u2 = c[4] * iw[2]; v2 = c[5] * iw[2]; }
        int[] tex = useTex ? bound.argb : null; int tw = useTex ? bound.w : 0, th = useTex ? bound.h : 0;
        int base = curColor;
        for (int y = miny; y < maxy; y++) {
            float py = y + 0.5f;
            for (int x = minx; x < maxx; x++) {
                float px = x + 0.5f;
                float w0 = ((sx[1] - px) * (sy[2] - py) - (sx[2] - px) * (sy[1] - py)) * inv;
                float w1 = ((sx[2] - px) * (sy[0] - py) - (sx[0] - px) * (sy[2] - py)) * inv;
                float w2 = 1f - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                int o = y * w + x;
                int z = (int) ((w0 * sz[0] + w1 * sz[1] + w2 * sz[2]) * 1000000f);
                if (depthTest && z >= dep[o]) continue;
                int px32 = base;
                if (useTex) {
                    float ww = w0 * iw[0] + w1 * iw[1] + w2 * iw[2]; if (ww == 0) continue;
                    float u = (w0 * u0 + w1 * u1 + w2 * u2) / ww, vv = (w0 * v0 + w1 * v1 + w2 * v2) / ww;
                    int tx = (int) (u * tw), ty = (int) (vv * th);
                    if (tx < 0) tx = 0; else if (tx >= tw) tx = tw - 1; if (ty < 0) ty = 0; else if (ty >= th) ty = th - 1;
                    int t = tex[ty * tw + tx];
                    if ((t >>> 24) < 128) continue;
                    px32 = modulate(t, base);
                }
                if (depthTest) dep[o] = z;
                col[o] = px32 | 0xff000000;
            }
        }
    }
    private static int modulate(int t, int c) {
        int r = ((t >> 16 & 255) * (c >> 16 & 255)) / 255, g = ((t >> 8 & 255) * (c >> 8 & 255)) / 255, b = ((t & 255) * (c & 255)) / 255;
        return (r << 16) | (g << 8) | b;
    }

    public void blit(Graphics g, int x, int y, int bw, int bh) {
        if (col == null) return;
        if (bw > w) bw = w; if (bh > h) bh = h;
        g.drawRGB(col, 0, w, x, y, bw, bh, false);
    }
}
