#include "dlss.h"

#include <cstdio>
#include <cstring>
#include <cwchar>

#if RB_WITH_NGX
#include <nvsdk_ngx_defs.h>
#include <nvsdk_ngx_defs_vk.h>
#include <nvsdk_ngx_helpers.h>
#include <nvsdk_ngx_helpers_vk.h>
#include <nvsdk_ngx_vk.h>
// This software contains source code provided by NVIDIA Corporation.
#endif

namespace rb {

#if RB_WITH_NGX

namespace {

// Project ID untuk mesin CUSTOM; NGX mensyaratkan bentuk GUID.
constexpr const char* kProjectId = "b18d58bd-23bd-4ae2-adf0-5ecd905c97ce";
constexpr const char* kEngineVersion = "1.20.1";

std::wstring widen(const std::string& utf8) {
#ifdef _WIN32
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    std::wstring out(n > 0 ? size_t(n) : 1, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, out.data(), n);
    out.resize(wcslen(out.c_str()));
    return out;
#else
    return std::wstring(utf8.begin(), utf8.end());
#endif
}

std::string describe(NVSDK_NGX_Result r) {
    char code[32];
    snprintf(code, sizeof code, "0x%08X", static_cast<unsigned>(r));
    std::string text = code;
    if (const wchar_t* w = GetNGXResultAsString(r)) {
        text += " ";
        for (; *w; ++w) text += static_cast<char>(*w < 128 ? *w : '?');
    }
    return text;
}

void NVSDK_CONV onNgxLog(const char* message, NVSDK_NGX_Logging_Level, NVSDK_NGX_Feature) {
    std::string m = message ? message : "";
    while (!m.empty() && (m.back() == '\n' || m.back() == '\r')) m.pop_back();
    if (!m.empty()) logLine("[NGX] %s", m.c_str());
}

// Menjaga umur string yang ditunjuk struct NGX.
struct NgxInfo {
    std::wstring data, dll;
    const wchar_t* paths[1];
    NVSDK_NGX_FeatureCommonInfo common{};
    NVSDK_NGX_FeatureDiscoveryInfo discovery{};

    explicit NgxInfo(const DlssPaths& p) : data(widen(p.dataDir)), dll(widen(p.dllDir)) {
        paths[0] = dll.c_str();
        common.PathListInfo.Path = paths;
        common.PathListInfo.Length = 1;
        common.LoggingInfo.LoggingCallback = onNgxLog;
        common.LoggingInfo.MinimumLoggingLevel = NVSDK_NGX_LOGGING_LEVEL_ON;
        common.LoggingInfo.DisableOtherLoggingSinks = true;
        discovery.SDKVersion = NVSDK_NGX_Version_API;
        discovery.FeatureID = NVSDK_NGX_Feature_SuperSampling;
        discovery.Identifier.IdentifierType = NVSDK_NGX_Application_Identifier_Type_Project_Id;
        discovery.Identifier.v.ProjectDesc.ProjectId = kProjectId;
        discovery.Identifier.v.ProjectDesc.EngineType = NVSDK_NGX_ENGINE_TYPE_CUSTOM;
        discovery.Identifier.v.ProjectDesc.EngineVersion = kEngineVersion;
        discovery.ApplicationDataPath = data.c_str();
        discovery.FeatureInfo = &common;
    }
    NgxInfo(const NgxInfo&) = delete;
};

NVSDK_NGX_PerfQuality_Value quality(DlssMode m) {
    switch (m) {
        case DlssMode::Quality: return NVSDK_NGX_PerfQuality_Value_MaxQuality;
        case DlssMode::Balanced: return NVSDK_NGX_PerfQuality_Value_Balanced;
        case DlssMode::Performance: return NVSDK_NGX_PerfQuality_Value_MaxPerf;
        case DlssMode::UltraPerformance: return NVSDK_NGX_PerfQuality_Value_UltraPerformance;
        case DlssMode::Dlaa: return NVSDK_NGX_PerfQuality_Value_DLAA;
    }
    return NVSDK_NGX_PerfQuality_Value_MaxQuality;
}

NVSDK_NGX_Parameter* P(void* p) { return static_cast<NVSDK_NGX_Parameter*>(p); }

}  // namespace

bool Dlss::compiledIn() { return true; }

std::vector<std::string> Dlss::instanceExtensions(const DlssPaths& paths) {
    NgxInfo info(paths);
    uint32_t n = 0;
    VkExtensionProperties* props = nullptr;
    NVSDK_NGX_Result r = NVSDK_NGX_VULKAN_GetFeatureInstanceExtensionRequirements(&info.discovery, &n, &props);
    std::vector<std::string> out;
    if (NVSDK_NGX_FAILED(r)) {
        logLine("NGX: kebutuhan ekstensi instance tidak bisa dibaca: %s", describe(r).c_str());
        return out;
    }
    for (uint32_t i = 0; props && i < n; i++) out.push_back(props[i].extensionName);
    return out;
}

std::vector<std::string> Dlss::deviceExtensions(const DlssPaths& paths, VkInstance instance, VkPhysicalDevice pd) {
    NgxInfo info(paths);
    uint32_t n = 0;
    VkExtensionProperties* props = nullptr;
    NVSDK_NGX_Result r =
        NVSDK_NGX_VULKAN_GetFeatureDeviceExtensionRequirements(instance, pd, &info.discovery, &n, &props);
    std::vector<std::string> out;
    if (NVSDK_NGX_FAILED(r)) {
        logLine("NGX: kebutuhan ekstensi device tidak bisa dibaca: %s", describe(r).c_str());
        return out;
    }
    for (uint32_t i = 0; props && i < n; i++) out.push_back(props[i].extensionName);
    return out;
}

void Dlss::init(const VkContext& ctx, const DlssPaths& paths) {
    available_ = false;
    device_ = ctx.device;
    if (ctx.info.vendorId != 0x10DE) {
        reason_ = "DLSS hanya berjalan di GPU NVIDIA RTX; GPU aktif: " + ctx.info.name;
        return;
    }
    if (!ctx.ngxExtensionsEnabled()) {
        reason_ = "driver tidak menyediakan ekstensi Vulkan yang diminta DLSS; perbarui driver NVIDIA";
        return;
    }
    NgxInfo info(paths);

    NVSDK_NGX_FeatureRequirement need{};
    NVSDK_NGX_Result r =
        NVSDK_NGX_VULKAN_GetFeatureRequirements(ctx.instance, ctx.physical, &info.discovery, &need);
    if (NVSDK_NGX_SUCCEED(r) && need.FeatureSupported != NVSDK_NGX_FeatureSupportResult_Supported) {
        reason_ = "DLSS tidak didukung sistem ini:";
        if (need.FeatureSupported & NVSDK_NGX_FeatureSupportResult_DriverVersionUnsupported) reason_ += " driver terlalu lama;";
        if (need.FeatureSupported & NVSDK_NGX_FeatureSupportResult_AdapterUnsupported) reason_ += " GPU bukan RTX;";
        if (need.FeatureSupported & NVSDK_NGX_FeatureSupportResult_OSVersionBelowMinimumSupported)
            reason_ += std::string(" butuh Windows ") + need.MinOSVersion + ";";
        if (need.FeatureSupported & NVSDK_NGX_FeatureSupportResult_NotImplemented) reason_ += " fitur tidak tersedia;";
        return;
    }

    r = NVSDK_NGX_VULKAN_Init_with_ProjectID(kProjectId, NVSDK_NGX_ENGINE_TYPE_CUSTOM, kEngineVersion,
                                             info.data.c_str(), ctx.instance, ctx.physical, ctx.device,
                                             vkGetInstanceProcAddr, vkGetDeviceProcAddr, &info.common);
    if (NVSDK_NGX_FAILED(r)) {
        reason_ = "inisialisasi NGX gagal: " + describe(r);
        return;
    }
    initialized_ = true;

    NVSDK_NGX_Parameter* params = nullptr;
    r = NVSDK_NGX_VULKAN_GetCapabilityParameters(&params);
    if (NVSDK_NGX_FAILED(r) || !params) {
        reason_ = "NGX GetCapabilityParameters gagal: " + describe(r);
        return;
    }
    params_ = params;

    int needsDriver = 0, ok = 0;
    unsigned major = 0, minor = 0;
    if (NVSDK_NGX_SUCCEED(params->Get(NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver, &needsDriver)) && needsDriver) {
        params->Get(NVSDK_NGX_Parameter_SuperSampling_MinDriverVersionMajor, &major);
        params->Get(NVSDK_NGX_Parameter_SuperSampling_MinDriverVersionMinor, &minor);
        reason_ = "driver NVIDIA terlalu lama; minimal " + std::to_string(major) + "." + std::to_string(minor);
        return;
    }
    r = params->Get(NVSDK_NGX_Parameter_SuperSampling_Available, &ok);
    if (NVSDK_NGX_FAILED(r) || !ok) {
        int initResult = 0;
        params->Get(NVSDK_NGX_Parameter_SuperSampling_FeatureInitResult, &initResult);
        reason_ = "DLSS tidak tersedia (" + describe(static_cast<NVSDK_NGX_Result>(initResult)) +
                  "); pastikan nvngx_dlss.dll ada di " + paths.dllDir;
        return;
    }
    // Lepaskan VRAM DLSS saat fitur dimatikan; penting untuk laptop 8 GB.
    params->Set(NVSDK_NGX_Parameter_FreeMemOnReleaseFeature, 1);
    available_ = true;
    reason_.clear();
    logLine("DLSS siap dipakai");
}

void Dlss::shutdown() {
    releaseFeature();
    if (params_) NVSDK_NGX_VULKAN_DestroyParameters(P(params_));
    if (initialized_) NVSDK_NGX_VULKAN_Shutdown1(device_);
    params_ = nullptr;
    initialized_ = false;
    available_ = false;
    reason_ = "belum diinisialisasi";
}

bool Dlss::optimalSizes(uint32_t outW, uint32_t outH, DlssMode mode, DlssSizes& out) {
    if (!available_) return false;
    float sharpness = 0;
    NVSDK_NGX_Result r = NGX_DLSS_GET_OPTIMAL_SETTINGS(P(params_), outW, outH, quality(mode), &out.width, &out.height,
                                                       &out.maxWidth, &out.maxHeight, &out.minWidth, &out.minHeight,
                                                       &sharpness);
    if (NVSDK_NGX_FAILED(r)) {
        logLine("DLSS optimal settings gagal: %s", describe(r).c_str());
        return false;
    }
    return out.width > 0 && out.height > 0;  // 0 = mode ini tidak disediakan
}

void Dlss::createFeature(VkCommandBuffer cmd, const DlssSizes& sizes, uint32_t outW, uint32_t outH, DlssMode mode) {
    if (!available_) throw Error("DLSS tidak tersedia: " + reason_);
    releaseFeature();
    NVSDK_NGX_DLSS_Create_Params cp{};
    cp.Feature.InWidth = sizes.width;
    cp.Feature.InHeight = sizes.height;
    cp.Feature.InTargetWidth = outW;
    cp.Feature.InTargetHeight = outH;
    cp.Feature.InPerfQualityValue = quality(mode);
    // Warna Minecraft LDR di ruang gamma, jadi IsHDR = 0. Motion vector beresolusi render dan tanpa jitter.
    cp.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
    NVSDK_NGX_Handle* handle = nullptr;
    NVSDK_NGX_Result r = NGX_VULKAN_CREATE_DLSS_EXT1(device_, cmd, 1, 1, &handle, P(params_), &cp);
    if (NVSDK_NGX_FAILED(r) || !handle) throw Error("pembuatan fitur DLSS gagal: " + describe(r));
    feature_ = handle;
}

void Dlss::releaseFeature() {
    if (feature_) NVSDK_NGX_VULKAN_ReleaseFeature(static_cast<NVSDK_NGX_Handle*>(feature_));
    feature_ = nullptr;
}

void Dlss::evaluate(VkCommandBuffer cmd, const DlssInputs& in) {
    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    auto wrap = [&](const Image& i) {
        return NVSDK_NGX_Create_ImageView_Resource_VK(i.view, i.handle, range, i.format, i.width, i.height, false);
    };
    NVSDK_NGX_Resource_VK color = wrap(*in.color), depth = wrap(*in.depth), motion = wrap(*in.motion);
    NVSDK_NGX_Resource_VK output = NVSDK_NGX_Create_ImageView_Resource_VK(
        in.outputView, in.output, range, in.outputFormat, in.outputWidth, in.outputHeight, true);

    NVSDK_NGX_VK_DLSS_Eval_Params ep{};
    ep.Feature.pInColor = &color;
    ep.Feature.pInOutput = &output;
    ep.pInDepth = &depth;
    ep.pInMotionVectors = &motion;
    ep.InJitterOffsetX = in.jitterX;
    ep.InJitterOffsetY = in.jitterY;
    ep.InRenderSubrectDimensions = {in.renderWidth, in.renderHeight};
    ep.InReset = in.reset ? 1 : 0;
    ep.InMVScaleX = 1.0f;
    ep.InMVScaleY = 1.0f;
    ep.InFrameTimeDeltaInMsec = in.frameMs;
    NVSDK_NGX_Result r =
        NGX_VULKAN_EVALUATE_DLSS_EXT(cmd, static_cast<NVSDK_NGX_Handle*>(feature_), P(params_), &ep);
    if (NVSDK_NGX_FAILED(r)) throw Error("evaluasi DLSS gagal: " + describe(r));
}

uint64_t Dlss::vramBytes() {
    unsigned long long bytes = 0;
    if (params_ && NVSDK_NGX_FAILED(NGX_DLSS_GET_STATS(P(params_), &bytes))) return 0;
    return bytes;
}

#else  // tanpa NGX SDK

bool Dlss::compiledIn() { return false; }
std::vector<std::string> Dlss::instanceExtensions(const DlssPaths&) { return {}; }
std::vector<std::string> Dlss::deviceExtensions(const DlssPaths&, VkInstance, VkPhysicalDevice) { return {}; }
void Dlss::init(const VkContext&, const DlssPaths&) {
    available_ = false;
    reason_ = "library native ini dibuat tanpa NVIDIA DLSS SDK";
}
void Dlss::shutdown() {}
bool Dlss::optimalSizes(uint32_t, uint32_t, DlssMode, DlssSizes&) { return false; }
void Dlss::createFeature(VkCommandBuffer, const DlssSizes&, uint32_t, uint32_t, DlssMode) { throw Error(reason_); }
void Dlss::releaseFeature() {}
void Dlss::evaluate(VkCommandBuffer, const DlssInputs&) { throw Error(reason_); }
uint64_t Dlss::vramBytes() { return 0; }

#endif

}  // namespace rb
