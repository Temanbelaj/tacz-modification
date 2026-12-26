package id.fathi.raybridge.dlss;

/** Urutan harus sama dengan enum DlssMode di native/src/dlss.h. */
public enum DlssMode {
    QUALITY("Quality"),
    BALANCED("Balanced"),
    PERFORMANCE("Performance"),
    ULTRA_PERFORMANCE("Ultra Performance"),
    DLAA("DLAA");

    private final String label;

    DlssMode(String label) {
        this.label = label;
    }

    public String label() {
        return label;
    }

    public int nativeId() {
        return ordinal();
    }
}
