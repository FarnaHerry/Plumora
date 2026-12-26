package dev.farna.pluma;

public final class PlumaApp extends android.app.Application {
    static {
        System.loadLibrary("Pluma");
    }
}
