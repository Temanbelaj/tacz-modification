# Analisis kelayakan

## Kesimpulan

| Pertanyaan | Jawaban |
|---|---|
| Bisakah DLSS asli masuk ke Minecraft 1.20.1 Forge? | Secara teknis bisa, lewat device Vulkan terpisah yang berbagi memori GPU dengan OpenGL. JNI saja tidak cukup. |
| Bisakah hardware ray tracing dipakai? | Bisa untuk pencahayaan (bayangan, AO, GI, refleksi air) lewat `VK_KHR_ray_query`. |
| Perlu mengganti renderer Minecraft? | Tidak. Minecraft tetap menggambar dengan OpenGL; hasilnya diolah Vulkan sebelum GUI digambar. |
| Vulkan atau DirectX 12? | Vulkan. |
| Bagian tersulit | Motion vector per objek dan kompatibilitas dengan mod rendering lain. |

## 1. Keterbatasan OpenGL Minecraft

- Minecraft 1.20.1 meminta konteks OpenGL 3.2 core. OpenGL tidak punya API ray tracing standar, dan DLSS SDK tidak menyediakan jalur OpenGL.
- Minecraft tidak menghasilkan motion vector, normal, atau albedo. Yang tersedia hanya warna akhir (sudah termasuk cahaya) dan depth.
- Resolusi dunia, tangan, dan GUI terikat pada satu target render utama. Untuk upscaling, target itu harus ditukar hanya selama dunia digambar.
- View bobbing ada di matriks proyeksi, bukan di matriks kamera. Kalau diabaikan, motion vector salah setiap kali pemain berjalan.

## 2. Persyaratan DLSS SDK

Sumber: *DLSS Programming Guide* dan header SDK v310.9.16, dari [repositori NVIDIA](https://github.com/NVIDIA/DLSS).

- API grafis: DirectX 11, DirectX 12, atau Vulkan 1.1 ke atas.
- GPU GeForce RTX dan `nvngx_dlss.dll` yang tanda tangan digitalnya masih utuh.
- Masukan per frame pada resolusi render: warna, depth, motion vector (piksel, titik nol di kiri atas, menunjuk ke posisi di frame lalu), dan jitter -0,5 sampai +0,5 piksel.
- Jitter memakai deret Halton dengan 8 x (target/render)² fase. Mip bias tekstur `log2(render/layar) - 1`.
- Resolusi render diambil dari kueri "optimal settings". Mode yang mengembalikan ukuran nol tidak boleh ditampilkan.
- NGX bukan API thread safe dan mengubah state command buffer.

## 3. Mengapa Vulkan, bukan DirectX 12

Keduanya didukung DLSS dan sama-sama bisa menerima gambar dari OpenGL. Vulkan dipilih karena `GL_EXT_memory_object` dan `GL_EXT_semaphore` memang dibuat untuk berbagi memori dan sinkronisasi dengan Vulkan, format gambarnya sejajar, dan backend yang sama bisa diuji di Linux. DirectX 12 menambah satu lapis konversi tanpa kemampuan tambahan untuk mod ini.

## 4. Interoperabilitas OpenGL dan Vulkan

1. Device Vulkan dibuat pada GPU yang UUID atau LUID-nya sama dengan GPU OpenGL. Di laptop dua GPU ini wajib.
2. Vulkan mengalokasikan gambar yang bisa diekspor, OpenGL mengimpornya. Tidak ada penyalinan lewat RAM.
3. Semaphore bersama mengurutkan kerja: OpenGL selesai, Vulkan mengolah, OpenGL melanjutkan. Kalau semaphore tidak tersedia, dipakai fence dan `glFinish`, yang lebih lambat.
4. State OpenGL yang disentuh dikembalikan persis, karena Minecraft menyimpan salinan state itu di `GlStateManager`.

Urutan satu frame:

```
GameRenderer.renderLevel mulai   target utama -> target resolusi rendah, proyeksi diberi jitter
  AFTER_CUTOUT_BLOCKS            depth balok disalin (sebelum entity)
  AFTER_WEATHER                  matriks kamera dibaca
  AFTER_LEVEL                    depth dunia disalin
  sesudah tangan digambar        piksel tangan ditandai
GameRenderer.renderLevel selesai Vulkan: struktur akselerasi, motion vector, ray tracing, denoise, gabung, DLSS
                                 hasil resolusi penuh digambar ke target asli
GUI                              digambar pada resolusi penuh
```

## 5. Motion vector

| Objek | Cara | Ketelitian |
|---|---|---|
| Dunia dan langit | Rekonstruksi posisi dari depth, lalu proyeksi dengan matriks frame lalu (termasuk bobbing dan FOV) | Di bawah 0,01 piksel pada uji |
| Entity | Perpindahan tiap entity dicatat di Java dan dikirim sebagai kotak; piksel yang depth-nya lebih dekat dari balok dianggap milik entity | Perpindahan badan tepat; ayunan tangan dan kaki belum |
| Tangan dan senjata | Dianggap diam di layar | Tidak mengikuti animasi reload atau recoil, sehingga bisa sedikit berbayang |
| Partikel, air mengalir, block entity beranimasi | Mengikuti gerak kamera saja | Animasinya sendiri belum |

Panduan DLSS menyebut motion vector yang salah sebagai penyebab artefak paling umum, jadi bagian ini yang paling layak dikembangkan berikutnya.

## 6. Ray tracing

Balok di sekitar pemain dibaca per section 16x16x16, digabung menjadi quad, lalu dibangun menjadi BLAS dan satu TLAS. Setiap piksel menembakkan satu sampel per frame, dan hasilnya diratakan sepanjang waktu dan antar piksel.

| Permintaan | Implementasi |
|---|---|
| Soft shadow | Shadow ray ke cakram matahari atau bulan; lebar cakram bisa diatur |
| Ambient occlusion | Ray acak berbobot kosinus, radius 2,5 blok |
| Global illumination, indirect lighting | Satu pantulan difus, termasuk cahaya dari balok bercahaya |
| Refleksi | Permukaan air, dengan Fresnel dan riak kecil. Balok mengilap lain belum |
| Temporal denoising | Akumulasi sampai 32 frame dengan validasi normal dan jarak, lalu filter à-trous tiga langkah |

Batasan yang perlu diketahui:

- Minecraft tidak menyediakan albedo, jadi cahaya ray tracing diterapkan sebagai rasio terhadap gambar yang sudah berlampu. Hasilnya bukan path tracing penuh.
- Entity, tanaman, dan kaca belum ada di struktur akselerasi. Mereka menerima bayangan tetapi tidak menjatuhkan bayangan ray tracing.
- Pantulan memakai warna rata-rata tekstur tiap sisi balok dikali warna bioma, bukan detail teksturnya. Entity, tanaman, dan kaca tidak terpantul.
- Kalau GPU tidak punya ray query, ray tracing mod ini tidak aktif. Alternatif berbasis shader adalah shaderpack path tracing atau voxel lewat Oculus, tanpa mod ini.

## 7. Risiko konflik

| Mod atau mode | Perlakuan |
|---|---|
| Embeddium | Didukung lewat event Forge yang juga dipicu Embeddium. Belum diuji di game |
| Oculus tanpa shaderpack | Didukung. Belum diuji di game |
| Oculus dengan shaderpack | Dijeda secara default. Shaderpack punya TAA dan pencahayaan sendiri |
| TaCZ | Scope memakai ukuran dan stencil dari target yang sedang aktif, dan itu diikuti. Lubang lensa tidak menulis depth, sehingga dunia di balik scope tetap memakai motion vector dunia. Kesimpulan ini dari membaca kode TaCZ, belum dari uji di game |
| Accelerated Rendering | Mengubah urutan penggambaran entity dan tangan. Titik pengambilan depth tangan sudah disesuaikan, tetapi sebaiknya dimatikan saat uji pertama |
| Radiance, Super Resolution, Resolution Control, Render Scale, VulkanMod | Ditolak, karena sama-sama mengganti renderer atau resolusi dunia |
| Vivecraft, Immersive Portals | Ditolak, karena menggambar dunia lebih dari sekali per frame |
| Graphics: Fabulous | Ditolak. Mode ini memakai target tambahan yang ukurannya terikat layar |

## 8. Keputusan untuk RTX 5050 Laptop

- **VRAM.** Buffer mod ini 98 MB pada resolusi render 1280x720 dan 221 MB pada 1920x1080 (diukur di mesin uji, ray tracing aktif, di luar struktur akselerasi). DLSS sendiri sekitar 86 MB untuk keluaran 1080p dengan preset K menurut panduan NVIDIA. Radius ray tracing default 5 chunk, dan semua target dilepas saat fitur dimatikan.
- **CPU.** Pembacaan balok dibatasi 1,5 ms per frame, dimulai dari section terdekat.
- **Stutter.** Paling banyak 6 section dibangun GPU per frame. Resolusi dinamis tidak membuat ulang fitur DLSS.
- **Batas daya.** Biaya ray tracing mengikuti resolusi render, jadi DLSS Quality juga meringankan ray tracing. Membatasi FPS di pengaturan game biasanya lebih menstabilkan laptop daripada membiarkannya tanpa batas.
- **FPS.** Tidak ada angka yang dijanjikan. Belum ada benchmark di GPU ini.

## 9. Alternatif yang sudah ada

- [Radiance](https://github.com/Minecraft-Radiance/Radiance): mengganti renderer Minecraft dengan Vulkan, sudah punya hardware ray tracing dan DLSS. Masih alpha.
- [Super Resolution](https://github.com/187J3X1-114514/superresolution): upscaling (termasuk DLSS) dengan renderer OpenGL Minecraft. Masih alpha.

Keduanya tidak bisa dipakai bersamaan dengan Raybridge.
