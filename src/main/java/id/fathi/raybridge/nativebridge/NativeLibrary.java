package id.fathi.raybridge.nativebridge;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.HexFormat;
import java.util.Locale;

/** Mengekstrak library native dari jar ke folder instance lalu memuatnya. */
public final class NativeLibrary {
    private static boolean loaded;

    private NativeLibrary() {
    }

    public static synchronized void load(Path directory) throws IOException {
        if (loaded) {
            return;
        }
        String override = System.getProperty("raybridge.native");
        Path file = override != null ? Path.of(override) : extract(directory);
        try {
            System.load(file.toAbsolutePath().toString());
        } catch (UnsatisfiedLinkError e) {
            throw new IOException("Library native tidak bisa dimuat: " + e.getMessage(), e);
        }
        int abi;
        try {
            abi = NativeBridge.abiVersion();
        } catch (UnsatisfiedLinkError e) {
            throw new IOException("Library native tidak cocok dengan mod ini", e);
        }
        if (abi != NativeBridge.ABI_VERSION) {
            throw new IOException("Versi library native " + abi + ", yang dibutuhkan " + NativeBridge.ABI_VERSION);
        }
        loaded = true;
    }

    private static Path extract(Path directory) throws IOException {
        String os = System.getProperty("os.name", "").toLowerCase(Locale.ROOT);
        String arch = System.getProperty("os.arch", "").toLowerCase(Locale.ROOT);
        if (!arch.equals("amd64") && !arch.equals("x86_64")) {
            throw new IOException("Arsitektur " + arch + " tidak didukung; butuh Windows atau Linux 64-bit x86");
        }
        String name;
        String platform;
        if (os.contains("win")) {
            name = "raybridge_native.dll";
            platform = "windows-x64";
        } else if (os.contains("linux")) {
            name = "raybridge_native.so";
            platform = "linux-x64";
        } else {
            throw new IOException("Sistem operasi tidak didukung: " + os);
        }
        String resource = "/natives/" + platform + "/" + name;
        byte[] data;
        try (InputStream in = NativeLibrary.class.getResourceAsStream(resource)) {
            if (in == null) {
                throw new IOException("Jar ini dibuat tanpa " + resource + "; pakai jar hasil workflow build lengkap");
            }
            data = in.readAllBytes();
        }
        // Folder per isi berkas, supaya DLL lama yang masih terkunci Windows tidak menghalangi pembaruan.
        Path target = directory.resolve("bin").resolve(digest(data)).resolve(name);
        if (!Files.exists(target) || Files.size(target) != data.length) {
            Files.createDirectories(target.getParent());
            Files.write(target, data);
        }
        return target;
    }

    private static String digest(byte[] data) {
        try {
            byte[] hash = MessageDigest.getInstance("SHA-256").digest(data);
            return HexFormat.of().formatHex(hash, 0, 8);
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException(e);
        }
    }
}
