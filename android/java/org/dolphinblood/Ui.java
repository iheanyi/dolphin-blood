package org.dolphinblood;

import android.app.AlertDialog;
import android.content.Context;
import android.database.Cursor;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.view.KeyEvent;
import android.view.View;
import android.widget.ListView;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;

/** Working the app with a gamepad: showing what it is on, which the system's themes hardly do, and its buttons. */
class Ui {
    private static Drawable mark(Context c) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(0x40E04040);
        g.setStroke(Math.round(3 * c.getResources().getDisplayMetrics().density), 0xFFE04040);
        return g;
    }
    static void mark(View v) {
        if (v == null) return;
        StateListDrawable s = new StateListDrawable();
        s.addState(new int[] {android.R.attr.state_focused}, mark(v.getContext()));
        v.setForeground(s);
    }
    static void mark(ListView v) {
        v.setSelector(mark(v.getContext()));
        v.setDrawSelectorOnTop(true);
    }

    /** Shows a dialog that a gamepad can work: A chooses, B goes back. */
    static AlertDialog show(AlertDialog.Builder b) {
        AlertDialog d = b.create();
        d.setOnKeyListener((x, key, e) -> {
            if (key == KeyEvent.KEYCODE_BUTTON_A) return d.dispatchKeyEvent(center(e));
            if (key != KeyEvent.KEYCODE_BUTTON_B) return false;
            if (e.getAction() == KeyEvent.ACTION_UP) d.cancel();
            return true;
        });
        d.show();
        if (d.getListView() != null) mark(d.getListView());
        for (int k : new int[] {AlertDialog.BUTTON_POSITIVE, AlertDialog.BUTTON_NEGATIVE}) mark(d.getButton(k));
        return d;
    }
    /** The press of A as one of the middle of the D-pad, which is what the system's views know. */
    static KeyEvent center(KeyEvent e) {
        return new KeyEvent(e.getDownTime(), e.getEventTime(), e.getAction(), KeyEvent.KEYCODE_DPAD_CENTER, e.getRepeatCount(),
            e.getMetaState(), e.getDeviceId(), e.getScanCode(), e.getFlags(), e.getSource());
    }

    static String name(Context c, Uri uri) {
        try (Cursor q = c.getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (q != null && q.moveToFirst() && q.getString(0) != null) return q.getString(0);
        } catch (RuntimeException e) {
            // Its last part will do.
        }
        return uri.getLastPathSegment();
    }
    /** All of a small file. */
    static byte[] read(Context c, Uri uri) throws IOException {
        try (InputStream in = c.getContentResolver().openInputStream(uri)) {
            if (in == null) throw new IOException("no such file");
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] b = new byte[65536];
            for (int n; (n = in.read(b)) > 0; ) {
                out.write(b, 0, n);
                if (out.size() > 32 << 20) throw new IOException("too large");
            }
            return out.toByteArray();
        }
    }
}
