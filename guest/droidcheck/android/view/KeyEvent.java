package android.view;

public class KeyEvent extends InputEvent {
    private final int action, code, repeat;
    public KeyEvent(int device, int source, boolean down, int code, int repeat) { super(device, source); action = down ? 0 : 1; this.code = code; this.repeat = repeat; }
    public final int getAction() { return action; }
    public final int getKeyCode() { return code; }
    public final int getRepeatCount() { return repeat; }
    /** Home, back and the volume; there are more. */
    public final boolean isSystem() { return code == 3 || code == 4 || code == 24 || code == 25; }
    public static final boolean isGamepadButton(int k) { return k >= 96 && k <= 110 || k >= 188 && k <= 203; }
}
