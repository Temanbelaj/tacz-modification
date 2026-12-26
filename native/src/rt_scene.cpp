#include "rt_scene.h"

#include <algorithm>
#include <cstring>

namespace rb {

namespace {

constexpr VkBufferUsageFlags kInputUsage =
    VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

void expandQuad(const PackedQuad& q, float* v) {
    // Sumbu U dan V tiap arah: atas/bawah = X,Z; utara/selatan = X,Y; barat/timur = Z,Y.
    const int uAxis = q.face >= 4 ? 2 : 0;
    const int vAxis = q.face < 2 ? 2 : 1;
    float o[3] = {q.origin[0] / 16.0f, q.origin[1] / 16.0f, q.origin[2] / 16.0f};
    const float su = q.sizeU / 16.0f, sv = q.sizeV / 16.0f;
    const float corners[4][2] = {{0, 0}, {su, 0}, {su, sv}, {0, sv}};
    for (int i = 0; i < 4; i++) {
        float p[3] = {o[0], o[1], o[2]};
        p[uAxis] += corners[i][0];
        p[vAxis] += corners[i][1];
        std::memcpy(v + i * 3, p, sizeof p);
    }
}

void accelBarrier(VkCommandBuffer cmd, VkPipelineStageFlags src, VkAccessFlags srcAccess, VkPipelineStageFlags dst,
                  VkAccessFlags dstAccess) {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, src, dst, 0, 1, &b, 0, nullptr, 0, nullptr);
}

}  // namespace

void RtScene::init(const VkContext& ctx) {
    quadIndices_ = Buffer::create(ctx, VkDeviceSize(kMaxQuads) * 6 * 4, kInputUsage, true);
    auto* idx = static_cast<uint32_t*>(quadIndices_.mapped);
    for (uint32_t i = 0; i < kMaxQuads; i++) {
        const uint32_t b = i * 4;
        const uint32_t tri[6] = {b, b + 1, b + 2, b, b + 2, b + 3};
        std::memcpy(idx + i * 6, tri, sizeof tri);
    }
    vmaFlushAllocation(ctx.vma, quadIndices_.allocation, 0, VK_WHOLE_SIZE);
}

void RtScene::destroy(const VkContext& ctx) {
    Garbage g{0, {}, {}};
    for (auto& [pos, s] : sections_) retire(s, g);
    garbage_.push_back(std::move(g));
    collectGarbage(ctx, UINT64_MAX);
    destroyAccel(ctx, tlas_);
    table_.destroy(ctx);
    quadIndices_.destroy(ctx);
    sections_.clear();
    pending_.clear();
    pendingOrder_.clear();
    removals_.clear();
    tlasCapacity_ = 0;
    tlasDirty_ = true;
    triangles_ = 0;
    accelBytes_ = 0;
}

void RtScene::setSection(SectionPos pos, const PackedQuad* quads, const uint8_t* lights,
                         const uint32_t counts[kLayers]) {
    const uint64_t total = uint64_t(counts[0]) + counts[1] + counts[2];
    if (total == 0) {
        removeSection(pos);
        return;
    }
    for (int l = 0; l < kLayers; l++) {
        if (counts[l] > kMaxQuads) throw Error("section punya terlalu banyak quad");
    }
    for (uint64_t i = 0; i < total; i++) {
        if (quads[i].face > 5) throw Error("arah quad tidak valid");
    }
    Upload up;
    up.quads.assign(quads, quads + total);
    up.lights.assign(lights, lights + total);
    std::copy(counts, counts + kLayers, up.counts.begin());
    removals_.erase(std::remove(removals_.begin(), removals_.end(), pos), removals_.end());
    if (pending_.insert_or_assign(pos, std::move(up)).second) pendingOrder_.push_back(pos);
}

void RtScene::removeSection(SectionPos pos) {
    if (pending_.erase(pos)) {
        pendingOrder_.erase(std::remove(pendingOrder_.begin(), pendingOrder_.end(), pos), pendingOrder_.end());
    }
    if (sections_.count(pos)) removals_.push_back(pos);
}

void RtScene::clear() {
    pending_.clear();
    pendingOrder_.clear();
    removals_.clear();
    clearRequested_ = true;
}

void RtScene::retire(Section& s, Garbage& g) {
    for (auto& l : s.layers) {
        triangles_ -= uint64_t(l.quads) * 2;
        accelBytes_ -= l.blas.storage.size;
        if (l.blas.handle) g.accels.push_back(l.blas);
        if (l.materials.handle) g.buffers.push_back(l.materials);
        l = {};
    }
}

RtScene::Accel RtScene::createAccel(const VkContext& ctx, VkAccelerationStructureTypeKHR type, VkDeviceSize size) {
    Accel a;
    a.storage = Buffer::create(
        ctx, size, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        false);
    VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    ci.buffer = a.storage.handle;
    ci.size = size;
    ci.type = type;
    VkResult r = vkCreateAccelerationStructureKHR(ctx.device, &ci, nullptr, &a.handle);
    if (r != VK_SUCCESS) {
        a.storage.destroy(ctx);
        vkCheck(r, "vkCreateAccelerationStructureKHR");
    }
    VkAccelerationStructureDeviceAddressInfoKHR ai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
    ai.accelerationStructure = a.handle;
    a.address = vkGetAccelerationStructureDeviceAddressKHR(ctx.device, &ai);
    return a;
}

void RtScene::destroyAccel(const VkContext& ctx, Accel& a) {
    if (a.handle) vkDestroyAccelerationStructureKHR(ctx.device, a.handle, nullptr);
    a.storage.destroy(ctx);
    a = {};
}

void RtScene::buildLayer(const VkContext& ctx, VkCommandBuffer cmd, const Upload& up, int layer, uint32_t first,
                         Layer& out, Garbage& temp) {
    const uint32_t n = up.counts[size_t(layer)];
    if (n == 0) return;

    Buffer vertices = Buffer::create(ctx, VkDeviceSize(n) * 4 * 12, kInputUsage, true);
    temp.buffers.push_back(vertices);
    out.materials = Buffer::create(
        ctx, VkDeviceSize(n) * 8, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, true);
    auto* v = static_cast<float*>(vertices.mapped);
    auto* m = static_cast<uint32_t*>(out.materials.mapped);
    for (uint32_t i = 0; i < n; i++) {
        const PackedQuad& q = up.quads[first + i];
        expandQuad(q, v + size_t(i) * 12);
        m[i * 2] = (q.material & 0x0FFFFFFFu) | uint32_t(layer) << 28;
        m[i * 2 + 1] = up.lights[first + i] | uint32_t(q.face) << 8;
    }
    vmaFlushAllocation(ctx.vma, vertices.allocation, 0, VK_WHOLE_SIZE);
    vmaFlushAllocation(ctx.vma, out.materials.allocation, 0, VK_WHOLE_SIZE);

    VkAccelerationStructureGeometryKHR geo{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    geo.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    geo.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    auto& tri = geo.geometry.triangles;
    tri.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    tri.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    tri.vertexData.deviceAddress = vertices.address;
    tri.vertexStride = 12;
    tri.maxVertex = n * 4 - 1;
    tri.indexType = VK_INDEX_TYPE_UINT32;
    tri.indexData.deviceAddress = quadIndices_.address;

    VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
    bi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    bi.geometryCount = 1;
    bi.pGeometries = &geo;
    const uint32_t prims = n * 2;
    VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    vkGetAccelerationStructureBuildSizesKHR(ctx.device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &prims,
                                            &sizes);
    out.blas = createAccel(ctx, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, sizes.accelerationStructureSize);
    out.quads = n;
    triangles_ += prims;
    accelBytes_ += out.blas.storage.size;

    Buffer scratch = Buffer::create(ctx, sizes.buildScratchSize,
                                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                    false, ctx.scratchAlignment);
    temp.buffers.push_back(scratch);
    bi.dstAccelerationStructure = out.blas.handle;
    bi.scratchData.deviceAddress = scratch.address;
    VkAccelerationStructureBuildRangeInfoKHR range{prims, 0, 0, 0};
    const VkAccelerationStructureBuildRangeInfoKHR* ranges = &range;
    vkCmdBuildAccelerationStructuresKHR(cmd, 1, &bi, &ranges);
}

void RtScene::buildTlas(const VkContext& ctx, VkCommandBuffer cmd, SectionPos anchor, Garbage& temp) {
    uint32_t count = 0;
    for (auto& [pos, s] : sections_) {
        for (auto& l : s.layers) count += l.blas.handle ? 1 : 0;
    }
    Buffer instances = Buffer::create(ctx, sizeof(VkAccelerationStructureInstanceKHR) * std::max(count, 1u),
                                      kInputUsage, true, 16);
    temp.buffers.push_back(instances);
    if (table_.handle) temp.buffers.push_back(table_);
    table_ = Buffer::create(ctx, sizeof(uint64_t) * std::max(count, 1u), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);

    static const uint32_t kMask[kLayers] = {0x01, 0x02, 0x04};
    auto* inst = static_cast<VkAccelerationStructureInstanceKHR*>(instances.mapped);
    auto* table = static_cast<uint64_t*>(table_.mapped);
    uint32_t i = 0;
    for (auto& [pos, s] : sections_) {
        for (int l = 0; l < kLayers; l++) {
            const Layer& layer = s.layers[size_t(l)];
            if (!layer.blas.handle) continue;
            VkAccelerationStructureInstanceKHR k{};
            k.transform.matrix[0][0] = k.transform.matrix[1][1] = k.transform.matrix[2][2] = 1.0f;
            k.transform.matrix[0][3] = float((pos.x - anchor.x) * 16);
            k.transform.matrix[1][3] = float((pos.y - anchor.y) * 16);
            k.transform.matrix[2][3] = float((pos.z - anchor.z) * 16);
            k.instanceCustomIndex = i & 0xFFFFFFu;
            k.mask = kMask[l] & 0xFFu;
            k.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
            k.accelerationStructureReference = layer.blas.address;
            std::memcpy(&inst[i], &k, sizeof k);
            table[i] = layer.materials.address;
            i++;
        }
    }
    vmaFlushAllocation(ctx.vma, instances.allocation, 0, VK_WHOLE_SIZE);
    vmaFlushAllocation(ctx.vma, table_.allocation, 0, VK_WHOLE_SIZE);

    VkAccelerationStructureGeometryKHR geo{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    geo.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    geo.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    geo.geometry.instances.data.deviceAddress = instances.address;
    VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
    bi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    bi.geometryCount = 1;
    bi.pGeometries = &geo;
    VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    vkGetAccelerationStructureBuildSizesKHR(ctx.device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &count,
                                            &sizes);
    if (!tlas_.handle || sizes.accelerationStructureSize > tlasCapacity_) {
        if (tlas_.handle) temp.accels.push_back(tlas_);
        tlasCapacity_ = sizes.accelerationStructureSize + sizes.accelerationStructureSize / 2;
        tlas_ = createAccel(ctx, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, tlasCapacity_);
    }
    Buffer scratch = Buffer::create(ctx, sizes.buildScratchSize,
                                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                    false, ctx.scratchAlignment);
    temp.buffers.push_back(scratch);

    // Tunggu BLAS selesai dibangun, dan frame sebelumnya selesai membaca TLAS yang sama.
    accelBarrier(cmd, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                 VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                 VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR);
    bi.dstAccelerationStructure = tlas_.handle;
    bi.scratchData.deviceAddress = scratch.address;
    VkAccelerationStructureBuildRangeInfoKHR range{count, 0, 0, 0};
    const VkAccelerationStructureBuildRangeInfoKHR* ranges = &range;
    vkCmdBuildAccelerationStructuresKHR(cmd, 1, &bi, &ranges);
    accelBarrier(cmd, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                 VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                 VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
}

void RtScene::record(const VkContext& ctx, VkCommandBuffer cmd, uint64_t frame, SectionPos anchor,
                     uint32_t maxBuilds) {
    Garbage temp{frame, {}, {}};
    auto keepTemp = [&] {
        if (!temp.accels.empty() || !temp.buffers.empty()) garbage_.push_back(std::move(temp));
    };
    try {
        if (clearRequested_) {
            for (auto& [pos, s] : sections_) retire(s, temp);
            sections_.clear();
            clearRequested_ = false;
            tlasDirty_ = true;
        }
        for (auto& pos : removals_) {
            auto it = sections_.find(pos);
            if (it == sections_.end()) continue;
            retire(it->second, temp);
            sections_.erase(it);
            tlasDirty_ = true;
        }
        removals_.clear();

        const size_t builds = std::min<size_t>(pendingOrder_.size(), maxBuilds);
        for (size_t i = 0; i < builds; i++) {
            const SectionPos pos = pendingOrder_[i];
            const Upload up = std::move(pending_.at(pos));
            pending_.erase(pos);
            Section& s = sections_[pos];
            retire(s, temp);
            uint32_t first = 0;
            for (int l = 0; l < kLayers; l++) {
                buildLayer(ctx, cmd, up, l, first, s.layers[size_t(l)], temp);
                first += up.counts[size_t(l)];
            }
            tlasDirty_ = true;
        }
        pendingOrder_.erase(pendingOrder_.begin(), pendingOrder_.begin() + std::ptrdiff_t(builds));

        if (tlasDirty_ || !(anchor == anchor_)) {
            buildTlas(ctx, cmd, anchor, temp);
            anchor_ = anchor;
            tlasDirty_ = false;
        }
    } catch (...) {
        keepTemp();
        throw;
    }
    keepTemp();
}

void RtScene::collectGarbage(const VkContext& ctx, uint64_t completedFrame) {
    for (auto it = garbage_.begin(); it != garbage_.end();) {
        if (it->frame <= completedFrame) {
            for (auto& a : it->accels) destroyAccel(ctx, a);
            for (auto& b : it->buffers) b.destroy(ctx);
            it = garbage_.erase(it);
        } else {
            ++it;
        }
    }
}

}  // namespace rb
