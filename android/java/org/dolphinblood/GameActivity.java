package org.dolphinblood;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.net.Uri;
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
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.function.IntConsumer;

/** One running game. */
public class GameActivity extends Activity implements SurfaceHolder.Callback {
    static { System.loadLibrary("gekko"); }

    /** Settings for `start`, which comes after. `language` is 0 to 5. */
    native void options(int language, boolean component, boolean interpretedSound, boolean cpuVertices);
    native void start(String path, String saves, String name, boolean pal, int renderer, int scale);
    native void stop();
    native void surface(Surface s);
    /** The surface is this big now. */
    native void resized(int w, int h);
    native void pad(int port, boolean there, int hi, int lo);
    native void ask(int what);
    native void pause(boolean on);
    native void fast(boolean on);
    /** A key of a keyboard, by its number in Linux. */
    native void key(int scan, boolean down);
    /** Changes to the disc image open as `fd`. */
    native void disc(int fd);

    static final int SAVE = 2, LOAD = 4, RESET = 8, CHEATS = 32;
    private static final int PICK_DISC = 1, PICK_CHEATS = 2;
    private PadView touch;
    private SurfaceView picture;
    /** Width of the picture over its height; 0 for 4:3, less for all of the screen. */
    private float across;
    /** Open files, kept because one that is garbage closes. */
    private final ArrayList<ParcelFileDescriptor> files = new ArrayList<>();
    /** The game's six-character code, "" for a program, and its discs: a digit, 0 for the first, then the address. */
    private String game;
    private final ArrayList<String> discs = new ArrayList<>();
    /** The game runs while the app is in front and no dialog is open. */
    private boolean front;
    private int dialogs;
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
        // The picture's shape has nothing to do with its size in pixels. Sizes are as in `gl_frame`.
        picture = new SurfaceView(this) {
            @Override protected void onMeasure(int w, int h) {
                int mw = MeasureSpec.getSize(w), mh = MeasureSpec.getSize(h);
                if (across == 0) {
                    if (mw * 3 > mh * 4) mw = mh * 4 / 3; else mh = mw * 3 / 4;
                } else if (across > 0) {
                    int w1 = (int) (mh * across + 0.5f);
                    if (w1 <= mw) mw = w1; else mh = Math.min((int) (mw / across + 0.5f), mh);
                }
                setMeasuredDimension(mw, mh);
            }
        };
        picture.getHolder().addCallback(this);
        box.addView(picture, new FrameLayout.LayoutParams(-1, -1, Gravity.CENTER));
        touch = new PadView(this);
        box.addView(touch, new FrameLayout.LayoutParams(-1, -1));
        showTouch(getPreferences(MODE_PRIVATE).getBoolean("touch", true));
        setContentView(box);
        int file = open(getIntent().getData());
        if (file < 0) {
            say("This file can't be opened any more. Open it again from the list.");
            finish();
            return;
        }
        String name = getIntent().getStringExtra("name");
        game = getIntent().getStringExtra("game");
        if (getIntent().getStringArrayListExtra("discs") != null) discs.addAll(getIntent().getStringArrayListExtra("discs"));
        for (int n = 0; n < 2; n++) {
            // One that was picked while playing, some other time.
            String uri = getPreferences(MODE_PRIVATE).getString("disc" + n + game, null);
            if (uri != null && !game.isEmpty() && !discs.contains(n + uri)) discs.add(n + uri);
        }
        if ((Core.device(this, "slot-a") + " " + Core.device(this, "slot-b")).contains("mic") && checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[] {Manifest.permission.RECORD_AUDIO}, 0);
        options(language(), option("component"), option("interpretedSound"), option("cpuVertices"));
        start("fd:" + file, getFilesDir() + "/saves", name.replace('/', '_'), false,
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

    @Override protected void onResume() { super.onResume(); front = true; hold(); }
    @Override protected void onPause() { front = false; hold(); super.onPause(); }
    @Override protected void onDestroy() {
        super.onDestroy();
        stop();
        android.os.Process.killProcess(android.os.Process.myPid());
    }
    @Override public void surfaceCreated(SurfaceHolder h) { surface(h.getSurface()); }
    @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) { resized(w, hh); }
    @Override public void surfaceDestroyed(SurfaceHolder h) { surface(null); }

    /** Called from the machine's thread. */
    void say(String text) { runOnUiThread(() -> Toast.makeText(this, text, Toast.LENGTH_SHORT).show()); }
    void shape(float to) {
        runOnUiThread(() -> {
            across = to;
            picture.requestLayout();
        });
    }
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
    private int graphics() { return Math.max(0, Math.min(GRAPHICS.length - 1, getPreferences(MODE_PRIVATE).getInt("graphics", 7))); }
    private void chooseGraphics() {
        show(new AlertDialog.Builder(this).setTitle("Graphics, from the next start of a game").setSingleChoiceItems(GRAPHICS_NAMES, graphics(), (d, i) -> {
            getPreferences(MODE_PRIVATE).edit().putInt("graphics", i).apply();
            d.dismiss();
        }));
    }

    private void showTouch(boolean on) { touch.setVisibility(on ? View.VISIBLE : View.GONE); }

    // ---- Menus ----

    private void hold() { pause(!front || dialogs > 0); }
    private void show(AlertDialog.Builder b) {
        dialogs++;
        hold();
        // Whatever is held now is let go of where the game doesn't see it.
        for (int k = 0; k < 4; k++) {
            buttons[k] = 0;
            java.util.Arrays.fill(axes[k], 0);
            if (devices[k] >= 0) send(k);
        }
        // A choice that opens another dialog has done so by the time this one reports its end.
        Ui.show(b.setOnDismissListener(d -> { dialogs--; hold(); }));
    }
    private void choose(String title, String[] items, IntConsumer pick) {
        show(new AlertDialog.Builder(this).setTitle(title).setItems(items, (d, i) -> pick.accept(i)));
    }

    void menu() {
        if (dialogs > 0) return;
        choose(null, new String[] {"Save state", "Load state", fast ? "Normal speed" : "Full speed", "Disc, cheats and reset", "Settings", "Close game"}, i -> {
            if (i == 0) ask(SAVE);
            if (i == 1) ask(LOAD);
            if (i == 2) fast(fast = !fast);
            if (i == 3) console();
            if (i == 4) settings();
            if (i == 5) finish();
        });
    }

    private void console() {
        choose("Disc, cheats and reset", new String[] {"Change the disc", "Cheats", "Open a file of cheats", "Press reset"}, i -> {
            if (i == 0) chooseDisc();
            if (i == 1) cheats();
            if (i == 2) if (game.isEmpty()) say("Cheats are for discs only."); else pick(PICK_CHEATS);
            if (i == 3) ask(RESET);
        });
    }

    private static final String[] LANGUAGES = {"English", "German", "French", "Spanish", "Italian", "Dutch"};
    private int language() { return Math.max(0, Math.min(5, getPreferences(MODE_PRIVATE).getInt("language", 0))); }
    private boolean option(String name) { return getPreferences(MODE_PRIVATE).getBoolean(name, false); }
    private void flip(String name) { getPreferences(MODE_PRIVATE).edit().putBoolean(name, !option(name)).apply(); }

    private void settings() {
        boolean shown = touch.getVisibility() == View.VISIBLE;
        String[] items = {"Touch controls: " + (shown ? "shown" : "hidden"), "Graphics*: " + GRAPHICS_NAMES[graphics()],
            "Sound*: " + (option("interpretedSound") ? "interpreted, exact but slow" : "high level, fast"),
            "Language of European games*: " + LANGUAGES[language()], "Component cable, for progressive scan*: " + (option("component") ? "in" : "out"),
            "Vertices*: " + (option("cpuVertices") ? "processor" : "GPU, if not drawing more exactly"), "Share the log"};
        choose("Settings (* from the next start of a game)", items, i -> {
            if (i == 0) {
                showTouch(!shown);
                getPreferences(MODE_PRIVATE).edit().putBoolean("touch", !shown).apply();
                if (shown) say("Back or Select opens the menu.");
            }
            if (i == 1) chooseGraphics();
            if (i == 2) flip("interpretedSound");
            if (i == 3) show(new AlertDialog.Builder(this).setTitle("Language of European games").setSingleChoiceItems(LANGUAGES, language(), (d, k) -> {
                getPreferences(MODE_PRIVATE).edit().putInt("language", k).apply();
                d.dismiss();
            }));
            if (i == 4) flip("component");
            if (i == 5) flip("cpuVertices");
            // With what changed.
            if (i == 2 || i == 4 || i == 5) settings();
            if (i == 6) Log.share(this);
        });
    }

    private void pick(int what) {
        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), what);
    }
    @Override protected void onActivityResult(int request, int result, Intent data) {
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        if (request == PICK_DISC) pickedDisc(data.getData());
        if (request == PICK_CHEATS) pickedCheats(data.getData());
    }

    // ---- Discs ----

    /** Opens a file for the machine; -1 if that isn't possible. */
    private int open(Uri uri) {
        try {
            ParcelFileDescriptor f = getContentResolver().openFileDescriptor(uri, "r");
            files.add(f);
            return f.getFd();
        } catch (Exception e) {
            return -1;
        }
    }
    private boolean insert(String disc) {
        int f = open(Uri.parse(disc.substring(1)));
        if (f >= 0) disc(f);
        return f >= 0;
    }

    /** Called from the machine's thread when the game asks for another disc than number `now`. */
    void wantDisc(int now) {
        runOnUiThread(() -> {
            if (isFinishing()) return;
            for (String d : discs) {
                if (d.charAt(0) == '0' + now || !insert(d)) continue;
                say("Changing to disc " + (char) (d.charAt(0) + 1));
                return;
            }
            show(new AlertDialog.Builder(this).setMessage("The game asks for another disc.")
                .setPositiveButton("Open a disc image", (d, w) -> pick(PICK_DISC)).setNegativeButton("Not now", null));
        });
    }

    private void chooseDisc() {
        String[] items = new String[discs.size() + 1];
        for (int i = 0; i < discs.size(); i++) items[i] = "Disc " + (char) (discs.get(i).charAt(0) + 1) + ": " + Ui.name(this, Uri.parse(discs.get(i).substring(1)));
        items[discs.size()] = "Open a disc image";
        choose("Change the disc", items, i -> {
            if (i == discs.size()) pick(PICK_DISC); else if (!insert(discs.get(i))) say("This file can't be opened any more.");
        });
    }

    private void pickedDisc(Uri uri) {
        int f = open(uri);
        Core.Disc d = f < 0 ? null : Core.disc(f);
        if (d == null) {
            say("This is not a disc image.");
            return;
        }
        disc(f);
        if (!d.game.equals(game) || d.number > 1) return;
        try {
            getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            // It is only lent for now, and will be asked for again.
        }
        if (!discs.contains(d.number + uri.toString())) discs.add(0, d.number + uri.toString());
        getPreferences(MODE_PRIVATE).edit().putString("disc" + d.number + game, uri.toString()).apply();
    }

    // ---- Cheats ----

    private File cheatFile() { return new File(Core.folder(this), game + ".ini"); }

    private void cheats() {
        if (game.isEmpty()) {
            say("Cheats are for discs only.");
            return;
        }
        String[] all = Core.cheats(cheatFile());
        if (all.length == 0) {
            show(new AlertDialog.Builder(this).setMessage("There are no cheats for this game yet. They come from a text file of Action Replay or Gecko codes, as in Dolphin's game settings.")
                .setPositiveButton("Open a file of cheats", (d, w) -> pick(PICK_CHEATS)).setNegativeButton("Back", null));
            return;
        }
        boolean[] on = new boolean[all.length];
        for (int i = 0; i < all.length; i++) {
            on[i] = all[i].charAt(0) == '+';
            all[i] = all[i].substring(1) + (all[i].charAt(0) == '?' ? " (encrypted or empty)" : "");
        }
        show(new AlertDialog.Builder(this).setTitle("Cheats").setMultiChoiceItems(all, on, (d, i, now) -> {
            if (Core.switchCheat(cheatFile(), i, now)) ask(CHEATS); else say("The file of cheats could not be written.");
        }));
    }

    private void pickedCheats(Uri uri) {
        File to = cheatFile(), fresh = new File(to.getPath() + ".new");
        try {
            byte[] b = Ui.read(this, uri);
            fresh.getParentFile().mkdirs();
            try (FileOutputStream out = new FileOutputStream(fresh)) { out.write(b); }
            if (Core.cheats(fresh).length == 0) {
                fresh.delete();
                say("There are no Action Replay or Gecko codes in this file.");
                return;
            }
            if (!fresh.renameTo(to)) throw new IOException("rename");
        } catch (IOException | RuntimeException e) {
            say("This file can't be read.");
            return;
        }
        ask(CHEATS);
        cheats();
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
        if (e.getKeyCode() == KeyEvent.KEYCODE_BACK || e.getKeyCode() == KeyEvent.KEYCODE_BUTTON_MODE || e.getKeyCode() == KeyEvent.KEYCODE_BUTTON_SELECT) {
            if (e.getAction() == KeyEvent.ACTION_UP) menu();
            return true;
        }
        if (!e.isFromSource(InputDevice.SOURCE_GAMEPAD)) key(e.getScanCode(), e.getAction() == KeyEvent.ACTION_DOWN);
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
