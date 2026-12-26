#include "interop.h"

#ifndef _WIN32
#include <unistd.h>
#endif

namespace rb {

namespace {

#ifdef _WIN32
constexpr auto kMemoryType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
constexpr auto kSemaphoreType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#else
constexpr auto kMemoryType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
constexpr auto kSemaphoreType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
#endif

constexpr VkImageUsageFlags kUsage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                     VK_IMAGE_USAGE_TRANSFER_DST_BIT;

GLenum glFormat(VkFormat f) {
    switch (f) {
        case VK_FORMAT_R8G8B8A8_UNORM: return GL_RGBA8_;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return GL_RGBA16F_;
        case VK_FORMAT_R32_SFLOAT: return GL_R32F_;
        default: throw Error("format interop tidak didukung");
    }
}

}  // namespace

SharedImage SharedImage::create(const VkContext& ctx, const GlApi& gl, VkFormat format, uint32_t w, uint32_t h) {
    // Pastikan driver benar-benar mengizinkan kombinasi ini diekspor.
    VkPhysicalDeviceExternalImageFormatInfo ext{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO};
    ext.handleType = kMemoryType;
    VkPhysicalDeviceImageFormatInfo2 fi{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2, &ext};
    fi.format = format;
    fi.type = VK_IMAGE_TYPE_2D;
    fi.tiling = VK_IMAGE_TILING_OPTIMAL;
    fi.usage = kUsage;
    VkExternalImageFormatProperties extOut{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
    VkImageFormatProperties2 fo{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2, &extOut};
    vkCheck(vkGetPhysicalDeviceImageFormatProperties2(ctx.physical, &fi, &fo), "format interop tidak didukung driver");
    if (!(extOut.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT)) {
        throw Error("driver tidak bisa mengekspor memori image ke OpenGL");
    }

    SharedImage s;
    s.format = format;
    s.width = w;
    s.height = h;
    try {
        VkExternalMemoryImageCreateInfo emi{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
        emi.handleTypes = kMemoryType;
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &emi};
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = format;
        ci.extent = {w, h, 1};
        ci.mipLevels = 1;
        ci.arrayLayers = 1;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.usage = kUsage;
        vkCheck(vkCreateImage(ctx.device, &ci, nullptr, &s.image), "vkCreateImage (interop)");

        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(ctx.device, s.image, &req);
        s.bytes = req.size;
        VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
        ded.image = s.image;
        VkExportMemoryAllocateInfo exp{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, &ded};
        exp.handleTypes = kMemoryType;
        VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &exp};
        mai.allocationSize = req.size;
        mai.memoryTypeIndex = ctx.memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vkCheck(vkAllocateMemory(ctx.device, &mai, nullptr, &s.memory), "vkAllocateMemory (interop)");
        vkCheck(vkBindImageMemory(ctx.device, s.image, s.memory, 0), "vkBindImageMemory (interop)");
        s.view = createView(ctx, s.image, format);

        gl.CreateMemoryObjectsEXT(1, &s.glMemory);
        GLint dedicated = 1;
        gl.MemoryObjectParameterivEXT(s.glMemory, GL_DEDICATED_MEMORY_OBJECT_EXT_, &dedicated);
#ifdef _WIN32
        VkMemoryGetWin32HandleInfoKHR hi{VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR};
        hi.memory = s.memory;
        hi.handleType = kMemoryType;
        HANDLE handle = nullptr;
        vkCheck(vkGetMemoryWin32HandleKHR(ctx.device, &hi, &handle), "vkGetMemoryWin32HandleKHR");
        gl.ImportMemoryWin32HandleEXT(s.glMemory, req.size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT_, handle);
        CloseHandle(handle);  // OpenGL memegang referensinya sendiri
#else
        VkMemoryGetFdInfoKHR hi{VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR};
        hi.memory = s.memory;
        hi.handleType = kMemoryType;
        int fd = -1;
        vkCheck(vkGetMemoryFdKHR(ctx.device, &hi, &fd), "vkGetMemoryFdKHR");
        gl.ImportMemoryFdEXT(s.glMemory, req.size, GL_HANDLE_TYPE_OPAQUE_FD_EXT_, fd);  // fd diambil alih OpenGL
#endif
        gl.throwOnError("impor memori Vulkan");

        gl.GenTextures(1, &s.glTexture);
        gl.BindTexture(GL_TEXTURE_2D_, s.glTexture);
        gl.TexParameteri(GL_TEXTURE_2D_, GL_TEXTURE_TILING_EXT_, GL_OPTIMAL_TILING_EXT_);
        gl.TexStorageMem2DEXT(GL_TEXTURE_2D_, 1, glFormat(format), int(w), int(h), s.glMemory, 0);
        gl.TexParameteri(GL_TEXTURE_2D_, GL_TEXTURE_MIN_FILTER_, GL_NEAREST_);
        gl.TexParameteri(GL_TEXTURE_2D_, GL_TEXTURE_MAG_FILTER_, GL_NEAREST_);
        gl.TexParameteri(GL_TEXTURE_2D_, GL_TEXTURE_WRAP_S_, GL_CLAMP_TO_EDGE_);
        gl.TexParameteri(GL_TEXTURE_2D_, GL_TEXTURE_WRAP_T_, GL_CLAMP_TO_EDGE_);
        gl.throwOnError("tekstur dari memori bersama");

        gl.GenFramebuffers(1, &s.glFramebuffer);
        gl.BindFramebuffer(GL_FRAMEBUFFER_, s.glFramebuffer);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER_, GL_COLOR_ATTACHMENT0_, GL_TEXTURE_2D_, s.glTexture, 0);
        if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER_) != GL_FRAMEBUFFER_COMPLETE_) {
            throw Error("framebuffer interop tidak lengkap");
        }
        gl.throwOnError("framebuffer interop");
    } catch (...) {
        s.destroy(ctx, gl);
        throw;
    }
    return s;
}

void SharedImage::destroy(const VkContext& ctx, const GlApi& gl) {
    if (glFramebuffer) gl.DeleteFramebuffers(1, &glFramebuffer);
    if (glTexture) gl.DeleteTextures(1, &glTexture);
    if (glMemory) gl.DeleteMemoryObjectsEXT(1, &glMemory);
    if (view) vkDestroyImageView(ctx.device, view, nullptr);
    if (image) vkDestroyImage(ctx.device, image, nullptr);
    if (memory) vkFreeMemory(ctx.device, memory, nullptr);
    *this = {};
}

SharedSemaphore SharedSemaphore::create(const VkContext& ctx, const GlApi& gl) {
    SharedSemaphore s;
    VkExportSemaphoreCreateInfo exp{VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO};
    exp.handleTypes = kSemaphoreType;
    VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &exp};
    vkCheck(vkCreateSemaphore(ctx.device, &ci, nullptr, &s.vk), "vkCreateSemaphore (interop)");
    gl.GenSemaphoresEXT(1, &s.gl);
#ifdef _WIN32
    VkSemaphoreGetWin32HandleInfoKHR hi{VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR};
    hi.semaphore = s.vk;
    hi.handleType = kSemaphoreType;
    HANDLE handle = nullptr;
    vkCheck(vkGetSemaphoreWin32HandleKHR(ctx.device, &hi, &handle), "vkGetSemaphoreWin32HandleKHR");
    gl.ImportSemaphoreWin32HandleEXT(s.gl, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT_, handle);
    CloseHandle(handle);
#else
    VkSemaphoreGetFdInfoKHR hi{VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR};
    hi.semaphore = s.vk;
    hi.handleType = kSemaphoreType;
    int fd = -1;
    vkCheck(vkGetSemaphoreFdKHR(ctx.device, &hi, &fd), "vkGetSemaphoreFdKHR");
    gl.ImportSemaphoreFdEXT(s.gl, GL_HANDLE_TYPE_OPAQUE_FD_EXT_, fd);
#endif
    gl.throwOnError("impor semaphore Vulkan");
    return s;
}

void SharedSemaphore::destroy(const VkContext& ctx, const GlApi& gl) {
    if (this->gl) gl.DeleteSemaphoresEXT(1, &this->gl);
    if (vk) vkDestroySemaphore(ctx.device, vk, nullptr);
    *this = {};
}

}  // namespace rb
