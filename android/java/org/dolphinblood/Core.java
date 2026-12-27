package org.dolphinblood;

import android.content.Context;
import java.io.File;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;

/** What the emulator's library does without a game running. Its answers are bytes, or null. */
class Core {
    static { System.loadLibrary("gekko"); }
    private static native byte[] call(int what, String path, byte[] data, int n);

    /** A disc: its game's six-character code, its number (0 is the first) and its title. */
    static class Disc { String game, title; int number; }

    /** What the disc image open as `fd` holds, or null if it isn't one. */
    static Disc disc(int fd) {
        byte[] b = call(1, "fd:" + fd, null, 0);
        if (b == null || b.length < 7) return null;
        Disc d = new Disc();
        d.game = new String(b, 0, 6, StandardCharsets.ISO_8859_1);
        d.number = b[6];
        d.title = new String(b, 7, b.length - 7, Charset.forName(b[3] == 'J' ? "Shift_JIS" : "windows-1252")).trim();
        return d;
    }

    /** The cheats in a file, each its name after '+' if it is on, '-' if off or '?' if there is nothing in it to run. */
    static String[] cheats(File f) { return lines(call(2, f.getPath(), null, 0)); }
    static boolean switchCheat(File f, int k, boolean on) { return call(3, f.getPath(), null, k * 2 + (on ? 1 : 0)) != null; }

    /** The saves on all memory cards, each its game's code, blocks and name, separated by tabs. */
    static String[] saves(Context c) { return lines(call(4, folder(c), null, 0)); }
    /** Number `k` of them as a .gci file, or null. */
    static byte[] save(Context c, int k) { return call(5, folder(c), null, k); }
    /** Puts a .gci file on its game's memory card; returns what went wrong, or null. */
    static String addSave(Context c, byte[] gci) {
        byte[] b = call(6, folder(c), gci, 0);
        return b == null ? null : new String(b, StandardCharsets.UTF_8);
    }

    /** What is plugged in at `name` (port1 to port4, slot-a, slot-b, serial1, serial2), as `pe_set` in pe.blood has it; "" without a setting. */
    static String device(Context c, String name) {
        byte[] b = call(7, folder(c), name.getBytes(StandardCharsets.UTF_8), 0);
        return b == null ? "" : new String(b, StandardCharsets.UTF_8);
    }
    /** Plugs in something else, from the next start of a game on. */
    static boolean setDevice(Context c, String name, String value) { return call(8, folder(c), (name + "=" + value).getBytes(StandardCharsets.UTF_8), 0) != null; }

    // ---- Settings and controls: see input_app.blood ----

    private static String ask(int what, Context c, int n, String... lines) {
        byte[] b = call(what, folder(c), String.join("\n", lines).getBytes(StandardCharsets.UTF_8), n);
        return b == null ? "" : new String(b, StandardCharsets.UTF_8);
    }
    private static String[][] table(String text) {
        if (text.isEmpty()) return new String[0][];
        String[] rows = text.split("\n");
        String[][] out = new String[rows.length][];
        for (int i = 0; i < rows.length; i++) out[i] = rows[i].split("\t", -1);
        return out;
    }

    /** Every setting: page, name, when (1 is from the next start, 2 has a screen of its own), app (1 is the Mac's), title, help, value,
     *  what to call that, "1" if `game` has its own, then the choices: value and name of each. */
    static String[][] settings(Context c, String game) { return table(ask(10, c, 0, game)); }
    static String setting(Context c, String game, String name) {
        for (String[] s : settings(c, game)) if (s[1].equals(name)) return s[6];
        return "";
    }
    /** `value` null takes it out of the file again. */
    static boolean set(Context c, String game, String name, String value, boolean own) { return !ask(11, c, 0, game, name, value == null ? "-" : value, own ? "1" : "0").isEmpty(); }

    /** The map of all controls for `step`, and what in the files wasn't understood. */
    static byte[] map(Context c, String game) { return call(12, folder(c), game.getBytes(StandardCharsets.UTF_8), 0); }
    static String mapWrong(Context c, String game) { return ask(13, c, 0, game).trim(); }
    static byte[] step(byte[] all) { return call(14, "", all, 0); }
    /** Port 0 to 3, or 4 for the hotkeys: kind ("1" for a number), name, title, value, least and most. */
    static String[][] controls(Context c, String game, int port) { return table(ask(15, c, port, game)); }
    static boolean bind(Context c, String game, int port, String name, String value) { return !ask(16, c, port, game, name, value).isEmpty(); }
    static String bound(Context c, String game, int port, String name) { return ask(17, c, port, game, name); }
    static boolean unbind(Context c, String game, int port) { return !ask(18, c, port, game).isEmpty(); }
    /** What was pressed, to be written in the file, or "" while that isn't clear. */
    static String caught(byte[] moments, boolean many) {
        byte[] b = call(19, "", moments, many ? 1 : 0);
        return b == null ? "" : new String(b, StandardCharsets.UTF_8);
    }
    /** "0", "1" once it is time to let go or "2" at the end; the middle; the sizes. */
    static String[] measured(byte[] points) { return new String(call(20, "", points, 0), StandardCharsets.UTF_8).split("\n", -1); }
    /** Which of the gamepads `names` is on each port, or -1. */
    static int[] assign(Context c, int[] was, java.util.List<String> names) {
        String[] r = ask(21, c, 0, was[0] + " " + was[1] + " " + was[2] + " " + was[3] + "\n" + String.join("\n", names)).split(" ");
        int[] out = new int[4];
        for (int k = 0; k < 4; k++) out[k] = Integer.parseInt(r[k]);
        return out;
    }
    static String device(Context c, java.util.List<String> names, int k) { return ask(22, c, k, String.join("\n", names)); }
    static boolean want(Context c, int port, String device) { return !ask(23, c, port, "", device).isEmpty(); }
    static String wanted(Context c, int port) { return ask(24, c, port, ""); }
    /** What can be plugged in where: name, title, help, value, what to call that, then the choices: value and name of each. */
    static String[][] devices(Context c) { return table(ask(30, c, 0, "")); }
    static final int SAVE = 0, LOAD = 8, USE = 16;
    static boolean profile(Context c, String game, int port, int what, String name) { return !ask(25, c, port + what, game, name).isEmpty(); }
    static String profileOf(Context c, String game, int port) { return ask(26, c, port, game); }
    /** The ten slots: "1" if something is in it, when that was saved, and the file of its picture. */
    static String[][] slots(String base) { return table(new String(call(27, base, null, 0), StandardCharsets.UTF_8)); }
    /** Which input each of Android's keys is. */
    static int[] codes() {
        java.nio.IntBuffer b = java.nio.ByteBuffer.wrap(call(28, "", null, 0)).order(java.nio.ByteOrder.LITTLE_ENDIAN).asIntBuffer();
        int[] out = new int[b.remaining()];
        b.get(out);
        return out;
    }
    /** A new file of cheats with the game's own settings of the old one. */
    static byte[] carry(File old, byte[] fresh) { return call(29, old.getPath(), fresh, 0); }

    static String folder(Context c) { return c.getFilesDir() + "/saves"; }
    /** Texture packs and dumps belong where a computer can reach them, so `saves/Load` and `saves/Dump` lead there. */
    static void share(Context c) {
        File out = c.getExternalFilesDir(null);
        if (out == null) return;
        new File(folder(c)).mkdirs();
        for (String s : new String[] { "Load", "Dump" }) {
            new File(out, s + "/Textures").mkdirs();
            try { android.system.Os.symlink(out + "/" + s, folder(c) + "/" + s); } catch (android.system.ErrnoException e) { /* It is there already. */ }
        }
    }
    private static String[] lines(byte[] b) { return b == null ? new String[0] : new String(b, StandardCharsets.UTF_8).split("\n"); }
}
