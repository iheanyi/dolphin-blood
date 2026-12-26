package org.dolphinblood;

import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Build;
import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;

/** Sends what the emulator wrote about the last two runs, as text. */
class Log {
    static void share(Context c) {
        String version = "?";
        try {
            version = c.getPackageManager().getPackageInfo(c.getPackageName(), 0).versionName;
        } catch (PackageManager.NameNotFoundException e) {
            // It is this app.
        }
        String chip = Build.VERSION.SDK_INT >= 31 ? Build.SOC_MODEL : Build.HARDWARE;
        String text = "dolphin-blood " + version + " on " + Build.MODEL + " (" + chip + "), Android " + Build.VERSION.RELEASE
            + "\n\n==== Last run ====\n" + tail(c, "log.txt") + "\n==== Run before ====\n" + tail(c, "log.txt.old");
        c.startActivity(Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain")
            .putExtra(Intent.EXTRA_SUBJECT, "dolphin-blood log").putExtra(Intent.EXTRA_TEXT, text), "Share log"));
    }

    /** The start and end of a log; an intent has room for about 500 KB. */
    private static String tail(Context c, String name) {
        try (RandomAccessFile f = new RandomAccessFile(new File(c.getFilesDir(), "saves/" + name), "r")) {
            int most = 60000;
            if (f.length() <= most) return read(f, 0, (int) f.length());
            return read(f, 0, most / 2) + "\n[...]\n" + read(f, f.length() - most / 2, most / 2);
        } catch (IOException e) {
            return "(none)\n";
        }
    }
    private static String read(RandomAccessFile f, long at, int n) throws IOException {
        byte[] b = new byte[n];
        f.seek(at);
        f.readFully(b);
        return new String(b, StandardCharsets.UTF_8);
    }
}
