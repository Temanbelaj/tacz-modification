# Komponen pihak ketiga

**NVIDIA DLSS SDK (NGX) v310.9.16**, https://github.com/NVIDIA/DLSS

This software contains source code provided by NVIDIA Corporation.

NVIDIA, NVIDIA RTX, dan DLSS adalah merek NVIDIA Corporation. Mod ini tidak dibuat atau didukung oleh NVIDIA. SDK diunduh saat build dan `nvngx_dlss.dll` diunduh pengguna dari repositori NVIDIA; keduanya tidak ada di repositori ini.

`raybridge_native.dll` hasil build berisi library tautan dari SDK. Untuk dipakai sendiri tidak ada langkah tambahan. Sebelum menyebarkannya ke orang lain, baca [lisensi NVIDIA](https://github.com/NVIDIA/DLSS/blob/v310.9.16/LICENSE.txt), terutama bagian 2 (syarat distribusi) dan 7.1(b) (atribusi dan penempatan merek NVIDIA). SDK juga tidak boleh dipakai dengan cara yang membuatnya tunduk pada lisensi open source, sehingga kode mod ini memakai MIT, bukan GPL.

**Vulkan-Headers v1.4.318**, Khronos Group, Apache-2.0 atau MIT, https://github.com/KhronosGroup/Vulkan-Headers

**volk 1.4.304**, Arseny Kapoulkine, MIT, https://github.com/zeux/volk

**Vulkan Memory Allocator v3.2.1**, Advanced Micro Devices, MIT, https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator

**Gradle Wrapper**, Gradle Inc., Apache-2.0, https://github.com/gradle/gradle

Data API Minecraft dan Forge diambil Gradle saat build sesuai lisensi masing-masing.
