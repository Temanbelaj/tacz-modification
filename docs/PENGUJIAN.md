# Pengujian

## 1. Status validasi

Diuji 26 Desember 2026 di Linux dengan driver software Mesa 25.2.8 (llvmpipe dan lavapipe) dan Vulkan validation layer.

| Bagian | Status | Bukti |
|---|---|---|
| Memori bersama OpenGL dan Vulkan | Teruji | Gambar kembali utuh, selisih 0/255, tidak terbalik |
| Motion vector kamera, bobbing, FOV | Teruji | Galat di bawah 0,01 piksel terhadap hitungan presisi ganda |
| Motion vector entity | Teruji | Galat di bawah 0,01 piksel (native), 0,1 piksel lewat Java |
| Bayangan, normal, material | Teruji | Dibandingkan dengan pelacak ray CPU terpisah |
| AO dan GI | Teruji | Galat AO rata-rata 0,0012; GI 6% terhadap Monte Carlo CPU |
| Refleksi air, denoiser, history | Teruji | `native_tests.cpp`, 37 pemeriksaan, 0 error validasi Vulkan |
| Kode Java mod dengan library native asli | Teruji di dunia tiruan | 56 pemeriksaan: mesher, warna permukaan dan pantulan air, perubahan blok, muat chunk, pindah dunia, crash guard, tutup game |
| Logika Java jalur DLSS | Teruji dengan native tiruan | 27 pemeriksaan: tukar target, jitter, mip bias, resolusi dinamis, stencil TaCZ, pemulihan saat gagal |
| Uji unit Java | Teruji | 23 uji JUnit, termasuk kecocokan tata letak data dengan struct C++ |
| Kompilasi dengan DLSS SDK asli | Teruji di Linux | Tertaut dengan `libnvsdk_ngx.a`; di GPU non-RTX ditolak dengan alasan jelas |
| Nama metode Minecraft | Dicocokkan | Data Parchment 1.20.1 dan kode mod lain yang memakai versi yang sama |
| Sinkronisasi semaphore GPU | **Belum** | Driver software tidak menyediakannya; yang teruji jalur CPU |
| Build DLL Windows dengan MSVC | **Belum** | Baru lolos kompilasi MinGW tanpa DLSS |
| Kompilasi Java dengan Forge 47.4.29 | **Belum** | Server Forge tidak terjangkau dari tempat mod ini dibuat |
| DLSS menghasilkan gambar | **Belum** | Butuh GPU RTX |
| Berjalan di Minecraft, dengan Embeddium, Oculus, TaCZ | **Belum** | |
| FPS, frametime, VRAM di RTX 5050 | **Belum** | |

Mod ini belum boleh dianggap selesai sebelum baris "Belum" di atas lulus.

## 2. Kompatibilitas Forge 47.4.29

1. Instance baru: Forge 47.4.29 dan Raybridge saja. Game harus sampai menu utama, dan Raybridge muncul di daftar mod.
2. Masuk dunia creative. `/raybridge status` tidak boleh menulis GAGAL.
3. F8 dan F9 bergantian, lima kali. Tidak boleh ada layar hitam.
4. Ubah ukuran jendela, F11, minimize, dan kembali.
5. Pindah ke Nether, End, dan kembali.
6. F3+T (memuat ulang tekstur), lalu lihat tekstur jauh tetap tajam.
7. Tutup game dari dalam dunia dengan Alt+F4. Saat dibuka lagi tidak boleh ada pesan "berhenti mendadak".
8. Ulangi 1 sampai 7 setelah menambah Embeddium, lalu Oculus tanpa shaderpack, lalu TaCZ. Untuk TaCZ, periksa bidikan holografik, scope, dan animasi reload.

## 3. Kebenaran gambar DLSS

Pakai DLL pengembang (`get-dlss.ps1 -Development`), yang menampilkan watermark dan alat diagnosis NVIDIA.

| Uji | Cara | Hasil yang benar |
|---|---|---|
| DLSS benar-benar aktif | Lihat indikator di layar dan `raybridge-native.log` | Mode dan resolusi sesuai menu |
| Masukan DLSS | Ctrl+Alt+F12 beberapa kali | Warna, motion vector, dan depth tidak terbalik |
| Arah jitter | Berdiri diam, Ctrl+Alt+F6 sampai *accumulation* | Tepi balok menjadi halus dan tajam. Kalau buram atau bergetar, Ctrl+Alt+F9 dan F10 menguji tanda dan sumbu lain; catat kombinasi yang benar |
| Motion vector | Mode *accumulation*, lalu berjalan pelan | Dunia tidak meninggalkan jejak |

Kembalikan ke DLL rilis sebelum mengukur FPS.

## 4. Perbandingan kinerja

Siapkan kondisi yang sama: seed, posisi, arah pandang, siang hari (`/time set noon`, `/gamerule doDaylightCycle false`), cuaca cerah, render distance, charger terpasang, mode daya sama, VSync mati, FPS *Unlimited*. Pemanasan 3 menit.

Di PowerShell, rekam GPU selama pengujian:

```powershell
nvidia-smi --query-gpu=timestamp,utilization.gpu,memory.used,power.draw,clocks.gr,temperature.gpu --format=csv -l 1 -f gpu.csv
```

Untuk setiap baris, berdiri diam, lalu jalankan `/raybridge benchmark 60` tiga kali:

| Kasus | DLSS | Ray tracing |
|---|---|---|
| A | Mati | Mati |
| B | Quality | Mati |
| C | Performance | Mati |
| D | Mati | Nyala |
| E | Quality | Nyala |
| F | Performance | Nyala |

Ulangi A dan E sambil terbang lurus, untuk melihat stutter saat chunk dimuat.

Hasil tersimpan di `<instance>\raybridge\benchmark.csv`: FPS rata-rata, 1% terendah, median dan p99 frametime, jumlah stutter (frame lebih dari 2x median), waktu GPU tiap tahap, dan VRAM mod serta DLSS. VRAM total dan pemakaian GPU ada di `gpu.csv`.

Cara membacanya:

- Bandingkan median dari tiga kali uji. Selisih di bawah 3% belum berarti.
- GPU di bawah 90% pada kasus A berarti CPU yang membatasi. DLSS tidak akan menaikkan FPS di kondisi itu.
- p99 dan stutter lebih menentukan kenyamanan daripada FPS rata-rata.
- VRAM total sebaiknya di bawah sekitar 7 GB dari 8 GB. Di atas itu Windows mulai memindahkan memori dan muncul stutter.

## 5. Menjalankan uji otomatis

Uji unit Java: `gradlew test`.

Uji native di Linux (Ubuntu 24.04):

```bash
sudo apt install cmake g++ libx11-dev libgl-dev mesa-vulkan-drivers vulkan-validationlayers xvfb openjdk-17-jdk
git clone --depth 1 --branch v310.9.16 --filter=blob:none --sparse https://github.com/NVIDIA/DLSS.git third_party/dlss
git -C third_party/dlss sparse-checkout set include lib/Linux_x86_64
export JAVA_HOME=/usr/lib/jvm/java-17-openjdk-amd64
cmake -S native -B build/native -DCMAKE_BUILD_TYPE=Release -DRB_BUILD_TESTS=ON -DNGX_SDK_DIR=$PWD/third_party/dlss
cmake --build build/native -j
LIBGL_ALWAYS_SOFTWARE=1 VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json xvfb-run ./build/native/raybridge_tests
```

Setelah mengubah berkas di `native/shaders`, jalankan `python3 tools/gen_shaders.py` (butuh `glslang-tools`).
