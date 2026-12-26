#pragma once
#include <functional>
#include <vk_mem_alloc.h>

#include "common.h"
#include "gl_api.h"

namespace rb {

struct DeviceInfo {
    std::string name;
    std::string driver;
    uint32_t vendorId = 0;
    uint32_t apiVersion = 0;
    uint64_t deviceLocalBytes = 0;
    bool matchesGl = false;       // GPU yang sama dengan konteks OpenGL
    bool externalMemory = false;  // bisa berbagi memori dengan OpenGL
    bool externalSemaphore = false;
    bool rayQuery = false;  // acceleration structure + ray query di perangkat keras/driver
    std::vector<std::string> missing;
};

struct ContextOptions {
    bool validation = false;
    // Ekstensi tambahan yang diminta NGX. Boleh kosong.
    std::vector<std::string> instanceExtensions;
    std::function<std::vector<std::string>(VkInstance, VkPhysicalDevice)> deviceExtensions;
};

// Instance dan device Vulkan pada GPU yang sama dengan konteks OpenGL Minecraft.
class VkContext {
public:
    ~VkContext() { destroy(); }
    void create(const GlApi& gl, const ContextOptions& options);
    void destroy();

    uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags flags) const;
    bool ngxExtensionsEnabled() const { return ngxExtensions_; }
    static int validationErrors();

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    float timestampPeriod = 1.0f;
    uint32_t scratchAlignment = 256;
    VmaAllocator vma = VK_NULL_HANDLE;
    DeviceInfo info;

private:
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    bool ngxExtensions_ = false;
};

struct Buffer {
    VkBuffer handle = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    VkDeviceAddress address = 0;
    void* mapped = nullptr;

    static Buffer create(const VkContext& ctx, VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible,
                         VkDeviceSize alignment = 0);
    void destroy(const VkContext& ctx);
};

struct Image {
    VkImage handle = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0, height = 0;

    static Image create(const VkContext& ctx, VkFormat format, uint32_t w, uint32_t h, VkImageUsageFlags usage);
    void destroy(const VkContext& ctx);
};

VkImageView createView(const VkContext& ctx, VkImage image, VkFormat format);

}  // namespace rb
