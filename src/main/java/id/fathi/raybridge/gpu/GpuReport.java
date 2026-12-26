package id.fathi.raybridge.gpu;

import java.util.LinkedHashMap;
import java.util.Map;

/** Hasil baca NativeBridge.report(): baris "kunci=nilai". */
public record GpuReport(Map<String, String> values) {

    public static GpuReport parse(String text) {
        Map<String, String> map = new LinkedHashMap<>();
        if (text != null) {
            for (String line : text.split("\n")) {
                int eq = line.indexOf('=');
                if (eq > 0) {
                    map.put(line.substring(0, eq).trim(), line.substring(eq + 1).trim());
                }
            }
        }
        return new GpuReport(map);
    }

    public String get(String key) {
        return values.getOrDefault(key, "");
    }

    public boolean flag(String key) {
        return "1".equals(values.get(key));
    }

    public boolean dlssAvailable() {
        return flag("dlss");
    }

    public boolean rayQueryAvailable() {
        return flag("rayQuery");
    }

    public long vramMegabytes() {
        try {
            return Long.parseLong(get("vramMb"));
        } catch (NumberFormatException e) {
            return 0L;
        }
    }
}
