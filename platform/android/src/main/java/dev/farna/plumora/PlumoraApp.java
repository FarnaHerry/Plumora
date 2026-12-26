package dev.farna.plumora;

public final class PlumoraApp extends android.app.Application {
    static {
        System.loadLibrary("Plumora");
    }
}
