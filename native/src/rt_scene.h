#pragma once
#include <memory>
#include <unordered_map>

#include "vk_context.h"

namespace rb {

// Satu persegi panjang dari mesher Java, 16 byte, koordinat dalam 1/16 blok relatif section.
struct PackedQuad {
    uint16_t origin[3];
    uint16_t sizeU, sizeV;
    uint16_t face;      // urutan net.minecraft.core.Direction
    uint32_t material;  // 0xAARRGGBB, AA = emisi 0..15
};
static_assert(sizeof(PackedQuad) == 16, "tata letak PackedQuad berubah");

struct SectionPos {
    int32_t x, y, z;
    bool operator==(const SectionPos& o) const { return x == o.x && y == o.y && z == o.z; }
};
struct SectionPosHash {
    size_t operator()(const SectionPos& p) const {
        uint64_t h = uint64_t(uint32_t(p.x)) * 0x9E3779B97F4A7C15ull;
        h ^= uint64_t(uint32_t(p.y)) * 0xC2B2AE3D27D4EB4Full + (h << 6) + (h >> 2);
        h ^= uint64_t(uint32_t(p.z)) * 0x165667B19E3779F9ull + (h << 6) + (h >> 2);
        return size_t(h);
    }
};

// Struktur akselerasi dunia: satu BLAS per section per lapisan, digabung dalam satu TLAS.
class RtScene {
public:
    static constexpr int kLayers = 3;  // solid, daun, air
    static constexpr uint32_t kMaxQuads = 65535;

    void init(const VkContext& ctx);
    void destroy(const VkContext& ctx);

    // counts = jumlah quad per lapisan, quad tersusun berurutan. lights[i] = sky | block << 4.
    void setSection(SectionPos pos, const PackedQuad* quads, const uint8_t* lights, const uint32_t counts[kLayers]);
    void removeSection(SectionPos pos);
    void clear();

    // Merekam pembangunan BLAS yang tertunda (dibatasi) dan TLAS bila perlu.
    void record(const VkContext& ctx, VkCommandBuffer cmd, uint64_t frame, SectionPos anchor, uint32_t maxBuilds);
    void collectGarbage(const VkContext& ctx, uint64_t completedFrame);

    bool ready() const { return tlas_.handle != VK_NULL_HANDLE; }
    VkAccelerationStructureKHR tlas() const { return tlas_.handle; }
    const Buffer& table() const { return table_; }
    size_t sectionCount() const { return sections_.size(); }
    size_t pendingCount() const { return pending_.size(); }
    uint64_t triangleCount() const { return triangles_; }
    uint64_t accelBytes() const { return accelBytes_; }

private:
    struct Accel {
        VkAccelerationStructureKHR handle = VK_NULL_HANDLE;
        VkDeviceAddress address = 0;
        Buffer storage;
    };
    struct Layer {
        Accel blas;
        Buffer materials;
        uint32_t quads = 0;
    };
    struct Section {
        std::array<Layer, kLayers> layers;
    };
    struct Upload {
        std::vector<PackedQuad> quads;
        std::vector<uint8_t> lights;
        std::array<uint32_t, kLayers> counts{};
    };
    struct Garbage {
        uint64_t frame;
        std::vector<Accel> accels;
        std::vector<Buffer> buffers;
    };

    void retire(Section& s, Garbage& g);
    void buildLayer(const VkContext& ctx, VkCommandBuffer cmd, const Upload& up, int layer, uint32_t first, Layer& out,
                    Garbage& temp);
    void buildTlas(const VkContext& ctx, VkCommandBuffer cmd, SectionPos anchor, Garbage& temp);
    Accel createAccel(const VkContext& ctx, VkAccelerationStructureTypeKHR type, VkDeviceSize size);
    static void destroyAccel(const VkContext& ctx, Accel& a);

    std::unordered_map<SectionPos, Section, SectionPosHash> sections_;
    std::unordered_map<SectionPos, Upload, SectionPosHash> pending_;
    std::vector<SectionPos> pendingOrder_;
    std::vector<SectionPos> removals_;
    std::vector<Garbage> garbage_;
    Buffer quadIndices_;
    Buffer table_;  // alamat material per instance; dibuat baru setiap TLAS dibangun
    Accel tlas_;
    VkDeviceSize tlasCapacity_ = 0;
    bool tlasDirty_ = true;
    bool clearRequested_ = false;
    SectionPos anchor_{INT32_MAX, 0, 0};
    uint64_t triangles_ = 0;
    uint64_t accelBytes_ = 0;
};

}  // namespace rb
