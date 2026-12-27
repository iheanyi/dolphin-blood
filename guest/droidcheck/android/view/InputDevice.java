package android.view;

import java.util.ArrayList;
import java.util.List;
import java.util.TreeMap;

public class InputDevice {
    public static final TreeMap<Integer, InputDevice> all = new TreeMap<>();
    private final int id, sources;
    private final String name;
    private final ArrayList<MotionRange> ranges = new ArrayList<>();
    public InputDevice(int id, String name, int sources, int... axes) {
        this.id = id; this.name = name; this.sources = sources;
        for (int a : axes) ranges.add(new MotionRange(a));
        all.put(id, this);
    }
    public static InputDevice getDevice(int id) { return all.get(id); }
    public static int[] getDeviceIds() { return all.keySet().stream().mapToInt(k -> k).toArray(); }
    public int getId() { return id; }
    public String getName() { return name; }
    public boolean isVirtual() { return id < 0; }
    public boolean supportsSource(int s) { return (sources & s) == s; }
    public MotionRange getMotionRange(int axis) { for (MotionRange r : ranges) if (r.axis == axis) return r; return null; }
    public List<MotionRange> getMotionRanges() { return ranges; }
    public static final class MotionRange {
        final int axis;
        MotionRange(int axis) { this.axis = axis; }
        public int getAxis() { return axis; }
        public boolean isFromSource(int s) { return true; }
    }
}
