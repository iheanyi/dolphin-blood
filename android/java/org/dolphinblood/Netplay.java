package org.dolphinblood;

import android.app.AlertDialog;
import android.text.InputFilter;
import android.view.KeyEvent;
import android.view.View;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.EditText;
import android.widget.GridView;
import android.widget.LinearLayout;
import android.widget.ListView;
import java.util.ArrayList;

/** Draws netplay's pages, which the machine's thread makes, and tells it what the player does: see android/src/net.blood. */
class Netplay {
    private final GameActivity game;
    private AlertDialog dialog;
    private String number = "";
    private boolean typing;
    private EditText text;
    private AdapterView<?> list;
    private ArrayAdapter<String> rows;

    Netplay(GameActivity game) { this.game = game; }

    /** Shows a page, or closes the one there is. */
    void show(String page) {
        if (page.isEmpty()) {
            if (dialog != null) dialog.dismiss();
            dialog = null;
            return;
        }
        String[] all = page.split("\n", -1), p = all[0].split("\t", -1);
        boolean same = dialog != null && p[0].equals(number);
        if (!same) {
            // The next one is there before the last one goes, so that the game doesn't run in between.
            AlertDialog old = dialog;
            number = p[0];
            typing = !p[1].equals("0");
            open(p);
            if (old != null) old.dismiss();
        }
        dialog.setTitle(p[3]);
        if (typing) return;
        ArrayList<String> now = new ArrayList<>();
        for (int i = 1; i < all.length; i++) now.add(all[i]);
        rows.setNotifyOnChange(false);
        rows.clear();
        rows.addAll(now);
        rows.notifyDataSetChanged();
        if (!same) list.setSelection(Integer.parseInt(p[2]));
    }

    private void open(String[] p) {
        View all;
        rows = new ArrayAdapter<String>(game, android.R.layout.simple_list_item_1) {
            @Override public View getView(int i, View old, android.view.ViewGroup parent) {
                View v = super.getView(i, old, parent);
                // A key is narrow: without the list's margins "OK" fits.
                if (typing) { v.setPadding(0, 0, 0, 0); ((android.widget.TextView) v).setGravity(android.view.Gravity.CENTER); }
                return v;
            }
        };
        if (typing) {
            for (char k : p[5].toCharArray()) rows.add(k == ' ' ? "\u2423" : String.valueOf(k));
            rows.add("\u232b");
            rows.add("OK");
            text = new EditText(game);
            text.setSingleLine();
            text.setFilters(new InputFilter[] {new InputFilter.LengthFilter(Integer.parseInt(p[1]))});
            text.setText(p[4]);
            text.setSelection(text.length());
            text.setOnEditorActionListener((v, what, e) -> { done(); return true; });
            GridView keys = new GridView(game) {
                // All of its rows, since what is around it scrolls.
                @Override protected void onMeasure(int w, int h) { super.onMeasure(w, MeasureSpec.makeMeasureSpec(Integer.MAX_VALUE >> 2, MeasureSpec.AT_MOST)); }
            };
            keys.setNumColumns(12);
            keys.setAdapter(rows);
            keys.setSelector(Ui.mark(game));
            keys.setDrawSelectorOnTop(true);
            keys.setOnItemClickListener((l, v, i, id) -> {
                if (i == rows.getCount() - 1) done();
                else if (i == rows.getCount() - 2) { if (text.length() > 0) text.getText().delete(text.length() - 1, text.length()); }
                else text.append(String.valueOf(p[5].charAt(i)));
            });
            LinearLayout box = new LinearLayout(game);
            box.setOrientation(LinearLayout.VERTICAL);
            box.addView(text, new LinearLayout.LayoutParams(-1, -2));
            box.addView(keys, new LinearLayout.LayoutParams(-1, -2));
            android.widget.ScrollView roll = new android.widget.ScrollView(game);
            roll.addView(box);
            all = roll;
            list = keys;
        } else {
            ListView l = new ListView(game);
            l.setAdapter(rows);
            Ui.mark(l);
            String page = number;
            l.setOnItemClickListener((x, v, i, id) -> game.net("pick " + page + " " + i));
            all = list = l;
        }
        AlertDialog d = game.show(new AlertDialog.Builder(game).setTitle(p[3]).setView(all));
        d.setCanceledOnTouchOutside(false);
        // Going back is for the machine to answer, too: with another page, or none.
        d.setOnKeyListener((x, key, e) -> {
            if (key == KeyEvent.KEYCODE_BUTTON_A) return d.dispatchKeyEvent(Ui.center(e));
            boolean back = key == KeyEvent.KEYCODE_BUTTON_B || key == KeyEvent.KEYCODE_BACK, end = typing && key == KeyEvent.KEYCODE_BUTTON_START;
            if (!back && !end) return false;
            if (e.getAction() == KeyEvent.ACTION_UP) if (back) game.net("back " + number); else done();
            return true;
        });
        dialog = d;
        list.requestFocus();
    }
    private void done() { game.net("type " + number + " " + text.getText()); }
}
