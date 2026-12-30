package org.dolphinblood;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.TextView;
import android.widget.Toast;
import java.io.IOException;
import java.io.OutputStream;
import java.util.ArrayList;

/** The games opened so far, most recent first. */
public class MainActivity extends Activity {
    /** `title` and `game` (a disc's code and, last, its number) are "" for what isn't a disc and null until looked at. */
    private static class Game {
        String name, uri, title, game;
        Game(String name, String uri) { this.name = name; this.uri = uri; }
    }
    private static final int OPEN = 1, IMPORT = 2, EXPORT = 100;
    private final ArrayList<Game> games = new ArrayList<>();
    private ArrayAdapter<Game> list;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        Settings.migrate(this);
        int gap = dp(16);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setOnApplyWindowInsetsListener((v, in) -> {
            android.graphics.Insets s = android.os.Build.VERSION.SDK_INT >= 30
                ? in.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout())
                : android.graphics.Insets.of(in.getSystemWindowInsetLeft(), in.getSystemWindowInsetTop(), in.getSystemWindowInsetRight(), in.getSystemWindowInsetBottom());
            v.setPadding(gap + s.left, gap + s.top, gap + s.right, s.bottom);
            return in;
        });
        LinearLayout row = new LinearLayout(this);
        button(row, "Open a game", () -> startActivityForResult(pick(), OPEN));
        button(row, "Netplay", this::netplay);
        button(row, "Saves", this::saves);
        button(row, "Settings", () -> settings(""));
        button(row, "Share the log", () -> Log.share(this));
        box.addView(row);
        TextView hint = new TextView(this);
        hint.setText("GameCube discs (ISO, GCM, CISO, GCZ, RVZ, WIA) and DOL programs. Hold a game for its own settings or to remove it from the list.");
        hint.setPadding(0, dp(8), 0, dp(8));
        box.addView(hint);
        ListView view = new ListView(this);
        list = new ArrayAdapter<Game>(this, android.R.layout.simple_list_item_2, android.R.id.text1, games) {
            @Override public View getView(int i, View old, ViewGroup parent) {
                View v = super.getView(i, old, parent);
                Game g = games.get(i);
                boolean known = g.title != null && !g.title.isEmpty();
                char disc = known ? g.game.charAt(6) : '0';
                ((TextView) v.findViewById(android.R.id.text1)).setText(!known ? g.name : disc == '0' ? g.title : g.title + ", disc " + (char) (disc + 1));
                TextView file = v.findViewById(android.R.id.text2);
                file.setText(g.name);
                file.setVisibility(known ? View.VISIBLE : View.GONE);
                return v;
            }
        };
        view.setAdapter(list);
        Ui.mark(view);
        view.setOnItemClickListener((p, v, i, id) -> play(games.get(i)));
        view.setOnItemLongClickListener((p, v, i, id) -> {
            Game g = games.get(i);
            Ui.show(new AlertDialog.Builder(this).setTitle(g.name).setItems(new String[] {"Settings and controls for this game", "Netplay", "Remove it from the list"}, (d, k) -> {
                if (k == 2) remove(g); else if (k == 1) play(g, true); else if (g.game == null || g.game.isEmpty()) say("Only discs have settings of their own."); else settings(g.game.substring(0, 6));
            }));
            return true;
        });
        box.addView(view, new LinearLayout.LayoutParams(-1, 0, 1));
        setContentView(box);
        SharedPreferences s = getPreferences(0);
        for (int i = 0; i < s.getInt("count", 0); i++) {
            Game g = new Game(s.getString("name" + i, ""), s.getString("uri" + i, ""));
            g.title = s.getString("title" + i, null);
            g.game = s.getString("game" + i, null);
            games.add(g);
        }
        list.notifyDataSetChanged();
        if (!games.isEmpty()) view.requestFocus();
        ArrayList<Game> unknown = new ArrayList<>();
        for (Game g : games) if (g.game == null) unknown.add(g);
        if (!unknown.isEmpty()) apart(() -> { for (Game g : unknown) look(g, null); });
    }

    private void remove(Game g) {
        Ui.show(new AlertDialog.Builder(this).setMessage("Remove " + g.name + " from the list? The file and its saves stay.")
            .setPositiveButton("Remove", (d, w) -> { games.remove(g); save(); })
            .setNegativeButton("Cancel", null));
    }
    private void settings(String game) {
        new Settings(this, new Settings.Host() {
            @Override public AlertDialog show(AlertDialog.Builder b) { return Ui.show(b); }
            @Override public void show(Press p) { p.show(); }
            @Override public void changed() {}
            @Override public void layout() { say("Do this from the menu of a running game, where they are shown."); }
        }, game).open(null);
    }

    private void button(LinearLayout row, String text, Runnable act) {
        Button v = new Button(this);
        v.setText(text);
        v.setOnClickListener(x -> act.run());
        Ui.mark(v);
        row.addView(v, new LinearLayout.LayoutParams(0, -2, 1));
    }
    private static Intent pick() { return new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"); }
    private int dp(int n) { return Math.round(n * getResources().getDisplayMetrics().density); }
    private void say(String text) { Toast.makeText(this, text, Toast.LENGTH_LONG).show(); }

    @Override public boolean dispatchKeyEvent(KeyEvent e) { return super.dispatchKeyEvent(e.getKeyCode() == KeyEvent.KEYCODE_BUTTON_A ? Ui.center(e) : e); }

    private void save() {
        SharedPreferences.Editor e = getPreferences(0).edit().clear().putInt("count", games.size());
        for (int i = 0; i < games.size(); i++) {
            Game g = games.get(i);
            e.putString("name" + i, g.name).putString("uri" + i, g.uri);
            // What wasn't a disc may only have been out of reach, so it is looked at again next time.
            if (g.game != null && !g.game.isEmpty()) e.putString("title" + i, g.title).putString("game" + i, g.game);
        }
        e.apply();
        list.notifyDataSetChanged();
    }

    /** On a thread of its own, with as large a stack as the machine's. */
    private static void apart(Runnable r) { new Thread(null, r, "look", 8 << 20).start(); }
    /** Finds out which game a file is, which takes a while if the file is far away, then does `next`. */
    private void look(Game g, Runnable next) {
        Core.Disc found = null;
        try (ParcelFileDescriptor f = getContentResolver().openFileDescriptor(Uri.parse(g.uri), "r")) {
            if (f != null) found = Core.disc(f.getFd());
        } catch (IOException | RuntimeException e) {
            // Playing it will say so.
        }
        Core.Disc d = found;
        runOnUiThread(() -> {
            if (isDestroyed()) return;
            g.title = d == null ? "" : d.title;
            g.game = d == null ? "" : d.game + d.number;
            save();
            if (next != null) next.run();
        });
    }

    /** Asks which game to play with others. */
    private void netplay() {
        if (games.isEmpty()) {
            say("Open a game first. The others need the same one.");
            return;
        }
        String[] names = new String[games.size()];
        for (int i = 0; i < names.length; i++) names[i] = games.get(i).title == null || games.get(i).title.isEmpty() ? games.get(i).name : games.get(i).title;
        Ui.show(new AlertDialog.Builder(this).setTitle("Play which game with others?").setItems(names, (d, i) -> play(games.get(i), true)));
    }
    private void play(Game g) { play(g, false); }
    private void play(Game g, boolean netplay) {
        if (g.game == null) {
            apart(() -> look(g, () -> play(g, netplay)));
            return;
        }
        games.remove(g);
        games.add(0, g);
        save();
        // The game's discs, for when it asks for another.
        ArrayList<String> discs = new ArrayList<>();
        for (Game o : games) {
            if (g.game.isEmpty() || o.game == null || o.game.isEmpty() || !o.game.startsWith(g.game.substring(0, 6))) continue;
            discs.add(o.game.substring(6) + o.uri);
        }
        startActivity(new Intent(this, GameActivity.class).setData(Uri.parse(g.uri)).putExtra("name", g.name).putExtra("netplay", netplay)
            .putExtra("game", g.game.isEmpty() ? "" : g.game.substring(0, 6)).putStringArrayListExtra("discs", discs)
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
    }

    // ---- Saves ----

    /** A running game knows what is on its memory card, so nothing may change there behind its back. */
    private boolean busy() {
        for (ActivityManager.RunningAppProcessInfo p : ((ActivityManager) getSystemService(ACTIVITY_SERVICE)).getRunningAppProcesses()) {
            if (!p.processName.endsWith(":game")) continue;
            say("Close the running game first.");
            return true;
        }
        return false;
    }

    private void saves() {
        if (busy()) return;
        String[] all = Core.saves(this), items = new String[all.length + 1];
        items[0] = "Import a .gci file";
        for (int i = 0; i < all.length; i++) {
            String[] p = all[i].split("\t", 3);
            items[i + 1] = "Export " + title(p[0]) + ": " + p[2] + " (" + p[1] + (p[1].equals("1") ? " block)" : " blocks)");
        }
        Ui.show(new AlertDialog.Builder(this).setTitle("Saves on the memory cards").setItems(items, (d, i) -> {
            if (i == 0) {
                startActivityForResult(pick(), IMPORT);
                return;
            }
            String[] p = all[i - 1].split("\t", 3);
            startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("application/octet-stream")
                .putExtra(Intent.EXTRA_TITLE, (p[0] + "-" + p[2]).replaceAll("[/:\\p{Cntrl}]", "_") + ".gci"), EXPORT + i - 1);
        }));
    }
    /** The title of a game in the list, or its code. */
    private String title(String game) {
        for (Game g : games) if (g.game != null && g.game.startsWith(game) && !g.title.isEmpty()) return g.title;
        return game;
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        if (request == OPEN) {
            open(uri);
            return;
        }
        if (busy()) return;
        try {
            if (request == IMPORT) {
                String wrong = Core.addSave(this, Ui.read(this, uri));
                say(wrong == null ? "Save added" : wrong);
                return;
            }
            byte[] b = Core.save(this, request - EXPORT);
            if (b == null) throw new IOException("damaged");
            try (OutputStream out = getContentResolver().openOutputStream(uri)) { out.write(b); }
            say("Save written");
        } catch (IOException | RuntimeException e) {
            say(request == IMPORT ? "This file can't be read." : "The save could not be written.");
        }
    }

    private void open(Uri uri) {
        try {
            getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            // This provider only lends the file for now; it can be opened again later.
        }
        Game g = null;
        for (Game o : games) if (o.uri.equals(uri.toString())) g = o;
        if (g == null) games.add(0, g = new Game(Ui.name(this, uri), uri.toString()));
        play(g);
    }
}
