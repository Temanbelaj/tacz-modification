#pragma once
#include "dlss.h"
#include "frame_input.h"
#include "gl_passes.h"
#include "interop.h"
#include "rt_scene.h"

namespace rb {

struct InitOptions {
    DlssPaths paths;
    bool validation = false;
    bool forceCpuSync = false;  // glFinish + fence, untuk melacak masalah semaphore
};

struct TargetConfig {
    uint32_t maxRenderWidth = 0, maxRenderHeight = 0;  // ukuran alokasi
    uint32_t outputWidth = 0, outputHeight = 0;
    DlssMode mode = DlssMode::Quality;
    bool dlss = false;
    bool rayTracing = false;
};

enum GpuPass { kPassScene, kPassMotion, kPassTrace, kPassDenoise, kPassComposite, kPassDlss, kPassCount };

class Renderer {
public:
    ~Renderer() { shutdown(); }

    void init(const InitOptions& options);
    void shutdown();
    bool initialized() const { return initialized_; }

    Dlss& dlss() { return dlss_; }
    RtScene& scene() { return scene_; }
    const VkContext& context() const { return ctx_; }
    const GlApi& gl() const { return gl_; }
    bool cpuSync() const { return cpuSync_; }

    void configure(const TargetConfig& config);
    void releaseTargets();  // membebaskan VRAM saat semua fitur dimatikan
    void captureStaticDepth(GLuint depthTexture, uint32_t w, uint32_t h);
    void captureWorldDepth(GLuint depthTexture, uint32_t w, uint32_t h);
    void captureHandDepth(GLuint depthTexture, uint32_t w, uint32_t h);
    // Memproses frame lalu menggambar hasilnya ke targetFbo.
    void renderFrame(GLuint colorTexture, uint32_t w, uint32_t h, GLuint targetFbo, const FrameUniforms& in,
                     uint32_t maxSectionBuilds);

    double passMilliseconds(int pass) const { return passMs_[size_t(pass)]; }
    uint64_t sharedBytes() const;
    uint64_t allocatedBytes() const;

    // Khusus pengujian: membaca image Vulkan ke CPU (menunggu GPU selesai).
    const Image& debugImage(const char* name) const;
    std::vector<uint8_t> readback(const Image& image, uint32_t bytesPerPixel);

private:
    static constexpr uint32_t kSlots = 3;

    struct Binding {
        VkDescriptorType type;
        VkImageView view = VK_NULL_HANDLE;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkAccelerationStructureKHR accel = VK_NULL_HANDLE;
    };
    struct Pipeline {
        VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
        VkPipelineLayout layout = VK_NULL_HANDLE;
        VkPipeline handle = VK_NULL_HANDLE;
    };
    struct Slot {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        VkDescriptorPool descriptors = VK_NULL_HANDLE;
        VkQueryPool queries = VK_NULL_HANDLE;
        Buffer uniforms;
        SharedSemaphore glDone, vkDone;
        uint64_t frame = 0;
        bool submitted = false;
    };

    static Binding sampled(VkImageView v) { return {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, v}; }
    static Binding storage(VkImageView v) { return {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, v}; }

    Pipeline createPipeline(const uint32_t* code, size_t bytes, const std::vector<VkDescriptorType>& types,
                            uint32_t pushBytes);
    void destroyPipeline(Pipeline& p);
    void dispatch(Slot& slot, const Pipeline& p, const std::vector<Binding>& bindings, uint32_t w, uint32_t h,
                  const void* push = nullptr, uint32_t pushBytes = 0);
    void computeBarrier(VkCommandBuffer cmd);
    void imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to,
                      VkPipelineStageFlags src, VkAccessFlags srcAccess, VkPipelineStageFlags dst,
                      VkAccessFlags dstAccess, uint32_t srcFamily = VK_QUEUE_FAMILY_IGNORED,
                      uint32_t dstFamily = VK_QUEUE_FAMILY_IGNORED);
    void immediate(const std::function<void(VkCommandBuffer)>& record);
    void waitSlot(Slot& slot);
    void destroyTargets();
    void recordFrame(Slot& slot, const FrameUniforms& in, uint32_t maxSectionBuilds);
    std::vector<const SharedImage*> glWritten() const;

    GlApi gl_;
    VkContext ctx_;
    Dlss dlss_;
    RtScene scene_;
    GlPasses passes_;
    InitOptions options_;
    TargetConfig config_;
    bool initialized_ = false;
    bool configured_ = false;
    bool cpuSync_ = false;
    bool historyValid_ = false;
    bool sceneReady_ = false;

    VkCommandPool pool_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    std::array<Slot, kSlots> slots_{};
    uint64_t frame_ = 0;

    Pipeline motionPipe_, tracePipe_, temporalPipe_, atrousPipe_, compositePipe_;

    SharedImage sharedColor_, sharedDepth_, sharedStaticDepth_, sharedOutput_;
    Image motion_, depth_, composite_, dummy_;
    Image rawLight_, meta_, reflection_;
    std::array<Image, 2> gbuffer_, historyLight_, historySun_, tempLight_, tempSun_;
    uint32_t ping_ = 0;

    std::array<double, kPassCount> passMs_{};
};

}  // namespace rb
