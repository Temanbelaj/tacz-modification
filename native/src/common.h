#pragma once
// Header dasar: platform, Vulkan (lewat volk), dan util kecil.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#endif

#include <volk.h>

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace rb {

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

const char* vkResultName(VkResult r);

inline void vkCheck(VkResult r, const char* what) {
    if (r != VK_SUCCESS) throw Error(std::string(what) + ": " + vkResultName(r));
}

// Log sederhana ke file di folder data mod. Aman dipanggil sebelum openLog().
void openLog(const std::string& path);
void logLine(const char* fmt, ...);

}  // namespace rb
