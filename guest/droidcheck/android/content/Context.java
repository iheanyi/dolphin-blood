package android.content;

/** Enough of Android for the app's classes that don't draw anything. */
public class Context {
    private final java.io.File files;
    public Context(java.io.File files) { this.files = files; }
    public java.io.File getFilesDir() { return files; }
}
