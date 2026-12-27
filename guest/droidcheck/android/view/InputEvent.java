package android.view;

public abstract class InputEvent {
    final int device, source;
    InputEvent(int device, int source) { this.device = device; this.source = source; }
    public final int getDeviceId() { return device; }
    public final InputDevice getDevice() { return InputDevice.getDevice(device); }
    public boolean isFromSource(int s) { return (source & s) == s; }
}
