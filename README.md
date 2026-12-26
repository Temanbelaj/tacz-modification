# Raybridge

Mod client Forge untuk Minecraft Java 1.20.1 yang menyambungkan renderer OpenGL Minecraft ke backend Vulkan sendiri, supaya bisa memakai **NVIDIA DLSS Super Resolution** (SDK resmi) dan **ray tracing perangkat keras** (`VK_KHR_ray_query`).

**Status: proof of concept.** Backend native dan logika Java sudah diuji otomatis di Linux dengan driver software. Yang belum pernah dijalankan: DLSS di GPU RTX, DLL Windows hasil MSVC, dan mod ini di dalam Minecraft. Rinciannya di [docs/PENGUJIAN.md](docs/PENGUJIAN.md).

| Dokumen | Isi |
|---|---|
| [docs/ANALISIS.md](docs/ANALISIS.md) | Analisis kelayakan dan keputusan teknis |
| [docs/PANDUAN.md](docs/PANDUAN.md) | Membangun, memasang di Windows 11, pengaturan, troubleshooting |
| [docs/PENGUJIAN.md](docs/PENGUJIAN.md) | Apa yang sudah terbukti, dan prosedur uji di game |

## Membangun

Dorong repositori ini ke GitHub. Workflow **Build** membangun `raybridge_native.dll` di Windows dengan DLSS SDK dari repositori NVIDIA, lalu memasukkannya ke jar. Hasilnya ada di artifact `raybridge-mod`.

Membangun di PC sendiri dijelaskan di [docs/PANDUAN.md](docs/PANDUAN.md).

## Letak berkas

```
build.gradle, settings.gradle, gradle.properties   Forge 1.20.1-47.4.29, Java 17, MixinGradle
.github/workflows/build.yml                        build DLL (MSVC) lalu jar
scripts/get-dlss-sdk.ps1                           header dan library tautan DLSS untuk build
scripts/get-dlss.ps1                               memasang nvngx_dlss.dll ke instance

src/main/java/id/fathi/raybridge/
  Raybridge.java                                   kelas utama mod
  config/RaybridgeConfig.java                      isi config/raybridge-client.toml
  client/                                          tombol, event, perintah /raybridge, benchmark, layar F3
  client/gui/RaybridgeConfigScreen.java            menu pengaturan grafis
  gpu/GpuCompatibilityChecker.java, GpuReport.java pemeriksa GPU dan driver
  compat/Compatibility.java                        mod dan mode grafis yang bentrok
  dlss/DlssManager.java                            pemilihan mode, jitter, resolusi dinamis
  render/FramePipeline.java                        urutan kerja satu frame
  render/FrameInput.java                           data per frame untuk native
  render/EntityMotionTracker.java                  gerak entity untuk motion vector
  rt/RayTracingManager.java, SectionMesher.java    salinan dunia untuk struktur akselerasi
  nativebridge/                                    deklarasi JNI, pemuatan DLL, pelindung crash
  mixin/                                           empat mixin
src/test/java/                                     uji unit JUnit 5

native/src/jni_bridge.cpp                          sisi C++ dari JNI
native/src/gl_api.*, gl_passes.*                   OpenGL: penyalinan warna dan depth, pemulihan state
native/src/vk_context.*, interop.*                 device Vulkan, memori dan semaphore bersama OpenGL
native/src/dlss.*                                  pembungkus NGX (DLSS)
native/src/rt_scene.*                              BLAS dan TLAS
native/src/renderer.*                              urutan pass GPU
native/shaders/                                    GLSL; hasil kompilasinya di native/generated/
native/tests/native_tests.cpp                      uji backend dengan acuan CPU
```

## Lisensi

Kode mod ini MIT. NVIDIA DLSS SDK dan `nvngx_dlss.dll` tidak disertakan dan memakai lisensi NVIDIA. Baca [NOTICE.md](NOTICE.md) sebelum menyebarkan jar hasil build.
