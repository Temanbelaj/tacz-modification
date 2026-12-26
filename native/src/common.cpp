#include "common.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <mutex>

namespace rb {

namespace {
std::mutex g_logMutex;
FILE* g_log = nullptr;
}  // namespace

void openLog(const std::string& path) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    if (g_log) fclose(g_log);
    g_log = fopen(path.c_str(), "w");
}

void logLine(const char* fmt, ...) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    FILE* out = g_log ? g_log : stderr;
    char stamp[32];
    std::time_t now = std::time(nullptr);
    std::strftime(stamp, sizeof stamp, "%H:%M:%S", std::localtime(&now));
    fprintf(out, "[%s] ", stamp);
    va_list args;
    va_start(args, fmt);
    vfprintf(out, fmt, args);
    va_end(args);
    fputc('\n', out);
    fflush(out);
}

const char* vkResultName(VkResult r) {
    switch (r) {
#define RB_CASE(x) case x: return #x
        RB_CASE(VK_SUCCESS);
        RB_CASE(VK_NOT_READY);
        RB_CASE(VK_TIMEOUT);
        RB_CASE(VK_INCOMPLETE);
        RB_CASE(VK_ERROR_OUT_OF_HOST_MEMORY);
        RB_CASE(VK_ERROR_OUT_OF_DEVICE_MEMORY);
        RB_CASE(VK_ERROR_INITIALIZATION_FAILED);
        RB_CASE(VK_ERROR_DEVICE_LOST);
        RB_CASE(VK_ERROR_MEMORY_MAP_FAILED);
        RB_CASE(VK_ERROR_LAYER_NOT_PRESENT);
        RB_CASE(VK_ERROR_EXTENSION_NOT_PRESENT);
        RB_CASE(VK_ERROR_FEATURE_NOT_PRESENT);
        RB_CASE(VK_ERROR_INCOMPATIBLE_DRIVER);
        RB_CASE(VK_ERROR_TOO_MANY_OBJECTS);
        RB_CASE(VK_ERROR_FORMAT_NOT_SUPPORTED);
        RB_CASE(VK_ERROR_FRAGMENTED_POOL);
        RB_CASE(VK_ERROR_OUT_OF_POOL_MEMORY);
        RB_CASE(VK_ERROR_INVALID_EXTERNAL_HANDLE);
#undef RB_CASE
        default: return "VkResult tidak dikenal";
    }
}

}  // namespace rb
