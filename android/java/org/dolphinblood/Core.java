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

    static String folder(Context c) { return c.getFilesDir() + "/saves"; }
    private static String[] lines(byte[] b) { return b == null ? new String[0] : new String(b, StandardCharsets.UTF_8).split("\n"); }
}
