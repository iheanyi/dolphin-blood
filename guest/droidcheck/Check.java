package org.dolphinblood;

import android.content.Context;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import java.io.File;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.IntBuffer;
import java.nio.channels.FileChannel;
import java.util.Arrays;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.function.BooleanSupplier;

/** What the library needs of the activity, without a screen. */
class GameActivity {
    native void start(String path, String saves, String name);
    native void stop();
    native void surface(Surface s);
    native void resized(int w, int h);
    native void pad(int port, boolean there, int hi, int lo);
    native void keys(long pressed, long held);
    native void pause(boolean on);
    native void disc(int fd);
    native void key(int scan, boolean down);
    native void net(String what);
    final LinkedBlockingQueue<String> pages = new LinkedBlockingQueue<>();
    void page(String text) { pages.add(text); }
    final LinkedBlockingQueue<String> said = new LinkedBlockingQueue<>();
    void say(String text) { said.add(text); }
    void rumble(int port, boolean on) {}
    final LinkedBlockingQueue<Float> shapes = new LinkedBlockingQueue<>();
    void shape(float across) { shapes.add(across); }
    void wantDisc(int now) {}
}

/** Plays a game with the Android app's own library, `Core` and `Inputs`, on this computer. */
class Check {
    static final int PAD = 0x1000511, KEYBOARD = 0x101;
    static int good, bad;
    static Context c;
    static Inputs in;

    static void expect(String what, Object got, Object want) {
        if (got.equals(want)) good++; else { bad++; System.out.println(what + ": " + got + " and not " + want); }
    }
    static String port(int k) { int[] p = in.now[k]; return String.format("%d %08x %08x %d", p[0], p[1], p[2], p[3]); }
    static boolean key(int device, int code, boolean down) {
        boolean ours = in.key(new KeyEvent(device, device == 9 ? KEYBOARD : PAD, down, code, 0));
        in.step();
        return ours;
    }
    static void move(int device, float... axes) { in.motion(new MotionEvent(device, axes)); in.step(); }
    static String tap(int device, int... codes) {
        StringBuilder out = new StringBuilder();
        for (int code : codes) { key(device, code, true); out.append(Long.toHexString(in.pressed)).append(' '); }
        for (int k = codes.length; k-- > 0; ) { key(device, codes[k], false); out.append(Long.toHexString(in.pressed)).append(' '); }
        return out.toString().trim();
    }

    static void controls() {
        new InputDevice(5, "Thor", PAD, 0, 1, 11, 14, 15, 16, 17, 18, 32);
        new InputDevice(9, "Keyboard", KEYBOARD);
        in = new Inputs(c);
        in.read("");
        String rest = "1 00808080 80800000 100";
        move(5);
        expect("at rest", port(0), rest);
        // A south, B west, X east, Y north, Z on the right shoulder; the left one is free.
        int[][] all = {{96, 0x100}, {99, 0x200}, {97, 0x400}, {100, 0x800}, {103, 0x10}, {102, 0}, {108, 0x1000}, {19, 8}, {20, 4}, {21, 1}, {22, 2}};
        for (int[] b : all) {
            key(5, b[0], true);
            expect("button " + b[0], in.now[0][1], 0x808080 | b[1] << 16);
            key(5, b[0], false);
        }
        expect("let go", port(0), rest);
        // Up on Android's sticks is less; the triggers say how far, and are buttons, too.
        move(5, 0, 1, 1, -0.5f);
        expect("the stick", port(0), String.format("1 0080%02x%02x 80800000 100", in.now[0][1] >> 8 & 255, in.now[0][1] & 255));
        expect("right and up", (in.now[0][1] >> 8 & 255) > 190 && (in.now[0][1] & 255) > 160, true);
        move(5, 11, -1, 14, 1);
        expect("the C stick left and down", (in.now[0][2] >>> 24) < 60 && (in.now[0][2] >> 16 & 255) < 60, true);
        move(5, 17, 0.5f);
        expect("a trigger half way", port(0), "1 00808080 80808000 100".replace("80808000", String.format("8080%02x00", in.now[0][2] >> 8 & 255)));
        expect("how far", Math.abs((in.now[0][2] >> 8 & 255) - 127) <= 1, true);
        move(5, 17, 1, 18, 1);
        expect("both triggers", port(0), "1 00e08080 8080ffff 100");
        key(5, 104, true);
        move(5);
        expect("their buttons don't count beside the axes", port(0), rest);
        key(5, 104, false);
        move(5, 15, -1, 16, 1);
        expect("a cross that is an axis", in.now[0][1], 0x858080);
        move(5);
        // Select alone is the menu once it is let go, with another it is that hotkey only.
        expect("the menu", tap(5, 109), "0 1");
        expect("saving", tap(5, 109, 103), "0 800 0 0");
        key(5, 109, true);
        key(5, 96, true);
        expect("the microphone's button", (in.down >> 39 & 1) + " " + port(0), "1 " + rest);
        key(5, 96, false);
        key(5, 109, false);
        // A keyboard, whose arrows are the stick; and the system's keys stay the system's.
        key(9, 19, true);
        expect("an arrow", (in.now[0][1] >> 16 & 255) == 0x80 && (in.now[0][1] & 255) > 190, true);
        key(9, 19, false);
        expect("the volume", key(9, 24, true), false);
        // Another gamepad, by adb, gets the next port; one that comes back gets its own.
        key(-1, 96, true);
        expect("the second port", port(1), "1 01808080 80800000 100");
        expect("and not the first", port(0), rest);
        key(-1, 96, false);
        InputDevice.all.remove(5);
        in.assign();
        in.step();
        expect("one without its gamepad", port(1) + port(2), "1 00808080 80800000 1000 00808080 80800000 100");
        new InputDevice(6, "Thor", PAD, 0, 1);
        key(6, 96, true);
        expect("back again", in.now[0][1], 0x1808080);
        key(6, 96, false);
        // Changed by the player.
        expect("changing", Core.bind(c, "", 0, "Buttons/A", "`Button E`"), true);
        in.read("");
        key(6, 97, true);
        expect("changed", in.now[0][1] >> 16 & 0x100, 0x100);
        key(6, 97, false);
        expect("a profile", Core.profile(c, "", 0, Core.SAVE, "Mine") && new File(Core.folder(c), "profiles/Mine.ini").exists(), true);
        expect("first again", Core.unbind(c, "", 0) && Core.bound(c, "", 0, "Buttons/A").contains("Button S"), true);
        expect("a gamepad for a port", Core.want(c, 1, Core.device(c, in.names, 2)) && Core.wanted(c, 1).endsWith("Thor"), true);
        expect("any again", Core.want(c, 1, ""), true);
        for (String[] r : Core.controls(c, "", 0)) if (r.length != 6) expect("a row of the controls", Arrays.toString(r), "6 parts");
        for (String[] s : Core.settings(c, "GALE01")) if (s.length < 9 || s.length % 2 == 0) expect("a setting", Arrays.toString(s), "9 parts and pairs");
        for (String[] d : Core.devices(c)) if (d.length < 9 || d.length % 2 == 0) expect("a device", Arrays.toString(d), "5 parts and pairs");
        expect("all of them", Core.devices(c).length, 7);
        expect("what is there at first", Core.devices(c)[4][4] + ", " + Core.devices(c)[6][4], "Memory card, Nothing");
        expect("a microphone", Core.setDevice(c, "slot-b", "mic 10") ? Core.device(c, "slot-b") + ", " + Core.devices(c)[5][4] : "", "mic 10, Microphone, louder");
        expect("a layout", Core.set(c, "", "App.TouchLayout", "A -0.240 0.560 0.100, Stick 0.200 0.500 0.140", false) ? Core.setting(c, "", "App.TouchLayout") : "", "A -0.240 0.560 0.100, Stick 0.200 0.500 0.140");
    }

    static void says(GameActivity g, String want) throws InterruptedException {
        String s = g.said.poll(60, TimeUnit.SECONDS);
        expect("said", s == null ? "nothing" : s, want);
    }
    /** How many colours a BMP file has. */
    static long colours(String file) throws java.io.IOException {
        ByteBuffer b = ByteBuffer.wrap(java.nio.file.Files.readAllBytes(new File(file).toPath()));
        b.position(54);
        return java.util.stream.IntStream.generate(b::getInt).limit(160 * 120).distinct().count();
    }
    static void game(String path, boolean gpu) throws Exception {
        String saves = Core.folder(c), base = saves + "/game.dol";
        Core.set(c, "", "App.StateOnExit", "True", false);
        Core.set(c, "", "App.ResumeOnStart", "True", false);
        GameActivity g = new GameActivity();
        g.surface(new Surface());
        g.start(path, saves, "game.dol");
        Thread.sleep(500);
        g.keys(1L << 29, 0); says(g, "Saved to slot 1");
        String[][] slots = Core.slots(base);
        expect("the slots", slots.length + slots[0][0] + slots[1][0] + new File(slots[0][2]).length(), "1010" + (54 + 160 * 120 * 4));
        expect("a picture with something in it", colours(slots[0][2]) > 50, true);
        // With a menu open, as the app's are.
        g.pause(true);
        g.keys(1L << 38, 0); says(g, "Saved to slot 10");
        expect("another", colours(Core.slots(base)[9][2]) > 50, true);
        g.keys(1L << 19, 0); says(g, "Loaded slot 1");
        g.keys(1L << 17, 0); says(g, "Back to before the state was loaded");
        g.keys(1L << 20, 0); says(g, "Slot 2 is empty");
        g.keys(1L << 62, 0); says(g, "There is no such state, or it is from another version");
        g.keys(1L << 9, 0); says(g, "Fast forward: no limit");
        g.keys(1L << 1, 0); says(g, "Paused");
        g.pause(false);
        g.keys(1L << 1, 0); says(g, "Running");
        Core.set(c, "", "App.Speed", "50", false);
        g.keys(1L << 59, 0);
        g.keys(1L << 7, 0); says(g, "Speed: 60%");
        if (gpu) {
            // The picture's shape while the game runs, and a window that takes it.
            expect("4:3 without being told", g.shapes.size(), 0);
            g.resized(1440, 1080);
            for (String[] s : new String[][] {{"3", "all of the screen"}, {"1", "16:9"}, {"2", "4:3"}}) {
                Core.set(c, "", "Video_Settings.AspectRatio", s[0], false);
                g.keys(1L << 59, 0);
                Float f = g.shapes.poll(60, TimeUnit.SECONDS);
                expect("the shape", f == null ? "none" : f < 0 ? "all of the screen" : f == 0 ? "4:3" : f > 1.5 && f < 2 ? "16:9" : f, s[1]);
                g.resized(1920, 1080 - Integer.parseInt(s[0]));
                Thread.sleep(200);
            }
            g.keys(1L << 29, 0); says(g, "Saved to slot 1");
        }
        g.keys(1L << 60, 0);
        g.pause(true);
        for (int k = 0; k < 600 && !new File(base + ".auto.bmp").exists(); k++) Thread.sleep(100);
        expect("a state from leaving", new File(base + ".auto").length() > 1000, true);
        g.stop();
    }
    static void resume(String path) throws InterruptedException {
        GameActivity g = new GameActivity();
        g.surface(new Surface());
        g.start(path, Core.folder(c), "game.dol");
        says(g, "Resumed");
        g.stop();
    }

    /** Waits for a page of netplay that begins with `number` and has `text` in it. */
    static String page(GameActivity g, int number, String text) throws InterruptedException {
        String last = "none";
        for (long end = System.nanoTime() + 60_000_000_000L; System.nanoTime() < end; ) {
            String p = g.pages.poll(1, TimeUnit.SECONDS);
            if (p == null) continue;
            last = p;
            if (number < 0 ? p.equals(text) : p.startsWith(number + "\t") && p.contains(text)) { good++; return p; }
        }
        expect("a page", last, number + " with " + text);
        return last;
    }
    /** Hosts a game that the Mac's `gekko` joins, by netplay's pages alone. */
    static void netplay(String path, String gekko, String port, String renderer) throws Exception {
        java.nio.file.Files.write(new File(Core.folder(c), "netplay.ini").toPath(), ("[Netplay]\nPort = " + port + "\n").getBytes());
        GameActivity g = new GameActivity();
        g.surface(new Surface());
        g.net("start");
        g.start(path, Core.folder(c), "game.dol");
        page(g, 0, "Port to host on: " + port);
        g.net("pick 0 2"); expect("a text to type", page(g, 20, "Your name").split("\t")[4], "Player");
        g.net("type 20 Thor\u00e9 and more than fits"); page(g, 0, "Your name: Thor?? and more ");
        // An answer to a page that is gone, and some that make no sense.
        for (String s : new String[] {"pick 20 0", "pick 0 77", "pick 0 x", "pick", "", "back 5", "nothing 0 1"}) g.net(s);
        g.net("pick 0 0"); page(g, 1, "nobody has joined yet");
        Process p = new ProcessBuilder(gekko, "--netplay", "--join", "127.0.0.1:" + port, "--name", "Mac", "--renderer", renderer, "--fields", "8000", "--chat", "hello", "--press", "100", "30", "01008080", path).redirectErrorStream(true).start();
        page(g, 1, "Mac: hello");
        g.net("pick 1 6"); page(g, 6, "3 fields, 50 ms");
        g.net("pick 6 2"); page(g, 1, "Delay of the buttons: 3 fields");
        g.net("pick 1 0"); page(g, -1, "");
        g.pad(0, true, 0x02008080, 0x80800000);
        Thread.sleep(2000);
        g.pause(true);
        g.net("open"); page(g, 14, "Player 2: Mac");
        g.net("pick 14 1"); page(g, 23, "Say something");
        g.net("type 23 hi"); page(g, 14, ": hi");
        g.net("pick 14 2"); page(g, -1, "");
        g.pause(false);
        Thread.sleep(3000);
        g.net("open"); page(g, 14, "Mac");
        g.net("pick 14 3"); page(g, -1, "leave");
        g.stop();
        String said = new String(p.getInputStream().readAllBytes());
        expect("the Mac's side", p.waitFor() + " " + (said.contains("stopped the game for a moment") && said.contains("goes on") && said.contains("The host is gone") && !said.contains("Out of step")), "0 true");
        if (bad != 0) System.out.println(said + g.said);
        expect("nothing of one's own is touched", new File(Core.folder(c), "sram.raw").exists() + " " + new File(Core.folder(c), "card-a.raw").exists() + " " + new File(Core.folder(c), "netplay/program/card-a.raw").exists(), "false false true");
    }

    // What include/aaudio.c shows, in its order.
    static final int OPENED = 0, CLOSED = 1, STATE = 2, ASKED = 3, PLAYED = 4, SOUNDING = 5, STARTS = 6, REFUSED = 7, SIZE = 8, UNPLUG = 9, LATE = 10;
    static final int STARTED = 4, PAUSED = 6;
    static IntBuffer out;
    static void waits(String what, BooleanSupplier until) throws InterruptedException {
        for (int k = 0; k < 600 && !until.getAsBoolean(); k++) Thread.sleep(50);
        expect(what, until.getAsBoolean(), true);
    }
    /** Whether more than silence is played from now on. The music rests for a quarter of a second at most. */
    static void sounds(String what, boolean want) throws InterruptedException {
        if (want) {
            int from = out.get(SOUNDING);
            waits(what, () -> out.get(SOUNDING) > from + 4000);
            return;
        }
        // What was on its way goes first.
        Thread.sleep(500);
        int from = out.get(SOUNDING), played = out.get(PLAYED);
        waits(what + ", the output goes on", () -> out.get(PLAYED) > played + 44100);
        expect(what, out.get(SOUNDING) - from, 0);
    }
    static void set(GameActivity g, String name, String value) {
        Core.set(c, "", name, value, false);
        g.keys(1L << 59, 0);
    }
    static void sound(String path, String file) throws Exception {
        try (RandomAccessFile f = new RandomAccessFile(file, "rw")) {
            out = f.getChannel().map(FileChannel.MapMode.READ_WRITE, 0, 64).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer();
        }
        GameActivity g = new GameActivity();
        g.surface(new Surface());
        g.start(path, Core.folder(c), "game.dol");
        sounds("music", true);
        expect("what the output is asked for", out.get(ASKED) + " " + out.get(OPENED) + " " + out.get(SIZE), "1 1 384");
        set(g, "DSP.Muted", "True"); sounds("muted", false);
        set(g, "DSP.Muted", "False"); sounds("no longer muted", true);
        set(g, "DSP.Volume", "0"); sounds("no volume", false);
        set(g, "DSP.Volume", "100"); sounds("volume", true);
        // The hotkey only stops the game, a menu the output, too.
        g.keys(1L << 1, 0); says(g, "Paused"); sounds("stopped", false);
        g.keys(1L << 1, 0); says(g, "Running"); sounds("running again", true);
        g.pause(true);
        waits("a menu rests the output", () -> out.get(STATE) == PAUSED);
        int played = out.get(PLAYED);
        // Something asked for in the menu doesn't wake it.
        g.keys(1L << 20, 0); says(g, "Slot 2 is empty");
        Thread.sleep(500);
        expect("nothing is played meanwhile", out.get(PLAYED) - played, 0);
        g.pause(false);
        sounds("after the menu", true);
        // Going on before the output has come to rest: it refuses, and has to be asked again.
        int refused = out.get(REFUSED);
        for (int k = 0; k < 50 && out.get(REFUSED) == refused; k++) {
            waits("playing", () -> out.get(STATE) == STARTED);
            g.pause(true);
            for (int n = 0; n < 10000 && out.get(STATE) == STARTED; n++) Thread.sleep(0, 100000);
            g.pause(false);
            Thread.sleep(100);
        }
        expect("refused", out.get(REFUSED) > refused, true);
        sounds("after a short menu", true);
        out.put(LATE, 1);
        waits("more is kept after it ran dry", () -> out.get(SIZE) == 576);
        out.put(LATE, 0);
        out.put(UNPLUG, 1);
        waits("another output", () -> out.get(OPENED) == 2 && out.get(CLOSED) == 1);
        sounds("on the other output", true);
        g.stop();
        waits("closed", () -> out.get(CLOSED) == 2);
    }

    public static void main(String[] a) throws Exception {
        File files = new File(a[1]);
        c = new Context(files);
        new File(Core.folder(c)).mkdirs();
        // A process plays one game, as in the app.
        Core.set(c, "", "App.Renderer", a[2], false);
        if (a.length > 5) netplay(a[0], a[3], a[4], a[5]); else if (a.length > 4) sound(a[0], a[4]); else if (a.length > 3) resume(a[0]); else { controls(); game(a[0], !a[2].equals("software")); }
        System.out.println(bad == 0 ? "ok: " + good + " things" : bad + " wrong");
        System.exit(bad == 0 ? 0 : 1);
    }
}
