package id.fathi.raybridge.nativebridge;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Files;
import java.nio.file.Path;

import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

class CrashGuardTest {
    @TempDir
    Path dir;

    private Path marker() {
        return dir.resolve("native-berjalan.lock");
    }

    @Test
    void crashIsReportedOnceInTheNextSession() {
        new CrashGuard(dir).arm(); // sesi pertama mati tanpa sempat disarm
        CrashGuard next = new CrashGuard(dir);
        assertTrue(next.consumePreviousCrash());
        assertFalse(next.consumePreviousCrash());
        assertFalse(Files.exists(marker()));
        assertFalse(new CrashGuard(dir).consumePreviousCrash());
    }

    @Test
    void stableFramesClearTheMarker() {
        CrashGuard guard = new CrashGuard(dir);
        guard.arm();
        for (int i = 1; i < CrashGuard.FRAMES_UNTIL_SAFE; i++) {
            guard.frameSucceeded();
        }
        assertTrue(Files.exists(marker()));
        guard.frameSucceeded();
        assertFalse(Files.exists(marker()));
    }

    @Test
    void closingWithoutStartingKeepsAnUnreportedCrash() {
        new CrashGuard(dir).arm();
        new CrashGuard(dir).disarm(); // game dibuka lalu ditutup di menu utama
        assertTrue(new CrashGuard(dir).consumePreviousCrash());
    }
}
