package org.dolphinblood;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.View;

/** A GameCube controller drawn over the picture. */
class PadView extends View {
    /** Kinds: a button, a stick that follows the thumb, the four-way pad, the menu. */
    private static final int BUTTON = 0, STICK = 1, CROSS = 2, MENU = 3;
    private static class Control {
        final int kind, bits; final String name; final float x, y, r;
        int pointer = -1; float dx, dy;
        /** Distances are in units of the screen's height, from the left edge or, if negative, the right. */
        Control(int kind, int bits, String name, float x, float y, float r) { this.kind = kind; this.bits = bits; this.name = name; this.x = x; this.y = y; this.r = r; }
    }
    private final GameActivity game;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), edge = new Paint(Paint.ANTI_ALIAS_FLAG), label = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Control main = new Control(STICK, 0, "", 0.24f, 0.56f, 0.14f), c = new Control(STICK, 0, "C", -0.50f, 0.84f, 0.10f);
    private final Control l = new Control(BUTTON, 0x40, "L", 0.14f, 0.12f, 0.075f), r = new Control(BUTTON, 0x20, "R", -0.14f, 0.12f, 0.075f);
    private final Control[] all = {
        main, c, l, r, new Control(CROSS, 0, "", 0.42f, 0.86f, 0.10f), new Control(BUTTON, 0x10, "Z", -0.33f, 0.12f, 0.06f),
        new Control(BUTTON, 0x100, "A", -0.24f, 0.56f, 0.10f), new Control(BUTTON, 0x200, "B", -0.42f, 0.66f, 0.065f),
        new Control(BUTTON, 0x400, "X", -0.08f, 0.54f, 0.055f), new Control(BUTTON, 0x800, "Y", -0.25f, 0.37f, 0.055f),
        new Control(BUTTON, 0x1000, "START", -0.18f, 0.86f, 0.06f), new Control(MENU, 0, "MENU", 0.33f, 0.12f, 0.06f),
    };

    PadView(GameActivity g) {
        super(g);
        game = g;
        edge.setStyle(Paint.Style.STROKE);
        edge.setColor(0x90FFFFFF);
        label.setColor(0xD0FFFFFF);
        label.setTextAlign(Paint.Align.CENTER);
    }
    private float cx(Control k) { return k.x < 0 ? getWidth() + k.x * getHeight() : k.x * getHeight(); }

    @Override protected void onDraw(Canvas g) {
        float u = getHeight();
        edge.setStrokeWidth(u * 0.004f);
        for (Control k : all) {
            float x = cx(k), y = k.y * u, r = k.r * u;
            fill.setColor(k.pointer >= 0 ? 0x70FFFFFF : 0x30808080);
            if (k.kind == CROSS) {
                g.drawRoundRect(x - r, y - r / 3, x + r, y + r / 3, r / 8, r / 8, fill);
                g.drawRoundRect(x - r / 3, y - r, x + r / 3, y + r, r / 8, r / 8, fill);
                continue;
            }
            g.drawCircle(x, y, r, edge);
            if (k.kind == STICK) g.drawCircle(x + k.dx * r, y + k.dy * r, r * 0.55f, fill); else g.drawCircle(x, y, r, fill);
            label.setTextSize(k.name.length() > 1 ? r * 0.55f : r * 0.9f);
            g.drawText(k.name, x + (k.kind == STICK ? k.dx * r : 0), y + (k.kind == STICK ? k.dy * r : 0) + label.getTextSize() * 0.36f, label);
        }
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int act = e.getActionMasked(), i = e.getActionIndex();
        if (act == MotionEvent.ACTION_DOWN || act == MotionEvent.ACTION_POINTER_DOWN) {
            Control best = null;
            float near = 1.35f;
            for (Control k : all) {
                float d = (float) Math.hypot(e.getX(i) - cx(k), e.getY(i) - k.y * getHeight()) / (k.r * getHeight());
                if (k.pointer < 0 && d < near) { near = d; best = k; }
            }
            if (best != null) best.pointer = e.getPointerId(i);
            if (best != null && best.kind == MENU) { best.pointer = -1; game.menu(); }
        }
        for (Control k : all) {
            if (k.pointer < 0) continue;
            int p = e.findPointerIndex(k.pointer);
            boolean up = act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL || act == MotionEvent.ACTION_POINTER_UP && p == i;
            if (p < 0 || up) { k.pointer = -1; k.dx = k.dy = 0; continue; }
            float dx = (e.getX(p) - cx(k)) / (k.r * getHeight()), dy = (e.getY(p) - k.y * getHeight()) / (k.r * getHeight());
            float n = Math.max(1, (float) Math.hypot(dx, dy));
            k.dx = dx / n;
            k.dy = dy / n;
        }
        send();
        invalidate();
        return true;
    }

    private void send() {
        int b = 0x80;
        for (Control k : all) {
            if (k.pointer < 0) continue;
            b |= k.bits;
            if (k.kind == CROSS) b |= (k.dx < -0.4f ? 1 : 0) | (k.dx > 0.4f ? 2 : 0) | (k.dy > 0.4f ? 4 : 0) | (k.dy < -0.4f ? 8 : 0);
        }
        game.pad(0, true, b << 16 | GameActivity.stick(main.dx) << 8 | GameActivity.stick(-main.dy),
            GameActivity.stick(c.dx) << 24 | GameActivity.stick(-c.dy) << 16 | (l.pointer >= 0 ? 255 << 8 : 0) | (r.pointer >= 0 ? 255 : 0));
    }
}
