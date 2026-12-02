package javax.microedition.m3g;
public class KeyframeSequence extends Object3D {
    public static final int CONSTANT = 192, LOOP = 193, LINEAR = 176, SLERP = 177, SPLINE = 178, SQUAD = 179, STEP = 180;
    int n, nc, interp, repeat = CONSTANT, duration, vf, vl; int[] times; float[][] vals;
    public KeyframeSequence(int numKeyframes, int numComponents, int interpolation) {
        if (numKeyframes < 1 || numComponents < 1 || interpolation < 176 || interpolation > 180) throw new IllegalArgumentException();
        n = numKeyframes; nc = numComponents; interp = interpolation; times = new int[n]; vals = new float[n][nc]; vl = n - 1;
    }
    public void setKeyframe(int i, int time, float[] v) { if (v == null) throw new NullPointerException(); if (i < 0 || i >= n) throw new IndexOutOfBoundsException(); times[i] = time; System.arraycopy(v, 0, vals[i], 0, nc); }
    public int getKeyframe(int i, float[] v) { if (v != null) System.arraycopy(vals[i], 0, v, 0, nc); return times[i]; }
    public void setValidRange(int f, int l) { vf = f; vl = l; }
    public int getValidRangeFirst() { return vf; } public int getValidRangeLast() { return vl; }
    public void setDuration(int d) { duration = d; } public int getDuration() { return duration; }
    public void setRepeatMode(int m) { repeat = m; } public int getRepeatMode() { return repeat; }
    public int getInterpolationType() { return interp; } public int getComponentCount() { return nc; } public int getKeyframeCount() { return n; }
    float[] sample(float t) {
        if (duration <= 0) return null;
        if (repeat == LOOP) { t = t % duration; if (t < 0) t += duration; } else { if (t < 0) t = 0; if (t > duration) t = duration; }
        int a = vf, b = vl; if (a > b) return null;
        float[] out = new float[nc];
        if (t <= times[a]) { if (repeat == LOOP && times[a] > 0 && b > a) { /* wrap from last */ float span = duration - times[b] + times[a]; float u = span > 0 ? (t + duration - times[b]) / span : 0f; return mix(vals[b], vals[a], u, out); } System.arraycopy(vals[a], 0, out, 0, nc); return out; }
        if (t >= times[b]) { if (repeat == LOOP && b > a) { float span = duration - times[b] + times[a]; float u = span > 0 ? (t - times[b]) / span : 0f; return mix(vals[b], vals[a], u, out); } System.arraycopy(vals[b], 0, out, 0, nc); return out; }
        int i = a; while (i + 1 < b && times[i + 1] <= t) i++;
        int dt = times[i + 1] - times[i]; float u = dt > 0 ? (t - times[i]) / dt : 0f;
        if (interp == STEP) { System.arraycopy(vals[i], 0, out, 0, nc); return out; }
        return mix(vals[i], vals[i + 1], u, out);
    }
    private float[] mix(float[] p, float[] q, float u, float[] out) {
        if ((interp == SLERP || interp == SQUAD) && nc == 4) {
            double d = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3]; float sg = 1f; if (d < 0) { d = -d; sg = -1f; }
            double s0, s1; if (d > 0.9995) { s0 = 1 - u; s1 = u * sg; } else { double th = Math.acos(d), sn = Math.sin(th); s0 = Math.sin((1 - u) * th) / sn; s1 = Math.sin(u * th) / sn * sg; }
            double l = 0; for (int k = 0; k < 4; k++) { out[k] = (float) (s0 * p[k] + s1 * q[k]); l += out[k] * out[k]; } l = Math.sqrt(l); if (l > 0) for (int k = 0; k < 4; k++) out[k] /= l;
            return out;
        }
        for (int k = 0; k < nc; k++) out[k] = p[k] + (q[k] - p[k]) * u;
        return out;
    }
}
