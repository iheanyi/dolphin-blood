package org.dolphinblood;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.SharedPreferences;
import android.widget.EditText;
import android.widget.Toast;
import java.io.File;
import java.util.ArrayList;
import java.util.function.IntConsumer;

/** The screens for settings and controls, for all games or for the one being played. What they offer comes from the library. */
class Settings {
    /** The screen they are shown over. */
    interface Host {
        AlertDialog show(AlertDialog.Builder b);
        /** Shows a dialog that isn't one of those. */
        void show(Press p);
        /** Files were written that the game has read. */
        void changed();
        /** Lets the player move the touch controls, if they are there. */
        void layout();
    }
    private final Activity a;
    private final Host host;
    /** The game's code, or "". */
    private final String game;
    private boolean own;

    Settings(Activity a, Host host, String game) { this.a = a; this.host = host; this.game = game; }

    /** Takes over what versions up to 0.4 kept elsewhere. */
    static void migrate(Context c) {
        SharedPreferences p = c.getSharedPreferences("GameActivity", 0);
        String[] old = {"graphics", "language", "component", "interpretedSound", "touch"};
        SharedPreferences.Editor e = p.edit();
        boolean some = false;
        new File(Core.folder(c)).mkdirs();
        for (String k : old) {
            if (!p.contains(k)) continue;
            some = true;
            if (k.equals("graphics")) {
                // OpenGL at 1x to 4x, 2x exact, none; Vulkan at 1x to 3x, 1x and 2x exact.
                int g = Math.max(0, Math.min(10, p.getInt(k, 7)));
                Core.set(c, "", "App.Renderer", g == 4 || g > 8 ? "exact" : g == 5 ? "software" : "fast", false);
                Core.set(c, "", "Core.GFXBackend", g < 5 ? "OGL" : "Vulkan", false);
                Core.set(c, "", "Video_Settings.InternalResolution", "" + new int[] {1, 2, 3, 4, 2, 1, 1, 2, 3, 1, 2}[g], false);
            }
            if (k.equals("language")) Core.set(c, "", "Core.SelectedLanguage", "" + p.getInt(k, 0), false);
            if (k.equals("component")) Core.set(c, "", "Display.ProgressiveScan", p.getBoolean(k, false) ? "True" : "False", false);
            if (k.equals("interpretedSound")) Core.set(c, "", "Core.DSPHLE", p.getBoolean(k, false) ? "False" : "True", false);
            if (k.equals("touch")) Core.set(c, "", "App.TouchControls", p.getBoolean(k, true) ? "True" : "False", false);
            e.remove(k);
        }
        if (some) e.apply();
    }

    private void say(String text) { Toast.makeText(a, text, Toast.LENGTH_LONG).show(); }
    /** Lets the player choose, starting at `at`; `back` shows the screen before this one, or is null. */
    private void choose(String title, ArrayList<String> items, int at, IntConsumer pick, Runnable back) {
        AlertDialog d = host.show(new AlertDialog.Builder(a).setTitle(title).setItems(items.toArray(new String[0]), (x, i) -> pick.accept(i))
            .setOnCancelListener(x -> { if (back != null) back.run(); }));
        if (d.getListView() != null) d.getListView().setSelection(at);
    }
    private void wrote(boolean ok) {
        if (!ok) say("The file could not be written.");
        host.changed();
    }

    // ---- Settings ----

    void open(Runnable back) {
        ArrayList<String> pages = new ArrayList<>();
        for (String[] s : Core.settings(a, game)) if (!s[3].equals("1") && !pages.contains(s[0])) pages.add(s[0]);
        ArrayList<String> items = new ArrayList<>(pages);
        items.add(0, "Controls and hotkeys");
        items.add(1, "Devices");
        choose("Settings", items, 0, i -> { if (i == 0) controls(() -> open(back)); else if (i == 1) devices(0, () -> open(back)); else page(items.get(i), 0, () -> open(back)); }, back);
    }
    private void page(String page, int at, Runnable back) {
        ArrayList<String[]> rows = new ArrayList<>();
        ArrayList<String> items = new ArrayList<>();
        int first = game.isEmpty() ? 0 : 1;
        if (first == 1) items.add(own ? "For this game only" : "For all games");
        for (String[] s : Core.settings(a, game)) {
            if (!s[0].equals(page) || s[3].equals("1")) continue;
            if (s[2].equals("2")) {
                if (game.isEmpty()) continue;
                items.add(s[4]);
            } else items.add(s[4] + (s[2].equals("1") ? "*: " : ": ") + s[7] + (s[8].equals("1") ? " (this game)" : ""));
            rows.add(s);
        }
        choose(page + " (* from the next start of a game)", items, at, i -> {
            if (i < first) {
                own = !own;
                page(page, i, back);
                return;
            }
            String[] s = rows.get(i - first);
            if (s[2].equals("2")) host.layout(); else value(s, () -> page(page, i, back));
        }, back);
    }
    private void value(String[] s, Runnable back) {
        int n = (s.length - 9) / 2, now = -1;
        String[] names = new String[n + (own ? 1 : 0)];
        for (int i = 0; i < n; i++) {
            names[i] = s[10 + i * 2];
            if (s[9 + i * 2].equals(s[6])) now = i;
        }
        if (own) names[n] = "As for all games";
        host.show(new AlertDialog.Builder(a).setTitle(s[5].isEmpty() ? s[4] : s[4] + ". " + s[5]).setSingleChoiceItems(names, now, (d, i) -> {
            wrote(Core.set(a, game, s[1], i == n ? null : s[9 + i * 2], own));
            d.dismiss();
            back.run();
        }).setOnCancelListener(d -> back.run()));
    }

    // ---- Devices ----

    private void devices(int at, Runnable back) {
        String[][] all = Core.devices(a);
        ArrayList<String> items = new ArrayList<>();
        for (String[] d : all) items.add(d[1] + ": " + d[4]);
        choose("Devices, for all games, from the next start of a game", items, at, i -> {
            String[] d = all[i];
            int n = (d.length - 5) / 2, now = d[3].isEmpty() ? 0 : -1;
            String[] names = new String[n];
            for (int k = 0; k < n; k++) {
                names[k] = d[6 + k * 2];
                if (d[5 + k * 2].equals(d[3])) now = k;
            }
            Runnable again = () -> devices(i, back);
            host.show(new AlertDialog.Builder(a).setTitle(d[2].isEmpty() ? d[1] : d[1] + ". " + d[2]).setSingleChoiceItems(names, now, (x, k) -> {
                if (!Core.setDevice(a, d[0], d[5 + k * 2])) say("The file could not be written.");
                x.dismiss();
                again.run();
            }).setOnCancelListener(x -> again.run()));
        }, back);
    }

    // ---- Controls ----

    private static final int KEYS = 4;
    void controls(Runnable back) {
        ArrayList<String> items = new ArrayList<>();
        for (int p = 0; p < 4; p++) items.add("Port " + (p + 1) + ": " + pad(p));
        items.add("Hotkeys");
        choose("Controls and hotkeys", items, 0, i -> port(i, 0, () -> controls(back)), back);
    }
    private String pad(int p) {
        String s = Core.wanted(a, p);
        return s.isEmpty() ? "any gamepad that is free" : s.equals("None") ? "nothing" : s.substring(s.indexOf('/', s.indexOf('/') + 1) + 1);
    }

    private void port(int p, int at, Runnable back) {
        String profile = p < KEYS ? Core.profileOf(a, game, p) : "";
        ArrayList<String> items = new ArrayList<>();
        items.add("Back to how it was at first");
        if (p < KEYS) {
            items.add("Gamepad: " + pad(p));
            items.add("Measure the stick");
            items.add("Measure the C stick");
            items.add("Profiles");
            items.add("In this game: " + (profile.isEmpty() ? "as in all games" : "profile " + profile));
        }
        int first = items.size();
        String[][] rows = Core.controls(a, game, p);
        for (String[] r : rows) items.add(r[2] + ": " + r[3]);
        String title = p == KEYS ? "Hotkeys" : "Port " + (p + 1) + (profile.isEmpty() ? "" : ", profile " + profile);
        choose(title, items, at, i -> {
            Runnable again = () -> port(p, i, back);
            if (i >= first) {
                if (rows[i - first][0].equals("1")) number(p, rows[i - first], again); else button(p, rows[i - first], again);
            } else if (i == 0) {
                host.show(new AlertDialog.Builder(a).setMessage("Forget all changes to these controls?").setPositiveButton("Forget them", (d, w) -> { wrote(Core.unbind(a, game, p)); again.run(); })
                    .setNegativeButton("Back", (d, w) -> again.run()).setOnCancelListener(d -> again.run()));
            } else if (i == 1) gamepad(p, again);
            else if (i == 2 || i == 3) measure(p, i - 2, again);
            else if (i == 4) profiles(p, again);
            else if (game.isEmpty()) { say("Open this from a game's own menu."); again.run(); }
            else use(p, again);
        }, back);
    }

    private void button(int p, String[] r, Runnable back) {
        ArrayList<String> items = new ArrayList<>();
        items.add("Press what to use");
        items.add("Press something to use as well");
        items.add("Nothing");
        choose(r[2] + ": " + r[3], items, 0, i -> {
            if (i == 2) {
                wrote(Core.bind(a, game, p, r[1], ""));
                back.run();
                return;
            }
            Press d = Press.button(a, r[2], p == KEYS, got -> {
                String old = Core.bound(a, game, p, r[1]);
                wrote(Core.bind(a, game, p, r[1], i == 1 && !old.isEmpty() ? old + " | " + got : got));
                back.run();
            });
            d.setOnCancelListener(x -> back.run());
            host.show(d);
        }, back);
    }
    private void number(int p, String[] r, Runnable back) {
        int low = Integer.parseInt(r[4]), high = Integer.parseInt(r[5]);
        ArrayList<String> items = new ArrayList<>();
        for (int v = low; v <= high; v++) items.add("" + v);
        choose(r[2] + ": " + r[3], items, Math.max(0, (int) Float.parseFloat(r[3]) - low), i -> {
            wrote(Core.bind(a, game, p, r[1], "" + (low + i)));
            back.run();
        }, back);
    }
    private void measure(int p, int stick, Runnable back) {
        Press d = Press.measure(a, stick == 0 ? "The stick" : "The C stick", stick, got -> {
            String name = stick == 0 ? "Main Stick/" : "C-Stick/";
            wrote(Core.bind(a, game, p, name + "Center", got[0]) && Core.bind(a, game, p, name + "Calibration", got[1]));
            say("Measured.");
            back.run();
        });
        d.setOnCancelListener(x -> back.run());
        host.show(d);
    }
    private void gamepad(int p, Runnable back) {
        ArrayList<String> names = Inputs.all(), items = new ArrayList<>(names);
        items.add(0, "Any that is free");
        items.add(1, "Nothing");
        choose("Gamepad for port " + (p + 1), items, 0, i -> {
            wrote(Core.want(a, p, i == 0 ? "" : i == 1 ? "None" : Core.device(a, names, i - 2)));
            back.run();
        }, back);
    }

    private ArrayList<String> files() {
        ArrayList<String> out = new ArrayList<>();
        String[] all = new File(Core.folder(a), "profiles").list();
        if (all != null) for (String f : all) if (f.endsWith(".ini")) out.add(f.substring(0, f.length() - 4));
        java.util.Collections.sort(out);
        return out;
    }
    private void profiles(int p, Runnable back) {
        ArrayList<String> have = files(), items = new ArrayList<>();
        items.add("Save these controls as a profile");
        for (String n : have) items.add("Load " + n);
        choose("Profiles", items, 0, i -> {
            if (i > 0) {
                wrote(Core.profile(a, game, p, Core.LOAD, have.get(i - 1)));
                back.run();
                return;
            }
            // With a name to start with, for those who can't type.
            EditText name = new EditText(a);
            int n = 1;
            while (have.contains("Profile " + n)) n++;
            name.setText("Profile " + n);
            name.setSingleLine();
            host.show(new AlertDialog.Builder(a).setTitle("Name of the profile").setView(name).setPositiveButton("Save", (d, w) -> {
                if (!Core.profile(a, game, p, Core.SAVE, name.getText().toString().trim())) say("It could not be saved under this name.");
                back.run();
            }).setNegativeButton("Back", (d, w) -> back.run()).setOnCancelListener(d -> back.run()));
        }, back);
    }
    private void use(int p, Runnable back) {
        ArrayList<String> have = files(), items = new ArrayList<>();
        items.add("As in all games");
        for (String n : have) items.add("Profile " + n);
        choose("Controls of port " + (p + 1) + " in this game", items, 0, i -> {
            wrote(Core.profile(a, game, p, Core.USE, i == 0 ? "" : have.get(i - 1)));
            back.run();
        }, back);
    }
}
