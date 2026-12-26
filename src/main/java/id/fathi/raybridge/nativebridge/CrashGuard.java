package id.fathi.raybridge.nativebridge;

import id.fathi.raybridge.Raybridge;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;

/**
 * Kode native yang crash mematikan seluruh game tanpa bisa ditangkap Java. Penanda ini ditulis sebelum
 * native dipakai dan dihapus setelah beberapa ratus frame berhasil. Kalau penanda masih ada saat game
 * dibuka lagi, berarti sesi sebelumnya crash dan fitur dimatikan dulu.
 */
public final class CrashGuard {
    static final int FRAMES_UNTIL_SAFE = 300;

    private final Path marker;
    private boolean previousRunCrashed;
    private int frames;
    private boolean armed;

    public CrashGuard(Path directory) {
        marker = directory.resolve("native-berjalan.lock");
        previousRunCrashed = Files.exists(marker);
    }

    /** Bernilai true satu kali saja kalau sesi sebelumnya berhenti saat native berjalan. */
    public boolean consumePreviousCrash() {
        boolean crashed = previousRunCrashed;
        if (crashed) {
            previousRunCrashed = false;
            if (!armed) {
                delete();
            }
        }
        return crashed;
    }

    /** Dipanggil sebelum langkah yang berisiko: memuat library, memulai backend, dan membuat target. */
    public void arm() {
        frames = 0;
        if (armed) {
            return;
        }
        try {
            Files.createDirectories(marker.getParent());
            Files.writeString(marker, "Dihapus otomatis setelah native berjalan stabil.\n");
            armed = true;
        } catch (IOException e) {
            Raybridge.LOGGER.warn("Penanda crash tidak bisa ditulis: {}", e.toString());
        }
    }

    public void frameSucceeded() {
        if (armed && ++frames >= FRAMES_UNTIL_SAFE) {
            disarm();
        }
    }

    /** Tidak menyentuh penanda sesi sebelumnya yang belum dilaporkan ke pengguna. */
    public void disarm() {
        if (armed) {
            armed = false;
            delete();
        }
    }

    private void delete() {
        try {
            Files.deleteIfExists(marker);
        } catch (IOException ignored) {
            // Paling buruk, pengguna diminta mengaktifkan ulang fitur di sesi berikutnya.
        }
    }
}
