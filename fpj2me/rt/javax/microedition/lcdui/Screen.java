package javax.microedition.lcdui;
public abstract class Screen extends Displayable {
    Screen() {}
    static final Font F = Font.getDefaultFont();
    void drawFrame(Graphics g, String title) {
        int w = Gfx.screenW(), h = Gfx.screenH(), fh = F.getHeight() + 2;
        g.setColor(0xffffff); g.fillRect(0, 0, w, h);
        g.setColor(0x203080); g.fillRect(0, 0, w, fh);
        g.setColor(0xffffff); g.setFont(F); if (title != null) g.drawString(title, 2, 1, Graphics.TOP | Graphics.LEFT);
        g.setColor(0x203080); g.fillRect(0, h - fh, w, fh);
        g.setColor(0xffffff);
        if (commands.size() > 0) g.drawString(((Command) commands.elementAt(0)).getLabel(), 2, h - fh + 1, Graphics.TOP | Graphics.LEFT);
        if (commands.size() > 1) g.drawString(((Command) commands.elementAt(1)).getLabel(), w - 2, h - fh + 1, Graphics.TOP | Graphics.RIGHT);
    }
    boolean softKey(int code, boolean down) {
        if (code == -6 || code == -7) { if (down) { int i = code == -6 ? 0 : 1; if (i < commands.size()) fire((Command) commands.elementAt(i)); } return true; }
        return false;
    }
}
