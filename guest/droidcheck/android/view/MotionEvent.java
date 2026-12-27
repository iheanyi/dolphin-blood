package android.view;

public final class MotionEvent extends InputEvent {
    private final float[] axes = new float[48];
    /** An axis, then its value, and so on. */
    public MotionEvent(int device, float... values) { super(device, 0x1000010); for (int k = 0; k < values.length; k += 2) axes[(int) values[k]] = values[k + 1]; }
    public float getAxisValue(int a) { return axes[a]; }
}
