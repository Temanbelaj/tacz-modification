#pragma once
#include "vk_context.h"

namespace rb {

enum class DlssMode : int { Quality = 0, Balanced = 1, Performance = 2, UltraPerformance = 3, Dlaa = 4 };

struct DlssPaths {
    std::string dataDir;  // log dan berkas sementara NGX, harus bisa ditulis
    std::string dllDir;   // folder berisi nvngx_dlss.dll
};

struct DlssSizes {
    uint32_t width = 0, height = 0;        // ukuran render optimal
    uint32_t minWidth = 0, minHeight = 0;  // batas resolusi dinamis
    uint32_t maxWidth = 0, maxHeight = 0;
};

struct DlssInputs {
    const Image* color;   // LDR, ruang gamma
    const Image* depth;   // R32F, dekat = 0
    const Image* motion;  // RG16F, piksel render
    VkImage output;
    VkImageView outputView;
    VkFormat outputFormat;
    uint32_t outputWidth, outputHeight;
    uint32_t renderWidth, renderHeight;
    float jitterX, jitterY;
    float frameMs;
    bool reset;
};

// Pembungkus DLSS Super Resolution lewat NGX SDK resmi. Kalau DLSS tidak bisa dipakai,
// available() bernilai false dan reason() menjelaskan sebabnya. Tidak ada pengganti diam-diam.
class Dlss {
public:
    static bool compiledIn();
    static std::vector<std::string> instanceExtensions(const DlssPaths& paths);
    static std::vector<std::string> deviceExtensions(const DlssPaths& paths, VkInstance instance, VkPhysicalDevice pd);

    void init(const VkContext& ctx, const DlssPaths& paths);
    void shutdown();

    bool available() const { return available_; }
    const std::string& reason() const { return reason_; }
    bool optimalSizes(uint32_t outW, uint32_t outH, DlssMode mode, DlssSizes& out);

    bool hasFeature() const { return feature_ != nullptr; }
    void createFeature(VkCommandBuffer cmd, const DlssSizes& sizes, uint32_t outW, uint32_t outH, DlssMode mode);
    void releaseFeature();
    void evaluate(VkCommandBuffer cmd, const DlssInputs& in);
    uint64_t vramBytes();

private:
    bool available_ = false;
    bool initialized_ = false;
    std::string reason_ = "belum diinisialisasi";
    VkDevice device_ = VK_NULL_HANDLE;
    void* params_ = nullptr;
    void* feature_ = nullptr;
};

}  // namespace rb
