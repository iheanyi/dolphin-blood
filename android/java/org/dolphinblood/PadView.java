package org.dolphinblood;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.MotionEvent;
import android.view.View;
import java.util.Locale;

/** A GameCube controller drawn over the picture, which the player can arrange. */
class PadView extends View {
    /** Kinds: a button, a stick that follows the thumb, the four-way pad, the menu. */
    private static final int BUTTON = 0, STICK = 1, CROSS = 2, MENU = 3;
    private static class Control {
        final int kind, bits; final String id, name; final float x0, y0, r0;
        float x, y, r;
        int pointer = -1; float dx, dy;
        /** Distances are in units of the screen's height, from the left edge or, if negative, the right. */
        Control(int kind, int bits, String id, String name, float x, float y, float r) {
            this.kind = kind; this.bits = bits; this.id = id; this.name = name; x0 = x; y0 = y; r0 = r;
        }
    }
    private final GameActivity game;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), edge = new Paint(Paint.ANTI_ALIAS_FLAG), label = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Control main = new Control(STICK, 0, "Stick", "", 0.24f, 0.56f, 0.14f), c = new Control(STICK, 0, "C", "C", -0.50f, 0.84f, 0.10f);
    private final Control l = new Control(BUTTON, 0x40, "L", "L", 0.14f, 0.12f, 0.075f), r = new Control(BUTTON, 0x20, "R", "R", -0.14f, 0.12f, 0.075f);
    private final Control[] all = {
        main, c, l, r, new Control(CROSS, 0, "Cross", "", 0.42f, 0.86f, 0.10f), new Control(BUTTON, 0x10, "Z", "Z", -0.33f, 0.12f, 0.06f),
        new Control(BUTTON, 0x100, "A", "A", -0.24f, 0.56f, 0.10f), new Control(BUTTON, 0x200, "B", "B", -0.42f, 0.66f, 0.065f),
        new Control(BUTTON, 0x400, "X", "X", -0.08f, 0.54f, 0.055f), new Control(BUTTON, 0x800, "Y", "Y", -0.25f, 0.37f, 0.055f),
        new Control(BUTTON, 0x1000, "Start", "START", -0.18f, 0.86f, 0.06f), new Control(MENU, 0, "Menu", "MENU", 0.33f, 0.12f, 0.06f),
        new Control(BUTTON, 0, "Mic", "MIC", 0.50f, 0.12f, 0.06f),
    };
    private final Control mic = all[all.length - 1];
    /** Those that are there: the last only with a microphone. */
    private Control[] shown = all;
    /** 60 is how they were always drawn. */
    private int opacity = 60;
    /** Out of the way while a gamepad is used, until the screen is touched. */
    private boolean quiet;

    /** While they are arranged: the one last touched, and what the buttons in the middle do. */
    private boolean editing;
    private Control chosen;
    private Runnable done;
    private static final String[] TOOLS = {"SMALLER", "BIGGER", "AS AT FIRST", "DONE"};

    PadView(GameActivity g) {
        super(g);
        game = g;
        edge.setStyle(Paint.Style.STROKE);
        label.setTextAlign(Paint.Align.CENTER);
        place("");
    }
    private float cx(Control k) { return k.x < 0 ? getWidth() + k.x * getHeight() : k.x * getHeight(); }

    /** `text` has a name and three numbers for each that isn't where it was at first. */
    void set(String text, String visible) {
        place(text);
        try {
            opacity = Integer.parseInt(visible);
        } catch (NumberFormatException e) {
            opacity = 60;
        }
        invalidate();
    }
    private void place(String text) {
        for (Control k : all) { k.x = k.x0; k.y = k.y0; k.r = k.r0; }
        for (String one : text.split(",")) {
            String[] p = one.trim().split(" +");
            if (p.length == 4) for (Control k : all) if (k.id.equals(p[0])) try {
                float x = Float.parseFloat(p[1]), y = Float.parseFloat(p[2]), r = Float.parseFloat(p[3]);
                if (Math.abs(x) <= 3 && y >= 0 && y <= 1 && r >= 0.02f && r <= 0.4f) { k.x = x; k.y = y; k.r = r; }
            } catch (NumberFormatException e) {
                // It stays where it was at first.
            }
        }
    }
    private String places() {
        StringBuilder out = new StringBuilder();
        for (Control k : all) {
            if (k.x == k.x0 && k.y == k.y0 && k.r == k.r0) continue;
            out.append(out.length() == 0 ? "" : ", ").append(String.format(Locale.ROOT, "%s %.3f %.3f %.3f", k.id, k.x, k.y, k.r));
        }
        return out.toString();
    }

    void microphone(boolean there) { shown = there ? all : java.util.Arrays.copyOf(all, all.length - 1); }
    /** Whether the button of the microphone is held. */
    boolean speaks() { return mic.pointer >= 0; }
    boolean quiet() { return quiet; }
    /** Lets go of everything, and hides until the next touch if `away`. */
    void rest(boolean away) {
        for (Control k : shown) { k.pointer = -1; k.dx = k.dy = 0; }
        if (away != quiet) invalidate();
        quiet = away;
    }

    // ---- Arranging them ----

    void edit(Runnable done) {
        rest(false);
        editing = true;
        chosen = null;
        this.done = done;
        invalidate();
    }
    boolean editing() { return editing; }
    /** What to keep, or null for how they were at first. */
    String edited() {
        editing = false;
        chosen = null;
        invalidate();
        String s = places();
        return s.isEmpty() ? null : s;
    }
    private float toolX(int i) { return getWidth() / 2f + (i - 1.5f) * getHeight() * 0.27f; }
    private boolean arrange(MotionEvent e) {
        float u = getHeight(), x = e.getX(), y = e.getY();
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN) {
            if (Math.abs(y - u * 0.26f) < u * 0.05f) for (int i = 0; i < TOOLS.length; i++) {
                if (Math.abs(x - toolX(i)) > u * 0.13f) continue;
                for (Control k : shown) if (i < 2 && (chosen == null || chosen == k)) k.r = Math.max(0.03f, Math.min(0.3f, k.r * (i == 0 ? 1 / 1.1f : 1.1f)));
                if (i == 2) place("");
                if (i == 3) done.run();
                invalidate();
                return true;
            }
            chosen = null;
            float near = 1.2f;
            for (Control k : shown) {
                float d = (float) Math.hypot(x - cx(k), y - k.y * u) / (k.r * u);
                if (d < near) { near = d; chosen = k; }
            }
            if (chosen != null) { chosen.dx = x - cx(chosen); chosen.dy = y - chosen.y * u; }
        } else if (chosen != null && e.getActionMasked() == MotionEvent.ACTION_MOVE) {
            float to = Math.max(0.02f * u, Math.min(getWidth() - 0.02f * u, x - chosen.dx));
            // From the nearer edge, so that it stays under the thumb on a wider screen.
            chosen.x = to > getWidth() / 2f ? (to - getWidth()) / u : to / u;
            chosen.y = Math.max(0.02f, Math.min(0.98f, (y - chosen.dy) / u));
        } else if (chosen != null && e.getActionMasked() != MotionEvent.ACTION_POINTER_DOWN) chosen.dx = chosen.dy = 0;
        invalidate();
        return true;
    }

    // ---- Drawing and touching ----

    private int seen(int color) { return Math.min(255, (color >>> 24) * (editing ? Math.max(60, opacity) : opacity) / 60) << 24 | color & 0xFFFFFF; }
    @Override protected void onDraw(Canvas g) {
        if (quiet) return;
        float u = getHeight();
        // Dark around everything white, for bright pictures.
        label.setShadowLayer(u * 0.006f, 0, 0, seen(0xFF000000));
        label.setColor(seen(0xD0FFFFFF));
        for (Control k : shown) {
            float x = cx(k), y = k.y * u, r = k.r * u;
            boolean lit = editing ? k == chosen : k.pointer >= 0;
            float dx = editing ? 0 : k.dx, dy = editing ? 0 : k.dy;
            fill.setColor(seen(lit ? 0x70FFFFFF : 0x30808080));
            Path shape = new Path();
            if (k.kind == CROSS) {
                Path bar = new Path();
                bar.addRoundRect(x - r / 3, y - r, x + r / 3, y + r, r / 8, r / 8, Path.Direction.CW);
                shape.addRoundRect(x - r, y - r / 3, x + r, y + r / 3, r / 8, r / 8, Path.Direction.CW);
                shape.op(bar, Path.Op.UNION);
            } else shape.addCircle(x, y, r, Path.Direction.CW);
            edge.setStrokeWidth(u * 0.010f); edge.setColor(seen(0x60000000)); g.drawPath(shape, edge);
            edge.setStrokeWidth(u * 0.004f); edge.setColor(seen(0x90FFFFFF)); g.drawPath(shape, edge);
            if (k.kind == CROSS) { g.drawPath(shape, fill); continue; }
            if (k.kind == STICK) g.drawCircle(x + dx * r, y + dy * r, r * 0.55f, fill); else g.drawCircle(x, y, r, fill);
            label.setTextSize(k.name.length() > 1 ? r * 0.55f : r * 0.9f);
            g.drawText(k.name, x + (k.kind == STICK ? dx * r : 0), y + (k.kind == STICK ? dy * r : 0) + label.getTextSize() * 0.36f, label);
        }
        if (!editing) return;
        label.setTextSize(u * 0.032f);
        fill.setColor(0xC0303030);
        for (int i = 0; i < TOOLS.length; i++) {
            float x = toolX(i);
            g.drawRoundRect(x - u * 0.125f, u * 0.21f, x + u * 0.125f, u * 0.31f, u * 0.02f, u * 0.02f, fill);
            g.drawText(TOOLS[i], x, u * 0.272f, label);
        }
        g.drawText("Drag them. The size is for the one touched last, or for all.", getWidth() / 2f, u * 0.38f, label);
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if (editing) return arrange(e);
        if (quiet) {
            rest(false);
            return true;
        }
        int act = e.getActionMasked(), i = e.getActionIndex();
        boolean menu = false;
        if (act == MotionEvent.ACTION_DOWN || act == MotionEvent.ACTION_POINTER_DOWN) {
            Control best = null;
            float near = 1.35f;
            for (Control k : shown) {
                float d = (float) Math.hypot(e.getX(i) - cx(k), e.getY(i) - k.y * getHeight()) / (k.r * getHeight());
                if (k.pointer < 0 && d < near) { near = d; best = k; }
            }
            if (best != null && best.kind == MENU) menu = true; else if (best != null) best.pointer = e.getPointerId(i);
        }
        for (Control k : shown) {
            if (k.pointer < 0) continue;
            int p = e.findPointerIndex(k.pointer);
            boolean up = act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL || act == MotionEvent.ACTION_POINTER_UP && p == i;
            if (p < 0 || up) { k.pointer = -1; k.dx = k.dy = 0; continue; }
            float dx = (e.getX(p) - cx(k)) / (k.r * getHeight()), dy = (e.getY(p) - k.y * getHeight()) / (k.r * getHeight());
            float n = Math.max(1, (float) Math.hypot(dx, dy));
            k.dx = dx / n;
            k.dy = dy / n;
        }
        game.step();
        invalidate();
        if (menu) game.menu();
        return true;
    }

    private static int stick(float v) { return 128 + Math.round(Math.max(-1, Math.min(1, v)) * 100); }
    /** Of two places of a stick the one that is further out. */
    private static int further(int a, int b) { return Math.abs((a & 255) - 128) >= Math.abs((b & 255) - 128) ? a & 255 : b & 255; }
    /** Adds what is touched to what a gamepad says, as two numbers. */
    int[] add(int hi, int lo) {
        int b = 0;
        for (Control k : shown) {
            if (k.pointer < 0) continue;
            b |= k.bits;
            if (k.kind == CROSS) b |= (k.dx < -0.4f ? 1 : 0) | (k.dx > 0.4f ? 2 : 0) | (k.dy > 0.4f ? 4 : 0) | (k.dy < -0.4f ? 8 : 0);
        }
        return new int[] {
            hi & 0xFFFF0000 | b << 16 | further(hi >> 8, stick(main.dx)) << 8 | further(hi, stick(-main.dy)),
            further(lo >> 24, stick(c.dx)) << 24 | further(lo >> 16, stick(-c.dy)) << 16
                | Math.max(lo >> 8 & 255, l.pointer >= 0 ? 255 : 0) << 8 | Math.max(lo & 255, r.pointer >= 0 ? 255 : 0)};
    }
}
