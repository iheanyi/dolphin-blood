package org.dolphinblood;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.view.View;
import android.view.WindowInsets;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.TextView;
import java.util.ArrayList;

/** The games opened so far, most recent first. */
public class MainActivity extends Activity {
    private final ArrayList<String> names = new ArrayList<>(), uris = new ArrayList<>();
    private ArrayAdapter<String> list;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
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
        Button open = new Button(this);
        open.setText("Open a game");
        open.setOnClickListener(v -> startActivityForResult(
            new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), 1));
        box.addView(open);
        Button share = new Button(this);
        share.setText("Share the log of the last game");
        share.setOnClickListener(v -> Log.share(this));
        box.addView(share);
        TextView hint = new TextView(this);
        hint.setText("GameCube discs (ISO, GCM, CISO, GCZ, RVZ, WIA) and DOL programs. Hold a game to remove it from the list.");
        hint.setPadding(0, dp(8), 0, dp(8));
        box.addView(hint);
        ListView view = new ListView(this);
        list = new ArrayAdapter<>(this, android.R.layout.simple_list_item_1, names);
        view.setAdapter(list);
        view.setOnItemClickListener((p, v, i, id) -> play(i));
        view.setOnItemLongClickListener((p, v, i, id) -> {
            new AlertDialog.Builder(this).setMessage("Remove " + names.get(i) + " from the list? The file and its saves stay.")
                .setPositiveButton("Remove", (d, w) -> { names.remove(i); uris.remove(i); save(); })
                .setNegativeButton("Cancel", null).show();
            return true;
        });
        box.addView(view, new LinearLayout.LayoutParams(-1, 0, 1));
        setContentView(box);
        SharedPreferences s = getPreferences(0);
        for (int i = 0; i < s.getInt("count", 0); i++) {
            names.add(s.getString("name" + i, ""));
            uris.add(s.getString("uri" + i, ""));
        }
        list.notifyDataSetChanged();
    }

    private int dp(int n) { return Math.round(n * getResources().getDisplayMetrics().density); }

    private void save() {
        SharedPreferences.Editor e = getPreferences(0).edit().clear().putInt("count", names.size());
        for (int i = 0; i < names.size(); i++) e.putString("name" + i, names.get(i)).putString("uri" + i, uris.get(i));
        e.apply();
        list.notifyDataSetChanged();
    }

    private void play(int i) {
        String name = names.remove(i), uri = uris.remove(i);
        names.add(0, name);
        uris.add(0, uri);
        save();
        startActivity(new Intent(this, GameActivity.class).setData(Uri.parse(uri)).putExtra("name", name)
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        try {
            getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            // This provider only lends the file for now; it can be opened again later.
        }
        String name = uri.getLastPathSegment();
        try (Cursor c = getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst() && c.getString(0) != null) name = c.getString(0);
        }
        int at = uris.indexOf(uri.toString());
        if (at < 0) {
            names.add(0, name);
            uris.add(0, uri.toString());
            at = 0;
        }
        play(at);
    }
}
