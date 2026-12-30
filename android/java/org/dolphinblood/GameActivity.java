package org.dolphinblood;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ContentValues;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.hardware.input.InputManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.provider.MediaStore;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.PixelCopy;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.ArrayAdapter;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.Locale;
import java.util.function.IntConsumer;

/** One running game. */
public class GameActivity extends Activity implements SurfaceHolder.Callback {
    static { System.loadLibrary("gekko"); }

    native void start(String path, String saves, String name);
    native void stop();
    native void surface(Surface s);
    /** The surface is this big now. */
    native void resized(int w, int h);
    native void pad(int port, boolean there, int hi, int lo);
    /** Hotkeys pressed, with what else is asked for, and those that are down: bits by the numbers in input_pad.blood. */
    native void keys(long pressed, long held);
    native void pause(boolean on);
    /** A key of a keyboard, by its number in Linux. */
    native void key(int scan, boolean down);
    /** Changes to the disc image open as `fd`. */
    native void disc(int fd);
    /** What the player did in netplay, see Netplay.java. */
    native void net(String what);

    private static final int MENU = 0, PAUSE = 1, SHOT = 3, RESET = 4, EXIT = 5, SLOWER = 6, FASTER = 7, FAST = 9, MIC = 39, ADVANCE = 10, UNDO_LOAD = 17, UNDO_SAVE = 18, LOAD_SLOT = 19, SAVE_SLOT = 29,
        CHEATS = 57, SETTINGS = 59, LEAVE = 60, OLD_STATE = 62;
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
    /** Gamepads and keyboards. */
    private Inputs in;
    /** The ports that rumble now. */
    private final boolean[] shaking = new boolean[4];
    /** What the names of the game's states start with, and the only one there was before there were slots. */
    private String states;
    private File oldState;
    /** Whether the game that runs has a microphone; the setting is for the next one. */
    private boolean speaking;
    /** Shows netplay's pages, or null if this is a game of one's own. */
    private Netplay netplay;
    /** One of them was asked for, and the game waits for it as for a dialog. */
    private boolean awaited;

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
        setContentView(box);
        int file = open(getIntent().getData());
        if (file < 0) {
            say("This file can't be opened any more. Open it again from the list.");
            finish();
            return;
        }
        String name = getIntent().getStringExtra("name").replace('/', '_');
        game = getIntent().getStringExtra("game");
        if (getIntent().getStringArrayListExtra("discs") != null) discs.addAll(getIntent().getStringArrayListExtra("discs"));
        for (int n = 0; n < 2; n++) {
            // One that was picked while playing, some other time.
            String uri = getPreferences(MODE_PRIVATE).getString("disc" + n + game, null);
            if (uri != null && !game.isEmpty() && !discs.contains(n + uri)) discs.add(n + uri);
        }
        states = Core.folder(this) + "/" + (game.isEmpty() ? name : game);
        oldState = new File(Core.folder(this), name + ".state");
        Settings.migrate(this);
        in = new Inputs(this);
        // With others, nobody's microphone is heard.
        speaking = microphone() && !getIntent().getBooleanExtra("netplay", false);
        controls();
        String wrong = Core.mapWrong(this, game);
        if (!wrong.isEmpty()) say("Not understood in the controls: " + wrong.split("\n")[0]);
        ((InputManager) getSystemService(INPUT_SERVICE)).registerInputDeviceListener(new InputManager.InputDeviceListener() {
            @Override public void onInputDeviceAdded(int id) {}
            @Override public void onInputDeviceChanged(int id) {}
            @Override public void onInputDeviceRemoved(int id) { in.assign(); step(); }
        }, null);
        if (speaking && checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[] {Manifest.permission.RECORD_AUDIO}, 0);
        share();
        if (getIntent().getBooleanExtra("netplay", false)) {
            netplay = new Netplay(this);
            net("start");
        }
        start("fd:" + file, Core.folder(this), name);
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
    @Override protected void onPause() {
        front = false;
        letGo();
        // Whoever leaves may not come back.
        ask(LEAVE);
        hold();
        super.onPause();
    }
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
    void page(String text) {
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) return;
            if (text.equals("leave")) finish(); else netplay.show(text);
            if (awaited) closed();
            awaited = false;
        });
    }
    void shape(float to) {
        runOnUiThread(() -> {
            across = to;
            picture.requestLayout();
        });
    }
    void rumble(int port, boolean on) {
        shaking[port] = on;
        runOnUiThread(() -> shake(port));
    }
    private void shake(int port) {
        InputDevice d = in.on(port);
        Vibrator v = d == null ? null : d.getVibrator();
        // A handheld's own controls have none, but the handheld does.
        if ((v == null || !v.hasVibrator()) && port == 0) v = (Vibrator) getSystemService(VIBRATOR_SERVICE);
        if (v == null || !v.hasVibrator()) return;
        int much = Math.min(255, in.now[port][3] * 255 / 100);
        if (!shaking[port] || much == 0 || held()) v.cancel();
        else v.vibrate(VibrationEffect.createWaveform(new long[] {1000}, new int[] {v.hasAmplitudeControl() ? much : VibrationEffect.DEFAULT_AMPLITUDE}, 0));
    }

    // ---- Menus ----

    private void ask(int what) { keys(1L << what, 0); }
    private boolean held() { return !front || dialogs > 0; }
    private void hold() {
        pause(held());
        for (int k = 0; k < 4; k++) if (shaking[k]) shake(k);
    }
    /** Whatever is held now is let go of where the game doesn't see it. */
    private void letGo() {
        in.clear();
        touch.rest(touch.quiet());
        step();
    }
    private void opened() {
        if (dialogs == 0) letGo();
        dialogs++;
        hold();
    }
    private void closed() { dialogs--; hold(); }
    AlertDialog show(AlertDialog.Builder b) {
        opened();
        // A choice that opens another dialog has done so by the time this one reports its end.
        return Ui.show(b.setOnDismissListener(d -> closed()));
    }
    private void choose(String title, String[] items, IntConsumer pick) {
        show(new AlertDialog.Builder(this).setTitle(title).setItems(items, (d, i) -> pick.accept(i)));
    }

    void menu() { if (dialogs == 0) openMenu(); }
    private void openMenu() {
        if (netplay != null) {
            choose("The others wait while this is open", new String[] {"Netplay: players, chat, reset, leaving", "Settings and controls", "Take a picture", "Share the log", "Close game"}, i -> {
                if (i == 0) {
                    opened();
                    awaited = true;
                    net("open");
                }
                if (i == 1) settings();
                if (i == 2) shot();
                if (i == 3) Log.share(this);
                if (i == 4) finish();
            });
            return;
        }
        choose(null, new String[] {"Save state", "Load state", "Speed and pause", "Disc, cheats and reset", "Settings and controls", "Take a picture", "Share the log", "Close game"}, i -> {
            if (i == 0) saveState();
            if (i == 1) loadState();
            if (i == 2) speed();
            if (i == 3) console();
            if (i == 4) settings();
            if (i == 5) shot();
            if (i == 6) Log.share(this);
            if (i == 7) finish();
        });
    }

    private void speed() {
        int[] what = {FAST, PAUSE, ADVANCE, SLOWER, FASTER};
        choose("Speed and pause", new String[] {"Fast forward, on or off", "Pause, or go on", "Pause, or go one frame on", "Slower", "Faster"}, i -> ask(what[i]));
    }

    private void console() {
        choose("Disc, cheats and reset", new String[] {"Change the disc", "Cheats", "Open a file of cheats", "Press reset"}, i -> {
            if (i == 0) chooseDisc();
            if (i == 1) cheats();
            if (i == 2) if (game.isEmpty()) say("Cheats are for discs only."); else pick(PICK_CHEATS);
            if (i == 3) ask(RESET);
        });
    }

    // ---- States ----

    private void saveState() { states("Save state", new ArrayList<>(), i -> ask(SAVE_SLOT + i)); }
    private void loadState() {
        ArrayList<String> more = new ArrayList<>();
        ArrayList<Integer> what = new ArrayList<>();
        more.add("Back to before the last load");
        what.add(UNDO_LOAD);
        if (new File(states + ".undo").exists()) { more.add("The state that was last saved over"); what.add(UNDO_SAVE); }
        if (oldState.exists()) { more.add("The state from before there were slots"); what.add(OLD_STATE); }
        states("Load state", more, i -> ask(i < 10 ? LOAD_SLOT + i : what.get(i - 10)));
    }
    /** The ten slots with their pictures, then `more`. */
    private void states(String title, ArrayList<String> more, IntConsumer pick) {
        String[][] slots = Core.slots(states);
        ArrayList<String> items = new ArrayList<>();
        for (int i = 0; i < slots.length; i++) items.add("Slot " + (i + 1) + ": " + slots[i][1]);
        items.addAll(more);
        float dp = getResources().getDisplayMetrics().density;
        ArrayAdapter<String> list = new ArrayAdapter<String>(this, android.R.layout.activity_list_item, android.R.id.text1, items) {
            @Override public View getView(int i, View old, ViewGroup parent) {
                View v = super.getView(i, old, parent);
                ImageView small = v.findViewById(android.R.id.icon);
                small.setLayoutParams(new LinearLayout.LayoutParams(Math.round(80 * dp), Math.round((i < slots.length ? 60 : 40) * dp)));
                small.setImageBitmap(i < slots.length && slots[i][0].equals("1") ? BitmapFactory.decodeFile(slots[i][2]) : null);
                TextView text = v.findViewById(android.R.id.text1);
                text.setTextSize(17);
                text.setGravity(Gravity.CENTER_VERTICAL);
                text.setPadding(Math.round(12 * dp), 0, 0, 0);
                // The layout's own text is grey, which should only mean that there is nothing in a slot.
                text.setTextColor(i < slots.length && !slots[i][0].equals("1") ? 0x80FFFFFF : 0xFFFFFFFF);
                ((LinearLayout) v).setGravity(Gravity.CENTER_VERTICAL);
                return v;
            }
        };
        show(new AlertDialog.Builder(this).setTitle(title).setAdapter(list, (d, i) -> pick.accept(i)));
    }

    /** Texture packs and dumps belong where a computer can reach them, so `saves/Load` and `saves/Dump` lead there. */
    private void share() {
        File out = getExternalFilesDir(null);
        if (out == null) return;
        new File(Core.folder(this)).mkdirs();
        for (String s : new String[] { "Load", "Dump" }) {
            new File(out, s + "/Textures").mkdirs();
            try { android.system.Os.symlink(out + "/" + s, Core.folder(this) + "/" + s); } catch (android.system.ErrnoException e) { /* It is there already. */ }
        }
    }

    // ---- Pictures ----

    private void shot() {
        if (picture.getWidth() == 0 || !picture.getHolder().getSurface().isValid()) return;
        Bitmap b = Bitmap.createBitmap(picture.getWidth(), picture.getHeight(), Bitmap.Config.ARGB_8888);
        PixelCopy.request(picture, b, r -> {
            if (r != PixelCopy.SUCCESS) say("The picture could not be taken."); else new Thread(() -> say(keep(b))).start();
        }, new Handler(Looper.getMainLooper()));
    }
    /** Puts a picture where the device keeps them, or before Android 10, which wants a permission for that, with the app's files. */
    private String keep(Bitmap b) {
        String name = (game.isEmpty() ? "program" : game) + "-" + new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.ROOT).format(new Date()) + ".png";
        try {
            File at = new File(getExternalFilesDir(Environment.DIRECTORY_PICTURES), name);
            Uri uri = null;
            if (Build.VERSION.SDK_INT >= 29) {
                ContentValues v = new ContentValues();
                v.put(MediaStore.Images.Media.DISPLAY_NAME, name);
                v.put(MediaStore.Images.Media.MIME_TYPE, "image/png");
                v.put(MediaStore.Images.Media.RELATIVE_PATH, Environment.DIRECTORY_PICTURES + "/dolphin-blood");
                uri = getContentResolver().insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, v);
                if (uri == null) throw new IOException("no place");
            }
            try (OutputStream out = uri == null ? new FileOutputStream(at) : getContentResolver().openOutputStream(uri)) { b.compress(Bitmap.CompressFormat.PNG, 100, out); }
            return "Picture saved: " + (uri == null ? at.getPath() : "Pictures/dolphin-blood/" + name);
        } catch (IOException | RuntimeException e) {
            return "The picture could not be saved.";
        }
    }

    // ---- Settings ----

    private void settings() {
        new Settings(this, new Settings.Host() {
            @Override public AlertDialog show(AlertDialog.Builder b) { return GameActivity.this.show(b); }
            @Override public void show(Press p) {
                opened();
                p.setOnDismissListener(d -> closed());
                p.show();
            }
            @Override public void changed() {
                controls();
                ask(SETTINGS);
            }
            @Override public void layout() {
                touch.setVisibility(View.VISIBLE);
                opened();
                touch.edit(GameActivity.this::arranged);
            }
        }, game).open(this::openMenu);
    }
    private void arranged() {
        if (!Core.set(this, "", "App.TouchLayout", touch.edited(), false)) say("The file could not be written.");
        controls();
        closed();
    }
    private boolean microphone() { return (Core.device(this, "slot-a") + " " + Core.device(this, "slot-b")).contains("mic"); }
    /** Reads the controls and what else is Java's of the settings. */
    private void controls() {
        in.read(game);
        touch.microphone(speaking);
        touch.set(Core.setting(this, game, "App.TouchLayout"), Core.setting(this, game, "App.TouchOpacity"));
        touch.setVisibility(Core.setting(this, game, "App.TouchControls").equals("True") ? View.VISIBLE : View.GONE);
        step();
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
            byte[] b = Ui.read(this, uri), whole = Core.carry(to, b);
            fresh.getParentFile().mkdirs();
            try (FileOutputStream out = new FileOutputStream(fresh)) { out.write(b); }
            if (Core.cheats(fresh).length == 0) {
                fresh.delete();
                say("There are no Action Replay or Gecko codes in this file.");
                return;
            }
            // The game's own settings are in the same file.
            if (whole != null) try (FileOutputStream out = new FileOutputStream(fresh)) { out.write(whole); }
            if (!fresh.renameTo(to)) throw new IOException("rename");
        } catch (IOException | RuntimeException e) {
            say("This file can't be read.");
            return;
        }
        ask(CHEATS);
        cheats();
    }

    // ---- Gamepads ----

    /** Works out what everything held now means, and tells the machine. */
    void step() {
        in.step();
        for (int k = 0; k < 4; k++) {
            int[] n = in.now[k], both = k == 0 ? touch.add(n[1], n[2]) : new int[] {n[1], n[2]};
            pad(k, n[0] != 0, both[0], both[1]);
        }
        long pressed = in.pressed, mine = 1L << MENU | 1L << SHOT | 1L << EXIT;
        keys(pressed & ~mine, in.down | (touch.speaks() ? 1L << MIC : 0));
        if ((pressed & 1L << SHOT) != 0) shot();
        if ((pressed & 1L << EXIT) != 0) finish(); else if ((pressed & 1L << MENU) != 0) menu();
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (in == null) return super.dispatchKeyEvent(e);
        if (e.getKeyCode() == KeyEvent.KEYCODE_BACK) {
            if (e.getAction() == KeyEvent.ACTION_UP) if (touch.editing()) arranged(); else menu();
            return true;
        }
        if (dialogs == 0 && !e.isFromSource(InputDevice.SOURCE_GAMEPAD)) key(e.getScanCode(), e.getAction() == KeyEvent.ACTION_DOWN);
        if (dialogs > 0 || !in.key(e)) return super.dispatchKeyEvent(e);
        if (!in.ids.isEmpty()) touch.rest(true);
        step();
        return true;
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (in == null || dialogs > 0 || !in.motion(e)) return super.dispatchGenericMotionEvent(e);
        // A stick at rest may still tremble.
        if (in.used()) touch.rest(true);
        step();
        return true;
    }
}
