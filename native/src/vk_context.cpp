#include "vk_context.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <set>

namespace rb {

namespace {

std::atomic<int> g_validationErrors{0};

VKAPI_ATTR VkBool32 VKAPI_CALL onValidation(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                            VkDebugUtilsMessageTypeFlagsEXT,
                                            const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) g_validationErrors++;
    logLine("[validasi] %s", data->pMessage);
    return VK_FALSE;
}

std::set<std::string> deviceExtensionNames(VkPhysicalDevice pd) {
    uint32_t n = 0;
    vkEnumerateDeviceExtensionProperties(pd, nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> props(n);
    vkEnumerateDeviceExtensionProperties(pd, nullptr, &n, props.data());
    std::set<std::string> out;
    for (auto& p : props) out.insert(p.extensionName);
    return out;
}

const std::vector<const char*> kMemoryExtensions = {
#ifdef _WIN32
    VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME,
#else
    VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME,
#endif
};
const std::vector<const char*> kSemaphoreExtensions = {
#ifdef _WIN32
    VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME,
#else
    VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME,
#endif
};
const std::vector<const char*> kRayExtensions = {
    VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
    VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME,
    VK_KHR_RAY_QUERY_EXTENSION_NAME,
};

bool hasAll(const std::set<std::string>& have, const std::vector<const char*>& want, std::vector<std::string>* missing) {
    bool ok = true;
    for (auto* w : want) {
        if (!have.count(w)) {
            ok = false;
            if (missing) missing->push_back(w);
        }
    }
    return ok;
}

}  // namespace

int VkContext::validationErrors() { return g_validationErrors.load(); }

void VkContext::create(const GlApi& gl, const ContextOptions& options) {
    if (volkInitialize() != VK_SUCCESS) {
        throw Error("loader Vulkan (vulkan-1) tidak ditemukan; perbarui driver GPU");
    }

    uint32_t loaderVersion = volkGetInstanceVersion();
    if (loaderVersion < VK_API_VERSION_1_2) throw Error("loader Vulkan terlalu lama; butuh Vulkan 1.2");

    // ---- instance ----
    uint32_t n = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> available(n);
    vkEnumerateInstanceExtensionProperties(nullptr, &n, available.data());
    auto instanceHas = [&](const std::string& name) {
        return std::any_of(available.begin(), available.end(), [&](auto& e) { return name == e.extensionName; });
    };

    std::vector<const char*> instanceExt;
    bool ngxInstance = !options.instanceExtensions.empty() || bool(options.deviceExtensions);
    for (auto& e : options.instanceExtensions) {
        if (instanceHas(e)) {
            instanceExt.push_back(e.c_str());
        } else {
            logLine("ekstensi instance untuk NGX tidak ada: %s", e.c_str());
            ngxInstance = false;
        }
    }
    std::vector<const char*> layers;
    if (options.validation) {
        uint32_t ln = 0;
        vkEnumerateInstanceLayerProperties(&ln, nullptr);
        std::vector<VkLayerProperties> lp(ln);
        vkEnumerateInstanceLayerProperties(&ln, lp.data());
        bool found = std::any_of(lp.begin(), lp.end(),
                                 [](auto& l) { return !strcmp(l.layerName, "VK_LAYER_KHRONOS_validation"); });
        if (found && instanceHas(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
            layers.push_back("VK_LAYER_KHRONOS_validation");
            instanceExt.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        } else {
            logLine("validation layer tidak terpasang, dilewati");
        }
    }

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Raybridge";
    app.pEngineName = "Minecraft Java";
    app.apiVersion = std::min(loaderVersion, uint32_t(VK_API_VERSION_1_3));
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = uint32_t(instanceExt.size());
    ici.ppEnabledExtensionNames = instanceExt.data();
    ici.enabledLayerCount = uint32_t(layers.size());
    ici.ppEnabledLayerNames = layers.data();
    vkCheck(vkCreateInstance(&ici, nullptr, &instance), "vkCreateInstance");
    volkLoadInstanceOnly(instance);

    if (!layers.empty()) {
        VkDebugUtilsMessengerCreateInfoEXT mi{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        mi.messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT;
        mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
        mi.pfnUserCallback = onValidation;
        vkCreateDebugUtilsMessengerEXT(instance, &mi, nullptr, &messenger_);
    }

    // ---- pilih GPU yang sama dengan OpenGL ----
    vkCheck(vkEnumeratePhysicalDevices(instance, &n, nullptr), "vkEnumeratePhysicalDevices");
    std::vector<VkPhysicalDevice> devices(n);
    vkEnumeratePhysicalDevices(instance, &n, devices.data());
    std::string seen;
    for (auto pd : devices) {
        VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
        VkPhysicalDeviceDriverProperties drv{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES, &id};
        VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &drv};
        vkGetPhysicalDeviceProperties2(pd, &props);
        seen += std::string(seen.empty() ? "" : ", ") + props.properties.deviceName;
        bool uuid = gl.hasDeviceUuid && !memcmp(id.deviceUUID, gl.deviceUuid.data(), 16);
        bool luid = gl.hasLuid && id.deviceLUIDValid && !memcmp(id.deviceLUID, gl.deviceLuid.data(), 8);
        if (!uuid && !luid) continue;
        physical = pd;
        info.name = props.properties.deviceName;
        info.driver = std::string(drv.driverName) + " " + drv.driverInfo;
        info.vendorId = props.properties.vendorID;
        info.apiVersion = props.properties.apiVersion;
        info.matchesGl = true;
        timestampPeriod = props.properties.limits.timestampPeriod;
        break;
    }
    if (!physical) {
        throw Error("tidak ada GPU Vulkan yang sama dengan GPU OpenGL (" + gl.renderer + "); GPU Vulkan: " + seen);
    }
    if (info.apiVersion < VK_API_VERSION_1_2) throw Error("driver GPU hanya mendukung Vulkan di bawah 1.2");

    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(physical, &mem);
    for (uint32_t i = 0; i < mem.memoryHeapCount; i++) {
        if (mem.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
            info.deviceLocalBytes = std::max<uint64_t>(info.deviceLocalBytes, mem.memoryHeaps[i].size);
        }
    }

    // ---- fitur device ----
    auto have = deviceExtensionNames(physical);
    info.externalMemory = hasAll(have, kMemoryExtensions, &info.missing) && gl.hasMemoryObject;
    if (!gl.hasMemoryObject) info.missing.push_back("GL_EXT_memory_object");
    info.externalSemaphore = hasAll(have, kSemaphoreExtensions, nullptr) && gl.hasSemaphore;
    bool rayExt = hasAll(have, kRayExtensions, &info.missing);

    VkPhysicalDeviceRayQueryFeaturesKHR rq{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR, &rq};
    VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    if (rayExt) v12.pNext = &as;
    VkPhysicalDeviceFeatures2 supported{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &v12};
    vkGetPhysicalDeviceFeatures2(physical, &supported);
    info.rayQuery = rayExt && rq.rayQuery && as.accelerationStructure && v12.bufferDeviceAddress;
    if (!supported.features.shaderStorageImageExtendedFormats) {
        throw Error("GPU tidak mendukung format storage image yang dibutuhkan");
    }

    // ---- queue ----
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, nullptr);
    std::vector<VkQueueFamilyProperties> families(n);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, families.data());
    uint32_t family = UINT32_MAX;
    for (uint32_t i = 0; i < n; i++) {
        VkQueueFlags need = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
        if ((families[i].queueFlags & need) == need) {
            family = i;
            break;
        }
    }
    if (family == UINT32_MAX) throw Error("tidak ada queue graphics+compute");
    queueFamily = family;
    if (families[family].timestampValidBits == 0) timestampPeriod = 0.0f;

    // ---- device ----
    std::vector<std::string> names;
    auto add = [&](const std::string& e) {
        if (std::find(names.begin(), names.end(), e) == names.end()) names.push_back(e);
    };
    if (info.externalMemory) for (auto* e : kMemoryExtensions) add(e);
    if (info.externalSemaphore) for (auto* e : kSemaphoreExtensions) add(e);
    if (info.rayQuery) for (auto* e : kRayExtensions) add(e);
    ngxExtensions_ = false;
    if (ngxInstance && options.deviceExtensions) {
        std::vector<std::string> want = options.deviceExtensions(instance, physical);
        ngxExtensions_ = !want.empty();
        for (auto& e : want) {
            // Sudah tercakup fitur inti Vulkan 1.2 dan tidak boleh diaktifkan bersamaan.
            if (e == "VK_EXT_buffer_device_address") continue;
            if (have.count(e)) {
                add(e);
            } else {
                logLine("ekstensi device untuk NGX tidak ada: %s", e.c_str());
                ngxExtensions_ = false;
            }
        }
    }
    std::vector<const char*> ext;
    for (auto& e : names) ext.push_back(e.c_str());

    VkPhysicalDeviceRayQueryFeaturesKHR rqOn{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    rqOn.rayQuery = VK_TRUE;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR asOn{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR, &rqOn};
    asOn.accelerationStructure = VK_TRUE;
    VkPhysicalDeviceVulkan12Features v12On{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    v12On.bufferDeviceAddress = v12.bufferDeviceAddress;
    v12On.timelineSemaphore = v12.timelineSemaphore;
    v12On.descriptorIndexing = v12.descriptorIndexing;
    v12On.shaderFloat16 = v12.shaderFloat16;  // dipakai jaringan DLSS bila tersedia
    if (info.rayQuery) v12On.pNext = &asOn;
    VkPhysicalDeviceFeatures2 on{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &v12On};
    on.features.shaderStorageImageExtendedFormats = VK_TRUE;
    on.features.shaderStorageImageWriteWithoutFormat = supported.features.shaderStorageImageWriteWithoutFormat;
    on.features.shaderStorageImageReadWithoutFormat = supported.features.shaderStorageImageReadWithoutFormat;
    on.features.shaderInt16 = supported.features.shaderInt16;
    on.features.shaderInt64 = supported.features.shaderInt64;

    float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &on};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = uint32_t(ext.size());
    dci.ppEnabledExtensionNames = ext.data();
    vkCheck(vkCreateDevice(physical, &dci, nullptr, &device), "vkCreateDevice");
    volkLoadDevice(device);
    vkGetDeviceQueue(device, family, 0, &queue);

    if (info.rayQuery) {
        VkPhysicalDeviceAccelerationStructurePropertiesKHR asProps{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
        VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &asProps};
        vkGetPhysicalDeviceProperties2(physical, &p2);
        scratchAlignment = std::max(1u, asProps.minAccelerationStructureScratchOffsetAlignment);
    }

    VmaVulkanFunctions fns{};
    fns.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    fns.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo aci{};
    aci.instance = instance;
    aci.physicalDevice = physical;
    aci.device = device;
    aci.pVulkanFunctions = &fns;
    aci.vulkanApiVersion = VK_API_VERSION_1_2;
    if (v12.bufferDeviceAddress) aci.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    vkCheck(vmaCreateAllocator(&aci, &vma), "vmaCreateAllocator");

    logLine("GPU: %s | %s | Vulkan %u.%u | VRAM %.1f GB", info.name.c_str(), info.driver.c_str(),
         VK_API_VERSION_MAJOR(info.apiVersion), VK_API_VERSION_MINOR(info.apiVersion),
         double(info.deviceLocalBytes) / (1 << 30));
    logLine("memori bersama: %d | semaphore bersama: %d | ray query: %d | ekstensi NGX: %d", info.externalMemory,
         info.externalSemaphore, info.rayQuery, ngxExtensions_);
}

void VkContext::destroy() {
    if (device) vkDeviceWaitIdle(device);
    if (vma) vmaDestroyAllocator(vma);
    if (device) vkDestroyDevice(device, nullptr);
    if (messenger_) vkDestroyDebugUtilsMessengerEXT(instance, messenger_, nullptr);
    if (instance) vkDestroyInstance(instance, nullptr);
    vma = VK_NULL_HANDLE;
    device = VK_NULL_HANDLE;
    messenger_ = VK_NULL_HANDLE;
    instance = VK_NULL_HANDLE;
    physical = VK_NULL_HANDLE;
    queue = VK_NULL_HANDLE;
    info = {};
}

uint32_t VkContext::memoryType(uint32_t bits, VkMemoryPropertyFlags flags) const {
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(physical, &mem);
    for (uint32_t i = 0; i < mem.memoryTypeCount; i++) {
        if ((bits & (1u << i)) && (mem.memoryTypes[i].propertyFlags & flags) == flags) return i;
    }
    throw Error("tipe memori Vulkan yang cocok tidak ditemukan");
}

Buffer Buffer::create(const VkContext& ctx, VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible,
                      VkDeviceSize alignment) {
    Buffer b;
    b.size = std::max<VkDeviceSize>(size, 16);
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = b.size;
    ci.usage = usage;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO;
    if (hostVisible) {
        ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    }
    VmaAllocationInfo out{};
    VkResult r = alignment ? vmaCreateBufferWithAlignment(ctx.vma, &ci, &ai, alignment, &b.handle, &b.allocation, &out)
                           : vmaCreateBuffer(ctx.vma, &ci, &ai, &b.handle, &b.allocation, &out);
    vkCheck(r, "vmaCreateBuffer");
    b.mapped = out.pMappedData;
    if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
        VkBufferDeviceAddressInfo dai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
        dai.buffer = b.handle;
        b.address = vkGetBufferDeviceAddress(ctx.device, &dai);
    }
    return b;
}

void Buffer::destroy(const VkContext& ctx) {
    if (handle) vmaDestroyBuffer(ctx.vma, handle, allocation);
    *this = {};
}

VkImageView createView(const VkContext& ctx, VkImage image, VkFormat format) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkImageView view;
    vkCheck(vkCreateImageView(ctx.device, &vi, nullptr, &view), "vkCreateImageView");
    return view;
}

Image Image::create(const VkContext& ctx, VkFormat format, uint32_t w, uint32_t h, VkImageUsageFlags usage) {
    Image img;
    img.format = format;
    img.width = w;
    img.height = h;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = format;
    ci.extent = {w, h, 1};
    ci.mipLevels = 1;
    ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.usage = usage;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vkCheck(vmaCreateImage(ctx.vma, &ci, &ai, &img.handle, &img.allocation, nullptr), "vmaCreateImage");
    img.view = createView(ctx, img.handle, format);
    return img;
}

void Image::destroy(const VkContext& ctx) {
    if (view) vkDestroyImageView(ctx.device, view, nullptr);
    if (handle) vmaDestroyImage(ctx.vma, handle, allocation);
    *this = {};
}

}  // namespace rb
