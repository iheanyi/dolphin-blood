package org.dolphinblood;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.Color;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.Toast;

/** One running game. */
public class GameActivity extends Activity implements SurfaceHolder.Callback {
    static { System.loadLibrary("gekko"); }

    native void start(String path, String saves, String name, boolean pal, int renderer, int scale);
    native void stop();
    native void surface(Surface s);
    native void pad(int port, boolean there, int hi, int lo);
    native void ask(int what);
    native void pause(boolean on);
    native void fast(boolean on);

    static final int SAVE = 2, LOAD = 4, RESET = 8;
    private PadView touch;
    private ParcelFileDescriptor file;
    private boolean fast;
    /** Device ids of the gamepads on ports 1 to 4, and what each holds. */
    private final int[] devices = {-1, -1, -1, -1};
    private final int[] buttons = new int[4];
    private final float[][] axes = new float[4][6];

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().getAttributes().layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        FrameLayout box = new FrameLayout(this);
        box.setBackgroundColor(Color.BLACK);
        // The picture is 4:3 whatever its size in pixels.
        SurfaceView picture = new SurfaceView(this) {
            @Override protected void onMeasure(int w, int h) {
                int mw = MeasureSpec.getSize(w), mh = MeasureSpec.getSize(h);
                if (mw * 3 > mh * 4) mw = mh * 4 / 3; else mh = mw * 3 / 4;
                setMeasuredDimension(mw, mh);
            }
        };
        picture.getHolder().addCallback(this);
        box.addView(picture, new FrameLayout.LayoutParams(-1, -1, Gravity.CENTER));
        touch = new PadView(this);
        box.addView(touch, new FrameLayout.LayoutParams(-1, -1));
        showTouch(getPreferences(MODE_PRIVATE).getBoolean("touch", true));
        setContentView(box);
        try {
            file = getContentResolver().openFileDescriptor(getIntent().getData(), "r");
        } catch (Exception e) {
            say("This file can't be opened any more. Open it again from the list.");
            finish();
            return;
        }
        String name = getIntent().getStringExtra("name");
        start("fd:" + file.getFd(), getFilesDir() + "/saves", name.replace('/', '_'), false,
              GRAPHICS[graphics()][0], GRAPHICS[graphics()][1]);
    }

    @Override public void onWindowFocusChanged(boolean has) {
        super.onWindowFocusChanged(has);
        if (!has) return;
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController c = getWindow().getInsetsController();
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            c.hide(WindowInsets.Type.systemBars());
        } else {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN);
        }
    }

    @Override protected void onResume() { super.onResume(); pause(false); }
    @Override protected void onPause() { pause(true); super.onPause(); }
    @Override protected void onDestroy() {
        super.onDestroy();
        stop();
        android.os.Process.killProcess(android.os.Process.myPid());
    }
    @Override public void surfaceCreated(SurfaceHolder h) { surface(h.getSurface()); }
    @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) {}
    @Override public void surfaceDestroyed(SurfaceHolder h) { surface(null); }

    /** Called from the machine's thread. */
    void say(String text) { runOnUiThread(() -> Toast.makeText(this, text, Toast.LENGTH_SHORT).show()); }
    void rumble(int port, boolean on) {
        InputDevice d = devices[port] >= 0 ? InputDevice.getDevice(devices[port]) : null;
        Vibrator v = d != null ? d.getVibrator() : port == 0 ? (Vibrator) getSystemService(VIBRATOR_SERVICE) : null;
        if (v == null || !v.hasVibrator()) return;
        if (on) v.vibrate(VibrationEffect.createOneShot(1000, VibrationEffect.DEFAULT_AMPLITUDE)); else v.cancel();
    }

    /** What the graphics setting offers: how to draw (0 without the GPU, 1 with it, 2 with it and faster, 3 and 4 the same with Vulkan) and at how many times the resolution. */
    private static final int[][] GRAPHICS = {{2, 1}, {2, 2}, {2, 3}, {2, 4}, {1, 2}, {0, 1}, {4, 1}, {4, 2}, {4, 3}, {3, 1}, {3, 2}};
    private static final String[] GRAPHICS_NAMES = {"GPU, 1x resolution", "GPU, 2x resolution", "GPU, 3x resolution", "GPU, 4x resolution", "GPU, 2x, slower but more exact", "No GPU",
        "Vulkan, 1x resolution", "Vulkan, 2x resolution", "Vulkan, 3x resolution", "Vulkan, 1x, more exact", "Vulkan, 2x, more exact"};
    private int graphics() { return Math.max(0, Math.min(GRAPHICS.length - 1, getPreferences(MODE_PRIVATE).getInt("graphics", 1))); }
    private void chooseGraphics() {
        new AlertDialog.Builder(this).setTitle("Graphics, from the next start of a game").setSingleChoiceItems(GRAPHICS_NAMES, graphics(), (d, i) -> {
            getPreferences(MODE_PRIVATE).edit().putInt("graphics", i).apply();
            d.dismiss();
        }).show();
    }

    private void showTouch(boolean on) { touch.setVisibility(on ? View.VISIBLE : View.GONE); }

    void menu() {
        boolean shown = touch.getVisibility() == View.VISIBLE;
        String[] items = {"Save state", "Load state", fast ? "Normal speed" : "Full speed", shown ? "Hide touch controls" : "Show touch controls", "Graphics", "Press reset", "Share log", "Close game"};
        pause(true);
        new AlertDialog.Builder(this).setItems(items, (d, i) -> {
            if (i == 0) ask(SAVE);
            if (i == 1) ask(LOAD);
            if (i == 2) fast(fast = !fast);
            if (i == 3) {
                showTouch(!shown);
                getPreferences(MODE_PRIVATE).edit().putBoolean("touch", !shown).apply();
                if (shown) say("Back opens this menu.");
            }
            if (i == 4) chooseGraphics();
            if (i == 5) ask(RESET);
            if (i == 6) Log.share(this);
            if (i == 7) finish();
        }).setOnDismissListener(d -> pause(false)).show();
    }

    // ---- Gamepads ----

    private int port(int device) {
        for (int k = 0; k < 4; k++) if (devices[k] == device) return k;
        for (int k = 0; k < 4; k++) {
            if (devices[k] < 0 || InputDevice.getDevice(devices[k]) == null) {
                devices[k] = device;
                if (k == 0) showTouch(false);
                return k;
            }
        }
        return -1;
    }

    private void send(int k) {
        float[] a = axes[k];
        int b = 0x80 | buttons[k];
        if (a[4] > 0.8f) b |= 0x40;
        if (a[5] > 0.8f) b |= 0x20;
        pad(k, true, b << 16 | stick(a[0]) << 8 | stick(-a[1]), stick(a[2]) << 24 | stick(-a[3]) << 16 | (int) (a[4] * 255) << 8 | (int) (a[5] * 255));
    }
    static int stick(float v) { return 128 + Math.round(Math.max(-1, Math.min(1, v)) * 100); }

    /** By position: A south, B west, X east, Y north, Z right shoulder. */
    private static int button(int key) {
        switch (key) {
            case KeyEvent.KEYCODE_BUTTON_A: return 0x100;
            case KeyEvent.KEYCODE_BUTTON_X: return 0x200;
            case KeyEvent.KEYCODE_BUTTON_B: return 0x400;
            case KeyEvent.KEYCODE_BUTTON_Y: return 0x800;
            case KeyEvent.KEYCODE_BUTTON_START: return 0x1000;
            case KeyEvent.KEYCODE_BUTTON_R1: return 0x10;
            case KeyEvent.KEYCODE_BUTTON_L2: return 0x40;
            case KeyEvent.KEYCODE_BUTTON_R2: return 0x20;
            case KeyEvent.KEYCODE_DPAD_LEFT: return 1;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return 2;
            case KeyEvent.KEYCODE_DPAD_DOWN: return 4;
            case KeyEvent.KEYCODE_DPAD_UP: return 8;
            default: return 0;
        }
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (e.getKeyCode() == KeyEvent.KEYCODE_BACK || e.getKeyCode() == KeyEvent.KEYCODE_BUTTON_MODE) {
            if (e.getAction() == KeyEvent.ACTION_UP) menu();
            return true;
        }
        int b = button(e.getKeyCode());
        if (b == 0 || !e.isFromSource(InputDevice.SOURCE_GAMEPAD) && !e.isFromSource(InputDevice.SOURCE_DPAD)) return super.dispatchKeyEvent(e);
        int k = port(e.getDeviceId());
        if (k < 0) return true;
        if (e.getAction() == KeyEvent.ACTION_DOWN) buttons[k] |= b; else buttons[k] &= ~b;
        send(k);
        return true;
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (!e.isFromSource(InputDevice.SOURCE_JOYSTICK)) return super.dispatchGenericMotionEvent(e);
        int k = port(e.getDeviceId());
        if (k < 0) return true;
        float[] a = axes[k];
        a[0] = e.getAxisValue(MotionEvent.AXIS_X);
        a[1] = e.getAxisValue(MotionEvent.AXIS_Y);
        a[2] = e.getAxisValue(MotionEvent.AXIS_Z);
        a[3] = e.getAxisValue(MotionEvent.AXIS_RZ);
        a[4] = Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE));
        a[5] = Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS));
        float hx = e.getAxisValue(MotionEvent.AXIS_HAT_X), hy = e.getAxisValue(MotionEvent.AXIS_HAT_Y);
        buttons[k] = buttons[k] & ~15 | (hx < -0.5f ? 1 : 0) | (hx > 0.5f ? 2 : 0) | (hy > 0.5f ? 4 : 0) | (hy < -0.5f ? 8 : 0);
        send(k);
        return true;
    }
}
