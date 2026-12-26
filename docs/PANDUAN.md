# Panduan Windows 11

Mod ini hanya bekerja di sisi client dan tidak mengubah dunia atau save. Walau begitu, uji di instance terpisah dulu, karena kode native yang gagal bisa menutup game mendadak.

## 1. Mendapatkan jar

### Lewat GitHub Actions (disarankan)

1. Buat repositori baru di GitHub, lalu dorong **isi** folder proyek ini, termasuk folder `.github`. Cara termudah GitHub Desktop: *Add local repository*, lalu *Publish*. Unggah lewat web dibatasi 100 berkas sekali jalan, jadi perlu dua kali.
2. Buka tab **Actions**, pilih **Build**, tunggu sampai kedua tahap hijau.
3. Di halaman hasilnya, unduh artifact **raybridge-mod** dan ekstrak. Isinya `raybridge-forge-1.20.1-0.1.0-poc.jar`.

DLL Windows sudah ada di dalam jar dan diekstrak otomatis.

### Membangun di PC sendiri

Butuh Git, JDK 17, dan Visual Studio 2022 dengan workload *Desktop development with C++* (sudah termasuk CMake). Jalankan di *Developer PowerShell for VS 2022*, dengan `JAVA_HOME` menunjuk ke JDK 17:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\get-dlss-sdk.ps1
cmake -S native -B build/native -A x64 "-DNGX_SDK_DIR=$($PWD.Path.Replace('\','/'))/third_party/dlss"
cmake --build build/native --config Release --target raybridge_native
cmake --install build/native --config Release --prefix native-bin/windows-x64
.\gradlew.bat build
```

Jar ada di `build\libs`. Kalau DLL belum dibangun, Gradle berhenti dengan pesan yang jelas.

## 2. Memasang

Persyaratan: Minecraft 1.20.1, Forge 47.4.0 atau lebih baru (dibangun untuk 47.4.29), Java 17, GPU GeForce RTX, driver NVIDIA terbaru.

1. Salin jar ke folder `mods` di instance.
2. Pasang DLL DLSS ke folder `raybridge` di instance, sejajar dengan `mods`:
   - Manual: buka [nvngx_dlss.dll di repositori NVIDIA](https://github.com/NVIDIA/DLSS/blob/v310.9.16/lib/Windows_x86_64/rel/nvngx_dlss.dll), klik *Download raw file* (59 MB), simpan sebagai `<instance>\raybridge\nvngx_dlss.dll`.
   - Atau dengan skrip, yang juga memeriksa tanda tangan digitalnya:
     ```powershell
     powershell -ExecutionPolicy Bypass -File scripts\get-dlss.ps1 -Instance "C:\Users\Nama\curseforge\minecraft\Instances\Nama Instance"
     ```
3. Pastikan game memakai GPU NVIDIA: *Settings > System > Display > Graphics*, tambahkan `javaw.exe` yang dipakai launcher, pilih *High performance*.

Letakkan instance di jalur tanpa huruf khusus (é, ü, 中). DLSS bisa gagal membaca jalur seperti itu.

Tanpa `nvngx_dlss.dll`, ray tracing tetap bisa dipakai.

## 3. Uji pertama

Mulai dengan Forge dan mod ini saja, tanpa shaderpack. Setelah masuk dunia:

1. Ketik `/raybridge status`. Baris *DLSS* dan *Ray tracing perangkat keras* harus menyebut tersedia.
2. Tekan **F8** untuk DLSS, lalu **F9** untuk ray tracing.
3. Tekan **F3**. Di kolom kanan ada status, waktu GPU tiap tahap, dan VRAM.

Kalau semuanya baik, tambahkan Embeddium, lalu TaCZ, satu per satu.

## 4. Pengaturan

Buka *Mods > Raybridge > Config*, atau ubah `config/raybridge-client.toml`.

| Pengaturan | Fungsi | Awal untuk RTX 5050 Laptop, 1080p |
|---|---|---|
| Mode DLSS | Makin ke bawah makin cepat dan makin buram: Quality, Balanced, Performance, Ultra Performance. DLAA memakai resolusi penuh | Quality |
| Haluskan tekstur jauh | Naikkan kalau tekstur jauh berkedip | 0 |
| Resolusi dinamis | Menurunkan resolusi render saat FPS di bawah target. Eksperimental | Mati |
| Radius RT | Jarak dunia yang ikut ray tracing. Memengaruhi VRAM dan CPU | 5 |
| Bayangan, Ambient occlusion, Global illumination | Kekuatan tiap efek; 0 berarti efeknya tidak terlihat | 0,55 / 0,80 / 0,60 |
| Refleksi air | Kekuatan pantulan di permukaan air; 0 berarti mati | 1,00 |
| DLSS dengan shaderpack | Eksperimental. TAA di shaderpack harus dimatikan dulu | Mati |

Hanya di berkas toml: `sunAngularRadius` (kelembutan tepi bayangan), `meshBudgetMs` dan `buildsPerFrame` (turunkan kalau ada stutter saat menjelajah).

Pengaturan Minecraft yang cocok:

- **Graphics: Fancy.** Fabulous tidak didukung.
- **Smooth Lighting: Off** kalau ambient occlusion ray tracing dipakai. Kalau tidak, sudut ruangan digelapkan dua kali.
- **Max Framerate** sedikit di bawah FPS rata-rata, supaya frametime laptop lebih rata.

## 5. Troubleshooting

Log native ada di `<instance>\raybridge\raybridge-native.log`, log mod di `logs\latest.log` (cari `raybridge`).

| Gejala | Penyebab dan langkah |
|---|---|
| "Jar ini dibuat tanpa /natives/windows-x64/..." | Jar dibangun tanpa DLL. Pakai artifact `raybridge-mod` dari Actions |
| "Library native tidak bisa dimuat" | DLL diblokir antivirus atau berkas rusak. Periksa Windows Security > Protection history, lalu hapus `<instance>\raybridge\bin` supaya diekstrak ulang |
| "DLSS tidak tersedia ... pastikan nvngx_dlss.dll ada di ..." | DLL belum ada, salah folder, atau tanda tangannya rusak. Pasang ulang, lalu mulai ulang game |
| "DLSS hanya berjalan di GPU NVIDIA RTX; GPU aktif: Intel..." | Game berjalan di grafis Intel. Atur `javaw.exe` ke *High performance* |
| "tidak ada GPU Vulkan yang sama dengan GPU OpenGL" | Driver Vulkan dan OpenGL berasal dari GPU berbeda. Perbarui driver NVIDIA, lalu atur `javaw.exe` seperti di atas |
| "dijeda: ..." | Alasannya tertulis, misalnya shaderpack aktif atau Graphics: Fabulous |
| "sesi sebelumnya berhenti mendadak ..." | Pengaman setelah crash. Baca `raybridge-native.log`, lalu nyalakan lagi dengan F8 atau F9 |
| Layar hitam atau gambar terbalik | Tekan F8 dan F9 untuk mematikan. Kirim kedua log |
| Gambar berbayang saat bergerak | Buka `/raybridge debug motion`. Saat diam dan tanpa entity, layar harus abu-abu rata |
| Bayangan hilang di kejauhan | Dunia di luar radius RT tidak ikut dihitung. Naikkan radius kalau VRAM cukup |
| Stutter saat menjelajah | Turunkan `buildsPerFrame` ke 3 dan `meshBudgetMs` ke 0,8 |
| Game crash saat dibuka, laporan menyebut mixin `raybridge` | Bentrok dengan mod lain. Keluarkan jar ini dan kirim crash report |

Setelah memperbaiki sesuatu tanpa menutup game, ketik `/raybridge reload`. Mengganti `nvngx_dlss.dll` tetap perlu memulai ulang game.

Menghapus mod: hapus jar dari `mods` dan folder `<instance>\raybridge`.
