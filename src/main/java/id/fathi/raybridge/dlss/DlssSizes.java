package id.fathi.raybridge.dlss;

/** Ukuran render yang diberikan DLSS untuk satu resolusi layar dan satu mode. */
public record DlssSizes(int width, int height, int minWidth, int minHeight, int maxWidth, int maxHeight) {

    /** @return null kalau DLSS tidak menyediakan mode ini */
    public static DlssSizes fromNative(int[] v) {
        return v == null || v.length != 6 ? null : new DlssSizes(v[0], v[1], v[2], v[3], v[4], v[5]);
    }

    public boolean isDynamic() {
        return minWidth < maxWidth && minHeight < maxHeight;
    }
}
