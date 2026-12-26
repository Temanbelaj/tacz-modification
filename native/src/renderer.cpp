#include "renderer.h"

#include <algorithm>
#include <cstring>

#include "generated/spv_atrous.h"
#include "generated/spv_composite.h"
#include "generated/spv_motion.h"
#include "generated/spv_temporal.h"
#include "generated/spv_trace.h"

namespace rb {

namespace {
constexpr VkImageUsageFlags kPassUsage =
    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
constexpr VkFormat kColor16 = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkFormat kPair16 = VK_FORMAT_R16G16_SFLOAT;
constexpr VkFormat kDepth32 = VK_FORMAT_R32_SFLOAT;
constexpr uint64_t kFenceTimeout = 3'000'000'000ull;  // 3 detik
constexpr auto kSampled = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
constexpr auto kStorage = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
constexpr auto kStorageBuffer = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
constexpr auto kAccel = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
}  // namespace

void Renderer::init(const InitOptions& options) {
    shutdown();
    options_ = options;
    gl_.load();
    logLine("OpenGL: %s | %s | %s", gl_.vendor.c_str(), gl_.renderer.c_str(), gl_.version.c_str());

    ContextOptions co;
    co.validation = options.validation;
    if (Dlss::compiledIn() && gl_.vendor.find("NVIDIA") != std::string::npos) {
        co.instanceExtensions = Dlss::instanceExtensions(options.paths);
        co.deviceExtensions = [paths = options.paths](VkInstance i, VkPhysicalDevice pd) {
            return Dlss::deviceExtensions(paths, i, pd);
        };
    }
    try {
        ctx_.create(gl_, co);
        if (!ctx_.info.externalMemory) {
            std::string m;
            for (auto& s : ctx_.info.missing) m += " " + s;
            throw Error("OpenGL dan Vulkan tidak bisa berbagi memori; yang tidak tersedia:" + m);
        }
        cpuSync_ = options.forceCpuSync || !ctx_.info.externalSemaphore;
        if (cpuSync_) logLine("sinkronisasi lewat CPU (glFinish + fence); lebih lambat dari semaphore");

        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pi.queueFamilyIndex = ctx_.queueFamily;
        vkCheck(vkCreateCommandPool(ctx_.device, &pi, nullptr, &pool_), "vkCreateCommandPool");

        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        vkCheck(vkCreateSampler(ctx_.device, &si, nullptr, &sampler_), "vkCreateSampler");

        for (auto& s : slots_) {
            VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ai.commandPool = pool_;
            ai.commandBufferCount = 1;
            vkCheck(vkAllocateCommandBuffers(ctx_.device, &ai, &s.cmd), "vkAllocateCommandBuffers");
            VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            vkCheck(vkCreateFence(ctx_.device, &fi, nullptr, &s.fence), "vkCreateFence");
            std::vector<VkDescriptorPoolSize> sizes = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 16},
                                                       {kSampled, 96},
                                                       {kStorage, 48},
                                                       {kStorageBuffer, 4}};
            if (ctx_.info.rayQuery) sizes.push_back({kAccel, 4});
            VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            dp.maxSets = 16;
            dp.poolSizeCount = uint32_t(sizes.size());
            dp.pPoolSizes = sizes.data();
            vkCheck(vkCreateDescriptorPool(ctx_.device, &dp, nullptr, &s.descriptors), "vkCreateDescriptorPool");
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
            qi.queryCount = kPassCount + 1;
            vkCheck(vkCreateQueryPool(ctx_.device, &qi, nullptr, &s.queries), "vkCreateQueryPool");
            s.uniforms = Buffer::create(ctx_, sizeof(FrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
            if (!cpuSync_) {
                s.glDone = SharedSemaphore::create(ctx_, gl_);
                s.vkDone = SharedSemaphore::create(ctx_, gl_);
            }
        }

        motionPipe_ = createPipeline(kSpvMotion, sizeof kSpvMotion, {kSampled, kSampled, kStorage, kStorage}, 0);
        compositePipe_ = createPipeline(
            kSpvComposite, sizeof kSpvComposite,
            {kSampled, kSampled, kSampled, kSampled, kSampled, kSampled, kSampled, kSampled, kStorage}, 0);
        if (ctx_.info.rayQuery) {
            tracePipe_ = createPipeline(kSpvTrace, sizeof kSpvTrace,
                                        {kSampled, kAccel, kStorageBuffer, kStorage, kStorage, kStorage, kStorage}, 0);
            temporalPipe_ = createPipeline(
                kSpvTemporal, sizeof kSpvTemporal,
                {kSampled, kSampled, kSampled, kSampled, kSampled, kSampled, kSampled, kStorage, kStorage}, 0);
            atrousPipe_ = createPipeline(kSpvAtrous, sizeof kSpvAtrous,
                                         {kSampled, kSampled, kSampled, kStorage, kStorage}, sizeof(int32_t));
            scene_.init(ctx_);
            sceneReady_ = true;
        }
        passes_.init(gl_);
        dlss_.init(ctx_, options.paths);
        if (!dlss_.available()) logLine("DLSS tidak aktif: %s", dlss_.reason().c_str());
        initialized_ = true;
    } catch (...) {
        shutdown();
        throw;
    }
}

void Renderer::shutdown() {
    if (ctx_.device) {
        vkDeviceWaitIdle(ctx_.device);
        destroyTargets();
        dlss_.shutdown();
        if (sceneReady_) scene_.destroy(ctx_);
        for (auto* p : {&motionPipe_, &tracePipe_, &temporalPipe_, &atrousPipe_, &compositePipe_}) destroyPipeline(*p);
        for (auto& s : slots_) {
            s.glDone.destroy(ctx_, gl_);
            s.vkDone.destroy(ctx_, gl_);
            s.uniforms.destroy(ctx_);
            if (s.queries) vkDestroyQueryPool(ctx_.device, s.queries, nullptr);
            if (s.descriptors) vkDestroyDescriptorPool(ctx_.device, s.descriptors, nullptr);
            if (s.fence) vkDestroyFence(ctx_.device, s.fence, nullptr);
            s = {};
        }
        if (sampler_) vkDestroySampler(ctx_.device, sampler_, nullptr);
        if (pool_) vkDestroyCommandPool(ctx_.device, pool_, nullptr);
        passes_.destroy(gl_);
    }
    sampler_ = VK_NULL_HANDLE;
    pool_ = VK_NULL_HANDLE;
    sceneReady_ = false;
    initialized_ = false;
    frame_ = 0;
    passMs_ = {};
    ctx_.destroy();
}

Renderer::Pipeline Renderer::createPipeline(const uint32_t* code, size_t bytes,
                                            const std::vector<VkDescriptorType>& types, uint32_t pushBytes) {
    Pipeline p;
    std::vector<VkDescriptorSetLayoutBinding> b(types.size() + 1);
    for (uint32_t i = 0; i < b.size(); i++) {
        b[i].binding = i;
        b[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : types[i - 1];
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = uint32_t(b.size());
    li.pBindings = b.data();
    vkCheck(vkCreateDescriptorSetLayout(ctx_.device, &li, nullptr, &p.setLayout), "vkCreateDescriptorSetLayout");
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, pushBytes};
    VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pi.setLayoutCount = 1;
    pi.pSetLayouts = &p.setLayout;
    pi.pushConstantRangeCount = pushBytes ? 1 : 0;
    pi.pPushConstantRanges = &range;
    vkCheck(vkCreatePipelineLayout(ctx_.device, &pi, nullptr, &p.layout), "vkCreatePipelineLayout");
    VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mi.codeSize = bytes;
    mi.pCode = code;
    VkShaderModule module;
    vkCheck(vkCreateShaderModule(ctx_.device, &mi, nullptr, &module), "vkCreateShaderModule");
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    ci.stage.module = module;
    ci.stage.pName = "main";
    ci.layout = p.layout;
    VkResult r = vkCreateComputePipelines(ctx_.device, VK_NULL_HANDLE, 1, &ci, nullptr, &p.handle);
    vkDestroyShaderModule(ctx_.device, module, nullptr);
    vkCheck(r, "vkCreateComputePipelines");
    return p;
}

void Renderer::destroyPipeline(Pipeline& p) {
    if (p.handle) vkDestroyPipeline(ctx_.device, p.handle, nullptr);
    if (p.layout) vkDestroyPipelineLayout(ctx_.device, p.layout, nullptr);
    if (p.setLayout) vkDestroyDescriptorSetLayout(ctx_.device, p.setLayout, nullptr);
    p = {};
}

void Renderer::imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to,
                            VkPipelineStageFlags src, VkAccessFlags srcAccess, VkPipelineStageFlags dst,
                            VkAccessFlags dstAccess, uint32_t srcFamily, uint32_t dstFamily) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = srcFamily;
    b.dstQueueFamilyIndex = dstFamily;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cmd, src, dst, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void Renderer::computeBarrier(VkCommandBuffer cmd) {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &b, 0,
                         nullptr, 0, nullptr);
}

void Renderer::immediate(const std::function<void(VkCommandBuffer)>& record) {
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = pool_;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    vkCheck(vkAllocateCommandBuffers(ctx_.device, &ai, &cmd), "vkAllocateCommandBuffers");
    try {
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkCheck(vkBeginCommandBuffer(cmd, &bi), "vkBeginCommandBuffer");
        record(cmd);
        vkCheck(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        vkCheck(vkQueueSubmit(ctx_.queue, 1, &si, VK_NULL_HANDLE), "vkQueueSubmit");
        vkCheck(vkQueueWaitIdle(ctx_.queue), "vkQueueWaitIdle");
    } catch (...) {
        vkFreeCommandBuffers(ctx_.device, pool_, 1, &cmd);
        throw;
    }
    vkFreeCommandBuffers(ctx_.device, pool_, 1, &cmd);
}

void Renderer::destroyTargets() {
    if (!ctx_.device) return;
    configured_ = false;
    historyValid_ = false;
    dlss_.releaseFeature();
    for (auto* s : {&sharedColor_, &sharedDepth_, &sharedStaticDepth_, &sharedOutput_}) s->destroy(ctx_, gl_);
    for (auto* i : {&motion_, &depth_, &composite_, &dummy_, &rawLight_, &meta_, &reflection_, &gbuffer_[0],
                    &gbuffer_[1], &historyLight_[0], &historyLight_[1], &historySun_[0], &historySun_[1],
                    &tempLight_[0], &tempLight_[1], &tempSun_[0], &tempSun_[1]}) {
        i->destroy(ctx_);
    }
}

void Renderer::releaseTargets() {
    if (!initialized_ || !configured_) return;
    vkDeviceWaitIdle(ctx_.device);
    GlStateGuard guard(gl_);
    destroyTargets();
    if (sceneReady_) scene_.clear();
}

void Renderer::configure(const TargetConfig& c) {
    if (!initialized_) throw Error("renderer belum diinisialisasi");
    if (c.maxRenderWidth < 32 || c.maxRenderHeight < 32 || c.outputWidth < 64 || c.outputHeight < 32) {
        throw Error("ukuran layar terlalu kecil");
    }
    if (c.dlss && !dlss_.available()) throw Error("DLSS tidak tersedia: " + dlss_.reason());
    if (c.rayTracing && !ctx_.info.rayQuery) throw Error("GPU/driver ini tidak mendukung VK_KHR_ray_query");
    if (!c.dlss && (c.maxRenderWidth != c.outputWidth || c.maxRenderHeight != c.outputHeight)) {
        throw Error("tanpa DLSS, resolusi render harus sama dengan resolusi layar");
    }
    vkDeviceWaitIdle(ctx_.device);
    gl_.discardForeignErrors("configure");
    GlStateGuard guard(gl_);
    destroyTargets();
    config_ = c;
    const uint32_t w = c.maxRenderWidth, h = c.maxRenderHeight;
    try {
        sharedColor_ = SharedImage::create(ctx_, gl_, VK_FORMAT_R8G8B8A8_UNORM, w, h);
        sharedDepth_ = SharedImage::create(ctx_, gl_, kDepth32, w, h);
        sharedStaticDepth_ = SharedImage::create(ctx_, gl_, kDepth32, w, h);
        sharedOutput_ = SharedImage::create(ctx_, gl_, kColor16, c.outputWidth, c.outputHeight);
        motion_ = Image::create(ctx_, kPair16, w, h, kPassUsage);
        depth_ = Image::create(ctx_, kDepth32, w, h, kPassUsage);
        dummy_ = Image::create(ctx_, kColor16, 1, 1, kPassUsage);
        if (c.dlss) composite_ = Image::create(ctx_, kColor16, w, h, kPassUsage);
        if (c.rayTracing) {
            rawLight_ = Image::create(ctx_, kColor16, w, h, kPassUsage);
            meta_ = Image::create(ctx_, VK_FORMAT_R8G8B8A8_UNORM, w, h, kPassUsage);
            reflection_ = Image::create(ctx_, kColor16, w, h, kPassUsage);
            for (size_t i = 0; i < 2; i++) {
                gbuffer_[i] = Image::create(ctx_, kColor16, w, h, kPassUsage);
                historyLight_[i] = Image::create(ctx_, kColor16, w, h, kPassUsage);
                historySun_[i] = Image::create(ctx_, kPair16, w, h, kPassUsage);
                tempLight_[i] = Image::create(ctx_, kColor16, w, h, kPassUsage);
                tempSun_[i] = Image::create(ctx_, kPair16, w, h, kPassUsage);
            }
        }
        immediate([&](VkCommandBuffer cmd) {
            std::vector<VkImage> all = {sharedColor_.image, sharedDepth_.image, sharedStaticDepth_.image,
                                        sharedOutput_.image, motion_.handle, depth_.handle, dummy_.handle};
            if (composite_.handle) all.push_back(composite_.handle);
            if (c.rayTracing) {
                for (auto* i : {&rawLight_, &meta_, &reflection_, &gbuffer_[0], &gbuffer_[1], &historyLight_[0],
                                &historyLight_[1], &historySun_[0], &historySun_[1], &tempLight_[0], &tempLight_[1],
                                &tempSun_[0], &tempSun_[1]}) {
                    all.push_back(i->handle);
                }
            }
            for (VkImage i : all) {
                imageBarrier(cmd, i, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                             VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                             VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT);
            }
        });
        if (c.dlss) {
            DlssSizes sizes;
            if (!dlss_.optimalSizes(c.outputWidth, c.outputHeight, c.mode, sizes)) {
                throw Error("mode DLSS ini tidak tersedia untuk resolusi layar sekarang");
            }
            // Dialokasikan pada ukuran maksimum yang dipakai supaya resolusi dinamis tidak memicu alokasi ulang.
            sizes.width = w;
            sizes.height = h;
            immediate([&](VkCommandBuffer cmd) {
                dlss_.createFeature(cmd, sizes, c.outputWidth, c.outputHeight, c.mode);
            });
        }
    } catch (...) {
        vkDeviceWaitIdle(ctx_.device);
        destroyTargets();
        throw;
    }
    ping_ = 0;
    configured_ = true;
    logLine("target: render %ux%u -> layar %ux%u | DLSS %d (mode %d) | RT %d | memori bersama %.1f MB", w, h,
         c.outputWidth, c.outputHeight, c.dlss, int(c.mode), c.rayTracing, double(sharedBytes()) / 1048576.0);
}

namespace {
void checkSize(uint32_t w, uint32_t h, const TargetConfig& c) {
    if (w == 0 || h == 0 || w > c.maxRenderWidth || h > c.maxRenderHeight) throw Error("ukuran render di luar target");
}
}  // namespace

void Renderer::captureStaticDepth(GLuint tex, uint32_t w, uint32_t h) {
    if (!configured_) return;
    checkSize(w, h, config_);
    GlStateGuard guard(gl_);
    passes_.run(gl_, GlPasses::CopyDepth, tex, sharedStaticDepth_.glFramebuffer, w, h);
}

void Renderer::captureWorldDepth(GLuint tex, uint32_t w, uint32_t h) {
    if (!configured_) return;
    checkSize(w, h, config_);
    GlStateGuard guard(gl_);
    passes_.run(gl_, GlPasses::CopyDepth, tex, sharedDepth_.glFramebuffer, w, h);
}

void Renderer::captureHandDepth(GLuint tex, uint32_t w, uint32_t h) {
    if (!configured_) return;
    checkSize(w, h, config_);
    GlStateGuard guard(gl_);
    passes_.run(gl_, GlPasses::MarkHand, tex, sharedDepth_.glFramebuffer, w, h);
}

void Renderer::waitSlot(Slot& s) {
    if (!s.submitted) return;
    vkCheck(vkWaitForFences(ctx_.device, 1, &s.fence, VK_TRUE, kFenceTimeout), "GPU tidak menyelesaikan frame");
    vkCheck(vkResetFences(ctx_.device, 1, &s.fence), "vkResetFences");
    s.submitted = false;
    uint64_t ts[kPassCount + 1] = {};
    if (ctx_.timestampPeriod > 0 &&
        vkGetQueryPoolResults(ctx_.device, s.queries, 0, kPassCount + 1, sizeof ts, ts, sizeof ts[0],
                              VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
        for (size_t i = 0; i < kPassCount; i++) {
            passMs_[i] = double(ts[i + 1] - ts[i]) * double(ctx_.timestampPeriod) * 1e-6;
        }
    }
    if (sceneReady_) scene_.collectGarbage(ctx_, s.frame);
}

void Renderer::dispatch(Slot& slot, const Pipeline& p, const std::vector<Binding>& bindings, uint32_t w, uint32_t h,
                        const void* push, uint32_t pushBytes) {
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = slot.descriptors;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &p.setLayout;
    VkDescriptorSet set;
    vkCheck(vkAllocateDescriptorSets(ctx_.device, &ai, &set), "vkAllocateDescriptorSets");

    const size_t n = bindings.size() + 1;
    std::vector<VkDescriptorImageInfo> images(n);
    std::vector<VkDescriptorBufferInfo> buffers(n);
    std::vector<VkWriteDescriptorSetAccelerationStructureKHR> accels(n);
    std::vector<VkWriteDescriptorSet> writes(n);
    for (size_t i = 0; i < n; i++) {
        auto& wr = writes[i];
        wr = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wr.dstSet = set;
        wr.dstBinding = uint32_t(i);
        wr.descriptorCount = 1;
        if (i == 0) {
            wr.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            buffers[0] = {slot.uniforms.handle, 0, sizeof(FrameUniforms)};
            wr.pBufferInfo = &buffers[0];
            continue;
        }
        const Binding& b = bindings[i - 1];
        wr.descriptorType = b.type;
        if (b.type == kAccel) {
            accels[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
            accels[i].accelerationStructureCount = 1;
            accels[i].pAccelerationStructures = &b.accel;
            wr.pNext = &accels[i];
        } else if (b.type == kStorageBuffer) {
            buffers[i] = {b.buffer, 0, VK_WHOLE_SIZE};
            wr.pBufferInfo = &buffers[i];
        } else {
            images[i] = {b.type == kSampled ? sampler_ : VK_NULL_HANDLE, b.view, VK_IMAGE_LAYOUT_GENERAL};
            wr.pImageInfo = &images[i];
        }
    }
    vkUpdateDescriptorSets(ctx_.device, uint32_t(n), writes.data(), 0, nullptr);
    vkCmdBindPipeline(slot.cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.handle);
    vkCmdBindDescriptorSets(slot.cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.layout, 0, 1, &set, 0, nullptr);
    if (pushBytes) vkCmdPushConstants(slot.cmd, p.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, pushBytes, push);
    vkCmdDispatch(slot.cmd, (w + 7) / 8, (h + 7) / 8, 1);
}

std::vector<const SharedImage*> Renderer::glWritten() const {
    return {&sharedColor_, &sharedDepth_, &sharedStaticDepth_, &sharedOutput_};
}

void Renderer::recordFrame(Slot& s, const FrameUniforms& in, uint32_t maxSectionBuilds) {
    const uint32_t w = uint32_t(in.sizes[0]), h = uint32_t(in.sizes[1]);
    VkCommandBuffer cmd = s.cmd;
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkCheck(vkBeginCommandBuffer(cmd, &bi), "vkBeginCommandBuffer");
    vkCmdResetQueryPool(cmd, s.queries, 0, kPassCount + 1);
    uint32_t query = 0;
    auto stamp = [&] { vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s.queries, query++); };

    // Ambil alih image dari OpenGL.
    for (auto* i : glWritten()) {
        imageBarrier(cmd, i->image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                     VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, VK_QUEUE_FAMILY_EXTERNAL,
                     ctx_.queueFamily);
    }
    stamp();

    bool rt = config_.rayTracing && (in.ints[2] & kFlagRayTracing) != 0;
    if (rt) {
        scene_.record(ctx_, cmd, s.frame, {in.anchor[0], in.anchor[1], in.anchor[2]}, maxSectionBuilds);
        rt = scene_.ready();
    }
    stamp();  // kPassScene

    dispatch(s, motionPipe_,
             {sampled(sharedDepth_.view), sampled(sharedStaticDepth_.view), storage(motion_.view), storage(depth_.view)},
             w, h);
    computeBarrier(cmd);
    stamp();  // kPassMotion

    const uint32_t cur = ping_, prev = ping_ ^ 1u;
    if (rt) {
        Binding tlas{kAccel};
        tlas.accel = scene_.tlas();
        Binding table{kStorageBuffer};
        table.buffer = scene_.table().handle;
        dispatch(s, tracePipe_,
                 {sampled(sharedDepth_.view), tlas, table, storage(rawLight_.view), storage(meta_.view),
                  storage(reflection_.view), storage(gbuffer_[cur].view)},
                 w, h);
        computeBarrier(cmd);
    }
    stamp();  // kPassTrace
    if (rt) {
        dispatch(s, temporalPipe_,
                 {sampled(rawLight_.view), sampled(meta_.view), sampled(gbuffer_[cur].view),
                  sampled(historyLight_[prev].view), sampled(historySun_[prev].view), sampled(gbuffer_[prev].view),
                  sampled(motion_.view), storage(historyLight_[cur].view), storage(historySun_[cur].view)},
                 w, h);
        computeBarrier(cmd);
        const Image* li = &historyLight_[cur];
        const Image* si = &historySun_[cur];
        for (int32_t i = 0; i < 3; i++) {
            const Image& lo = tempLight_[size_t(i & 1)];
            const Image& so = tempSun_[size_t(i & 1)];
            const int32_t step = 1 << i;
            dispatch(s, atrousPipe_,
                     {sampled(li->view), sampled(si->view), sampled(gbuffer_[cur].view), storage(lo.view),
                      storage(so.view)},
                     w, h, &step, sizeof step);
            computeBarrier(cmd);
            li = &lo;
            si = &so;
        }
    }
    stamp();  // kPassDenoise

    const bool needComposite = rt || in.anchor[3] != 0 || !config_.dlss;
    if (needComposite) {
        VkImageView none = dummy_.view;
        dispatch(s, compositePipe_,
                 {sampled(sharedColor_.view), sampled(rt ? tempLight_[0].view : none),
                  sampled(rt ? tempSun_[0].view : none), sampled(rt ? meta_.view : none),
                  sampled(rt ? reflection_.view : none), sampled(rt ? gbuffer_[cur].view : none),
                  sampled(motion_.view), sampled(depth_.view),
                  storage(config_.dlss ? composite_.view : sharedOutput_.view)},
                 w, h);
        computeBarrier(cmd);
    }
    stamp();  // kPassComposite

    if (config_.dlss) {
        Image shared;
        shared.handle = sharedColor_.image;
        shared.view = sharedColor_.view;
        shared.format = sharedColor_.format;
        shared.width = sharedColor_.width;
        shared.height = sharedColor_.height;
        const Image& color = needComposite ? composite_ : shared;
        const auto all = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        const auto rw = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        // NGX mensyaratkan input di SHADER_READ_ONLY dan output di GENERAL.
        for (VkImage i : {color.handle, depth_.handle, motion_.handle}) {
            imageBarrier(cmd, i, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, all, rw, all, rw);
        }
        DlssInputs di{};
        di.color = &color;
        di.depth = &depth_;
        di.motion = &motion_;
        di.output = sharedOutput_.image;
        di.outputView = sharedOutput_.view;
        di.outputFormat = sharedOutput_.format;
        di.outputWidth = sharedOutput_.width;
        di.outputHeight = sharedOutput_.height;
        di.renderWidth = w;
        di.renderHeight = h;
        di.jitterX = in.jitter[0];
        di.jitterY = in.jitter[1];
        di.frameMs = in.jitter[2];
        di.reset = in.ints[3] != 0;
        dlss_.evaluate(cmd, di);
        for (VkImage i : {color.handle, depth_.handle, motion_.handle}) {
            imageBarrier(cmd, i, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, all, rw, all, rw);
        }
    }
    stamp();  // kPassDlss

    // Serahkan kembali ke OpenGL.
    for (auto* i : glWritten()) {
        imageBarrier(cmd, i->image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_WRITE_BIT,
                     VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, ctx_.queueFamily, VK_QUEUE_FAMILY_EXTERNAL);
    }
    vkCheck(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
    if (rt) {
        historyValid_ = true;
        ping_ ^= 1u;
    } else {
        historyValid_ = false;
    }
}

void Renderer::renderFrame(GLuint colorTexture, uint32_t w, uint32_t h, GLuint targetFbo, const FrameUniforms& in,
                           uint32_t maxSectionBuilds) {
    if (!configured_) throw Error("target render belum dikonfigurasi");
    checkSize(w, h, config_);
    GlStateGuard guard(gl_);
    passes_.run(gl_, GlPasses::CopyColor, colorTexture, sharedColor_.glFramebuffer, w, h);

    Slot& s = slots_[size_t(frame_ % kSlots)];
    waitSlot(s);
    s.frame = ++frame_;
    vkCheck(vkResetDescriptorPool(ctx_.device, s.descriptors, 0), "vkResetDescriptorPool");

    FrameUniforms u = in;
    u.sizes[0] = float(w);
    u.sizes[1] = float(h);
    u.sizes[2] = 1.0f / float(w);
    u.sizes[3] = 1.0f / float(h);
    u.ints[1] = std::clamp(u.ints[1], 0, kMaxEntityBoxes);
    const FrameUniforms recorded = u;
    if (!historyValid_) u.ints[3] = 1;
    if (!config_.rayTracing || !(sceneReady_)) u.ints[2] &= ~(kFlagRayTracing | kFlagReflections);
    // Koordinat dunia untuk riak air cukup modulo; nilai besar kehilangan presisi float.
    for (int i = 0; i < 3; i++) u.anchor[i] = ((u.anchor[i] % 256) + 256) % 256;
    std::memcpy(s.uniforms.mapped, &u, sizeof u);
    vmaFlushAllocation(ctx_.vma, s.uniforms.allocation, 0, VK_WHOLE_SIZE);

    recordFrame(s, recorded, maxSectionBuilds);

    std::vector<GLuint> textures;
    for (auto* i : glWritten()) textures.push_back(i->glTexture);
    const std::vector<GLenum> layouts(textures.size(), GL_LAYOUT_GENERAL_EXT_);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &s.cmd;
    const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    if (cpuSync_) {
        gl_.Finish();
    } else {
        gl_.SignalSemaphoreEXT(s.glDone.gl, 0, nullptr, GLuint(textures.size()), textures.data(), layouts.data());
        gl_.Flush();
        si.waitSemaphoreCount = 1;
        si.pWaitSemaphores = &s.glDone.vk;
        si.pWaitDstStageMask = &waitStage;
        si.signalSemaphoreCount = 1;
        si.pSignalSemaphores = &s.vkDone.vk;
    }
    vkCheck(vkQueueSubmit(ctx_.queue, 1, &si, s.fence), "vkQueueSubmit");
    s.submitted = true;
    if (cpuSync_) {
        waitSlot(s);
    } else {
        gl_.WaitSemaphoreEXT(s.vkDone.gl, 0, nullptr, GLuint(textures.size()), textures.data(), layouts.data());
    }

    passes_.run(gl_, GlPasses::CopyColor, sharedOutput_.glTexture, targetFbo, config_.outputWidth,
                config_.outputHeight);
}

uint64_t Renderer::sharedBytes() const {
    uint64_t n = 0;
    for (auto* i : glWritten()) n += i->bytes;
    return n;
}

uint64_t Renderer::allocatedBytes() const {
    if (!ctx_.vma) return 0;
    VmaTotalStatistics st;
    vmaCalculateStatistics(ctx_.vma, &st);
    return st.total.statistics.allocationBytes + sharedBytes();
}

const Image& Renderer::debugImage(const char* name) const {
    const uint32_t last = ping_ ^ 1u;
    const std::pair<const char*, const Image*> table[] = {
        {"motion", &motion_},          {"depth", &depth_},           {"rawLight", &rawLight_},
        {"meta", &meta_},              {"reflection", &reflection_}, {"gbuffer", &gbuffer_[last]},
        {"light", &tempLight_[0]},     {"sun", &tempSun_[0]},        {"historySun", &historySun_[last]},
        {"historyLight", &historyLight_[last]},
    };
    for (auto& [n, i] : table) {
        if (!std::strcmp(n, name) && i->handle) return *i;
    }
    throw Error(std::string("image debug tidak ada: ") + name);
}

std::vector<uint8_t> Renderer::readback(const Image& image, uint32_t bytesPerPixel) {
    const VkDeviceSize size = VkDeviceSize(image.width) * image.height * bytesPerPixel;
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = size;
    ci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO;
    ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VkBuffer buffer;
    VmaAllocation alloc;
    VmaAllocationInfo info;
    vkCheck(vmaCreateBuffer(ctx_.vma, &ci, &ai, &buffer, &alloc, &info), "vmaCreateBuffer (readback)");
    vkDeviceWaitIdle(ctx_.device);
    immediate([&](VkCommandBuffer cmd) {
        VkBufferImageCopy r{};
        r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        r.imageExtent = {image.width, image.height, 1};
        vkCmdCopyImageToBuffer(cmd, image.handle, VK_IMAGE_LAYOUT_GENERAL, buffer, 1, &r);
    });
    vmaInvalidateAllocation(ctx_.vma, alloc, 0, VK_WHOLE_SIZE);
    std::vector<uint8_t> out(size);
    std::memcpy(out.data(), info.pMappedData, size);
    vmaDestroyBuffer(ctx_.vma, buffer, alloc);
    return out;
}

}  // namespace rb
