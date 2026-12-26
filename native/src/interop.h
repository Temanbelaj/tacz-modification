#pragma once
#include "vk_context.h"

namespace rb {

// Satu blok memori GPU yang terlihat sebagai VkImage sekaligus tekstur OpenGL, tanpa penyalinan.
// Image selalu berada di layout GENERAL saat dimiliki OpenGL.
struct SharedImage {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0, height = 0;
    VkDeviceSize bytes = 0;
    GLuint glMemory = 0, glTexture = 0, glFramebuffer = 0;

    static SharedImage create(const VkContext& ctx, const GlApi& gl, VkFormat format, uint32_t w, uint32_t h);
    void destroy(const VkContext& ctx, const GlApi& gl);
};

// Semaphore biner yang dibuat Vulkan dan diimpor OpenGL.
struct SharedSemaphore {
    VkSemaphore vk = VK_NULL_HANDLE;
    GLuint gl = 0;

    static SharedSemaphore create(const VkContext& ctx, const GlApi& gl);
    void destroy(const VkContext& ctx, const GlApi& gl);
};

}  // namespace rb
