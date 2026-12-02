package javax.microedition.media;
import java.io.*;
import javax.microedition.media.control.*;
public class Manager {
    public static final String TONE_DEVICE_LOCATOR = "device://tone";
    public static Player createPlayer(String locator) throws IOException, MediaException { return new Stub(); }
    public static Player createPlayer(InputStream in, String type) throws IOException, MediaException { return new Stub(); }
    public static String[] getSupportedContentTypes(String p) { return new String[0]; }
    public static String[] getSupportedProtocols(String t) { return new String[0]; }
    public static void playTone(int note, int dur, int vol) throws MediaException {}
    static class Stub implements Player, VolumeControl, MIDIControl, TempoControl {
        int state = UNREALIZED, level = 50, loops = 1, tempo = 120000; boolean mute; long time;
        public void realize() { if (state < REALIZED) state = REALIZED; }
        public void prefetch() { realize(); if (state < PREFETCHED) state = PREFETCHED; }
        public void start() { prefetch(); state = STARTED; }
        public void stop() { if (state == STARTED) state = PREFETCHED; }
        public void deallocate() { if (state == STARTED) stop(); if (state > REALIZED) state = REALIZED; }
        public void close() { state = CLOSED; }
        public long setMediaTime(long t) { time = t; return t; } public long getMediaTime() { return time; }
        public int getState() { return state; } public long getDuration() { return TIME_UNKNOWN; } public String getContentType() { return "audio/midi"; }
        public void setLoopCount(int c) { loops = c; }
        public void addPlayerListener(PlayerListener l) {} public void removePlayerListener(PlayerListener l) {}
        public Control[] getControls() { return new Control[] { this }; }
        public Control getControl(String t) {
            if (t.endsWith("VolumeControl") || t.endsWith("MIDIControl") || t.endsWith("TempoControl")) return this; return null;
        }
        public int getLevel() { return level; } public int setLevel(int l) { level = l < 0 ? 0 : l > 100 ? 100 : l; return level; } public boolean isMuted() { return mute; } public void setMute(boolean m) { mute = m; }
        public void shortMidiEvent(int t, int a, int b) {} public int[] getBankList(boolean c) { return new int[0]; } public int getChannelVolume(int ch) { return 100; } public void setChannelVolume(int ch, int v) {} public void setProgram(int ch, int b, int p) {} public int longMidiEvent(byte[] d, int o, int l) { return l; }
        public int getTempo() { return tempo; } public int setTempo(int t) { tempo = t; return t; } public int getRate() { return 100000; } public int setRate(int r) { return r; } public int getMinRate() { return 50000; } public int getMaxRate() { return 200000; }
    }
}
