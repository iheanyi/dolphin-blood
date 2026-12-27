package org.dolphinblood;

import android.app.Activity;
import android.app.Dialog;
import android.os.Handler;
import android.os.Looper;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.widget.TextView;
import java.io.ByteArrayOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.function.Consumer;

/** Asks for a button to be pressed, or an axis to be moved, or for a stick to be turned; and gives up after a while. */
class Press extends Dialog {
    private final Inputs in;
    private final TextView text;
    private final Handler later = new Handler(Looper.getMainLooper());
    private final String title;
    /** For several inputs at once, as hotkeys are. */
    private final boolean many;
    /** The stick to measure: 0, or 1 for the C stick, or -1 to ask for a button. */
    private final int stick;
    private final Consumer<String[]> done;
    private final ByteArrayOutputStream seen = new ByteArrayOutputStream();
    private int moments = 1, left;
    private byte[] first = new byte[4];
    private boolean moved;
    private float lastX = 9, lastY = 9;
    private String doing;

    private Press(Activity a, String title, boolean many, int stick, Consumer<String[]> done) {
        super(a);
        in = new Inputs(a);
        this.title = title;
        this.many = many;
        this.stick = stick;
        this.done = done;
        left = stick < 0 ? 6 : 20;
        doing = stick < 0 ? "Press what to use, or move a stick or trigger." : "Turn the stick along its edge, a few times.";
        text = new TextView(a);
        int gap = Math.round(24 * a.getResources().getDisplayMetrics().density);
        text.setPadding(gap, gap, gap, gap);
        text.setTextSize(18);
        setContentView(text);
        tick();
    }
    /** `done` gets what to write in the file. */
    static Press button(Activity a, String title, boolean many, Consumer<String> done) { return new Press(a, title, many, -1, r -> done.accept(r[0])); }
    /** `done` gets the middle and the sizes. */
    static Press measure(Activity a, String title, int stick, Consumer<String[]> done) { return new Press(a, title, false, stick, done); }

    private void tick() {
        text.setText(title + "\n\n" + doing + "\n\nWait " + left + " seconds to leave it as it is.");
        if (left-- == 0) cancel(); else later.postDelayed(this::tick, 1000);
    }
    @Override protected void onStop() { later.removeCallbacksAndMessages(null); }
    private void over(String... r) {
        dismiss();
        done.accept(r);
    }

    private void look() {
        if (stick >= 0) return;
        byte[] now = in.held(false);
        seen.write(now, 0, now.length);
        moments++;
        byte[] b = seen.toByteArray();
        ByteBuffer all = ByteBuffer.allocate(4 + first.length + b.length).order(ByteOrder.LITTLE_ENDIAN).putInt(moments).put(first).put(b);
        String got = Core.caught(all.array(), many);
        if (!got.isEmpty()) over(got);
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (!in.key(e)) return super.dispatchKeyEvent(e);
        look();
        return true;
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (!e.isFromSource(InputDevice.SOURCE_JOYSTICK)) return super.dispatchGenericMotionEvent(e);
        in.motion(e);
        if (stick < 0) {
            // Some triggers rest at the end of an axis, which shows as soon as anything moves.
            if (!moved) first = in.held(true);
            moved = true;
            look();
            return true;
        }
        int ax = stick == 0 ? MotionEvent.AXIS_X : MotionEvent.AXIS_Z, ay = stick == 0 ? MotionEvent.AXIS_Y : MotionEvent.AXIS_RZ;
        // The middle is where it was before it moved, and the first thing heard is that it did.
        for (int h = 0; h <= e.getHistorySize(); h++) {
            float x = h < e.getHistorySize() ? e.getHistoricalAxisValue(ax, h) : e.getAxisValue(ax), y = h < e.getHistorySize() ? e.getHistoricalAxisValue(ay, h) : e.getAxisValue(ay);
            if (Math.abs(x - lastX) + Math.abs(y - lastY) < 0.02f) continue;
            if (lastX == 9 && Math.hypot(x, y) > 0.25) point(0, 0);
            point(lastX = x, lastY = y);
        }
        String[] r = Core.measured(seen.toByteArray());
        if (r[0].equals("2")) over(r[1], r[2]);
        if (r[0].equals("1")) doing = "Now let go of it.";
        return true;
    }
    private void point(float x, float y) {
        byte[] b = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putInt(Math.round(x * 1000000)).putInt(Math.round(-y * 1000000)).array();
        seen.write(b, 0, 8);
    }
}
