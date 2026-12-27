package org.dolphinblood;

import android.content.Context;
import android.view.InputDevice;
import android.view.InputEvent;
import android.view.KeyEvent;
import android.view.MotionEvent;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.ArrayList;
import java.util.Map;
import java.util.TreeMap;

/** Gamepads and keyboards: what they hold, by the numbers of input_pad.blood. */
class Inputs {
    private static final int AXIS = 544, OTHERS = AXIS + 12, PAD_N = 523, TRIGGER_L = 552, TRIGGER_R = 554, NO_PORT = 9;
    private static int[] codes;
    /** Of each gamepad used so far, by the same places; the name of one that went away is "". */
    final ArrayList<Integer> ids = new ArrayList<>();
    final ArrayList<String> names = new ArrayList<>();
    private final ArrayList<TreeMap<Integer, Float>> held = new ArrayList<>();
    private final TreeMap<Integer, Float> keys = new TreeMap<>();
    /** Which of them is on each port, or -1. */
    int[] ports = {-1, -1, -1, -1};
    private final Context context;
    /** The map of what everything does, and what the last step has to tell the next. */
    private byte[] map, was = new byte[24];
    /** Of each port whether it has a controller, its two numbers for `pad`, and how strongly it rumbles, in percent. */
    final int[][] now = new int[4][4];
    /** The hotkeys pressed since the last step, and those that are down. */
    long pressed, down;

    Inputs(Context c) {
        context = c;
        if (codes == null) codes = Core.codes();
    }

    static boolean isPad(InputDevice d) {
        return d != null && !d.isVirtual() && (d.supportsSource(InputDevice.SOURCE_GAMEPAD) || d.supportsSource(InputDevice.SOURCE_JOYSTICK));
    }
    /** The names of all gamepads there are, used or not. */
    static ArrayList<String> all() {
        ArrayList<String> out = new ArrayList<>();
        for (int id : InputDevice.getDeviceIds()) if (isPad(InputDevice.getDevice(id))) out.add(name(InputDevice.getDevice(id)));
        return out;
    }
    private static String name(InputDevice d) { return d == null || d.isVirtual() ? "Gamepad" : d.getName().replace('\n', ' '); }
    /** Whether an event is a gamepad's; those made by `adb shell input gamepad` have no device. */
    private static boolean ofPad(InputEvent e) { return isPad(e.getDevice()) || e.isFromSource(InputDevice.SOURCE_GAMEPAD) || e.isFromSource(InputDevice.SOURCE_JOYSTICK); }

    /** Looks again at who is there and which port is whose. */
    void assign() {
        for (int k = 0; k < ids.size(); k++) if (ids.get(k) >= 0 && InputDevice.getDevice(ids.get(k)) == null) {
            names.set(k, "");
            held.get(k).clear();
        }
        if (!names.isEmpty()) ports = Core.assign(context, ports, names);
    }
    private TreeMap<Integer, Float> of(InputEvent e) {
        int k = ids.indexOf(e.getDeviceId());
        if (k >= 0 && !names.get(k).isEmpty()) return held.get(k);
        if (k < 0) {
            k = ids.size();
            ids.add(e.getDeviceId());
            names.add("");
            held.add(new TreeMap<>());
        }
        names.set(k, name(e.getDevice()));
        assign();
        return held.get(k);
    }
    /** Reads the controls for a game again, and who is to have which port. */
    void read(String game) {
        map = Core.map(context, game);
        assign();
    }
    /** The device on a port, or null. */
    InputDevice on(int port) { return ports[port] < 0 ? null : InputDevice.getDevice(ids.get(ports[port])); }
    private int portOf(int k) {
        for (int p = 0; p < 4; p++) if (ports[p] == k) return p;
        return NO_PORT;
    }
    /** Lets go of everything, without that being a press of anything. */
    void clear() {
        was = new byte[24];
        keys.clear();
        for (TreeMap<Integer, Float> h : held) h.clear();
    }

    private static boolean hasTriggers(InputDevice d) {
        if (d != null) for (int a : new int[] {MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_BRAKE}) if (d.getMotionRange(a) != null) return true;
        return false;
    }
    /** Notes a key; false if it is one for the system. */
    boolean key(KeyEvent e) {
        int key = e.getKeyCode();
        if (key >= codes.length || key == KeyEvent.KEYCODE_BACK || key == KeyEvent.KEYCODE_UNKNOWN || e.isSystem() && !KeyEvent.isGamepadButton(key)
            && (key < KeyEvent.KEYCODE_DPAD_UP || key > KeyEvent.KEYCODE_DPAD_CENTER)) return false;
        InputDevice d = e.getDevice();
        int code = codes[key];
        // One that is held goes on being down; that it is says nothing, and after a menu it doesn't count.
        if (e.getRepeatCount() > 0) return true;
        if (!ofPad(e)) {
            // A keyboard's arrows aren't a gamepad's cross.
            if (key >= KeyEvent.KEYCODE_DPAD_UP && key <= KeyEvent.KEYCODE_DPAD_RIGHT) code = new int[] {82, 81, 80, 79}[key - KeyEvent.KEYCODE_DPAD_UP];
            note(keys, code, e.getAction() == KeyEvent.ACTION_DOWN ? 1 : 0);
            return true;
        }
        TreeMap<Integer, Float> h = of(e);
        // Triggers that say how far they are pulled say so as a button, too.
        if ((code == TRIGGER_L || code == TRIGGER_R) && hasTriggers(d)) return true;
        note(h, code, e.getAction() == KeyEvent.ACTION_DOWN ? 1 : 0);
        return true;
    }
    private static void note(TreeMap<Integer, Float> h, int code, float v) { if (v > 0) h.put(code, Math.min(v, 1)); else h.remove(code); }
    private static void axis(TreeMap<Integer, Float> h, int code, float v) {
        note(h, code, v);
        note(h, code + 1, -v);
    }
    /** Notes where the sticks and triggers are; false if that isn't what moved. */
    boolean motion(MotionEvent e) {
        InputDevice d = e.getDevice();
        if (!e.isFromSource(InputDevice.SOURCE_JOYSTICK)) return false;
        TreeMap<Integer, Float> h = of(e);
        axis(h, AXIS, e.getAxisValue(MotionEvent.AXIS_X));
        axis(h, AXIS + 2, -e.getAxisValue(MotionEvent.AXIS_Y));
        axis(h, AXIS + 4, e.getAxisValue(MotionEvent.AXIS_Z));
        axis(h, AXIS + 6, -e.getAxisValue(MotionEvent.AXIS_RZ));
        if (hasTriggers(d)) {
            note(h, TRIGGER_L, Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE)));
            note(h, TRIGGER_R, Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS)));
        }
        if (d != null) for (InputDevice.MotionRange r : d.getMotionRanges()) {
            if (!r.isFromSource(InputDevice.SOURCE_JOYSTICK)) continue;
            int a = r.getAxis();
            float v = e.getAxisValue(a);
            switch (a) {
                case MotionEvent.AXIS_X: case MotionEvent.AXIS_Y: case MotionEvent.AXIS_Z: case MotionEvent.AXIS_RZ:
                case MotionEvent.AXIS_LTRIGGER: case MotionEvent.AXIS_RTRIGGER: case MotionEvent.AXIS_BRAKE: case MotionEvent.AXIS_GAS: break;
                case MotionEvent.AXIS_HAT_X:
                    note(h, PAD_N + 2, -v);
                    note(h, PAD_N + 3, v);
                    break;
                case MotionEvent.AXIS_HAT_Y:
                    note(h, PAD_N, -v);
                    note(h, PAD_N + 1, v);
                    break;
                default: axis(h, OTHERS + a * 2, v);
            }
        }
        return true;
    }

    /** Whether any gamepad is held in a way that someone means. */
    boolean used() {
        for (TreeMap<Integer, Float> h : held) for (float v : h.values()) if (v > 0.3f) return true;
        return false;
    }

    /** Works out what everything held now means. */
    void step() {
        byte[] all = held(false);
        ByteBuffer b = ByteBuffer.allocate(all.length + was.length + map.length).put(all).put(was).put(map);
        ByteBuffer r = ByteBuffer.wrap(Core.step(b.array())).order(ByteOrder.LITTLE_ENDIAN);
        for (int k = 0; k < 4; k++) {
            for (int i = 0; i < 4; i++) now[k][i] = r.getInt();
            // The first always has one, for the touch screen; others if they are told to or a gamepad is theirs.
            if (k == 0 || ports[k] >= 0) now[k][0] = 1;
        }
        pressed = r.getLong();
        down = r.getLong();
        r.get(was);
    }

    /** Everything held, as `in_step` and `in_catch` take it; or only what no one knows how it rests. */
    byte[] held(boolean strange) {
        ByteBuffer b = ByteBuffer.allocate(4 + 12 * 1000).order(ByteOrder.LITTLE_ENDIAN);
        b.putInt(0);
        int n = 0;
        for (int k = -1; k < held.size(); k++) for (Map.Entry<Integer, Float> h : (k < 0 ? keys : held.get(k)).entrySet()) {
            int code = h.getKey();
            if (strange && (code < OTHERS || code >= 672) || b.remaining() < 12) continue;
            b.putInt(k < 0 ? -1 : portOf(k)).putInt(code).putInt(Math.round(h.getValue() * 1000000));
            n++;
        }
        b.putInt(0, n);
        return java.util.Arrays.copyOf(b.array(), b.position());
    }
}
