// CyDNA — Deterministic little-endian binary codec for .cydna and .cydnapack.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/io/DnaCodec.h"

#include "cydna/core/Hash.h"
#include "cydna/core/Version.h"

#include <cstring>
#include <fstream>

namespace cydna {

namespace {

inline constexpr cysokl::u8 kDnaMagic[8] = {'C', 'Y', 'D', 'N', 'A', 0, 0, 0};
inline constexpr cysokl::u8 kPackMagic[8] = {'C', 'Y', 'D', 'N', 'A', 'P', 'C', 'K'};
inline constexpr cysokl::u32 kMaxStringBytes = 1u << 20;   // 1 MiB safety cap
inline constexpr cysokl::u32 kMaxArrayItems = 1u << 24;    // 16M elements safety cap

class ByteWriter {
public:
    explicit ByteWriter(std::vector<cysokl::u8>& out) : out_(out) {}

    void writeBytes(const void* data, std::size_t size) {
        const auto* p = static_cast<const cysokl::u8*>(data);
        out_.insert(out_.end(), p, p + size);
    }
    void writeU8(cysokl::u8 v) { out_.push_back(v); }
    void writeU16(cysokl::u16 v) {
        cysokl::u8 b[2] = {static_cast<cysokl::u8>(v & 0xFFu), static_cast<cysokl::u8>((v >> 8) & 0xFFu)};
        writeBytes(b, 2);
    }
    void writeU32(cysokl::u32 v) {
        cysokl::u8 b[4] = {static_cast<cysokl::u8>(v & 0xFFu), static_cast<cysokl::u8>((v >> 8) & 0xFFu),
                           static_cast<cysokl::u8>((v >> 16) & 0xFFu), static_cast<cysokl::u8>((v >> 24) & 0xFFu)};
        writeBytes(b, 4);
    }
    void writeI32(cysokl::i32 v) { writeU32(static_cast<cysokl::u32>(v)); }
    void writeU64(cysokl::u64 v) {
        writeU32(static_cast<cysokl::u32>(v & 0xFFFFFFFFull));
        writeU32(static_cast<cysokl::u32>((v >> 32) & 0xFFFFFFFFull));
    }
    void writeF32(float v) {
        cysokl::u32 bits = 0;
        std::memcpy(&bits, &v, 4);
        writeU32(bits);
    }
    void writeVec2(const cyskalyr::Vec2& v) {
        writeF32(v.x);
        writeF32(v.y);
    }
    void writeVec3(const cyskalyr::Vec3& v) {
        writeF32(v.x);
        writeF32(v.y);
        writeF32(v.z);
    }
    void writeQuat(const cyskalyr::Quat& q) {
        writeF32(q.x);
        writeF32(q.y);
        writeF32(q.z);
        writeF32(q.w);
    }
    void writeString(const std::string& s) {
        writeU32(static_cast<cysokl::u32>(s.size()));
        if (!s.empty()) {
            writeBytes(s.data(), s.size());
        }
    }

private:
    std::vector<cysokl::u8>& out_;
};

class ByteReader {
public:
    explicit ByteReader(std::span<const cysokl::u8> in) : in_(in) {}

    bool readBytes(void* dst, std::size_t size) {
        if (pos_ + size > in_.size()) return false;
        if (size > 0) std::memcpy(dst, in_.data() + pos_, size);
        pos_ += size;
        return true;
    }
    bool readU8(cysokl::u8& v) { return readBytes(&v, 1); }
    bool readU16(cysokl::u16& v) {
        cysokl::u8 b[2];
        if (!readBytes(b, 2)) return false;
        v = static_cast<cysokl::u16>(b[0]) | static_cast<cysokl::u16>(b[1] << 8);
        return true;
    }
    bool readU32(cysokl::u32& v) {
        cysokl::u8 b[4];
        if (!readBytes(b, 4)) return false;
        v = static_cast<cysokl::u32>(b[0]) | (static_cast<cysokl::u32>(b[1]) << 8) |
            (static_cast<cysokl::u32>(b[2]) << 16) | (static_cast<cysokl::u32>(b[3]) << 24);
        return true;
    }
    bool readI32(cysokl::i32& v) {
        cysokl::u32 u = 0;
        if (!readU32(u)) return false;
        v = static_cast<cysokl::i32>(u);
        return true;
    }
    bool readU64(cysokl::u64& v) {
        cysokl::u32 lo = 0, hi = 0;
        if (!readU32(lo) || !readU32(hi)) return false;
        v = static_cast<cysokl::u64>(lo) | (static_cast<cysokl::u64>(hi) << 32);
        return true;
    }
    bool readF32(float& v) {
        cysokl::u32 bits = 0;
        if (!readU32(bits)) return false;
        std::memcpy(&v, &bits, 4);
        return true;
    }
    bool readVec2(cyskalyr::Vec2& v) { return readF32(v.x) && readF32(v.y); }
    bool readVec3(cyskalyr::Vec3& v) { return readF32(v.x) && readF32(v.y) && readF32(v.z); }
    bool readQuat(cyskalyr::Quat& q) { return readF32(q.x) && readF32(q.y) && readF32(q.z) && readF32(q.w); }
    bool readString(std::string& s) {
        cysokl::u32 len = 0;
        if (!readU32(len) || len > kMaxStringBytes || pos_ + len > in_.size()) return false;
        s.resize(len);
        if (len > 0 && !readBytes(s.data(), len)) return false;
        return true;
    }
    std::size_t remaining() const noexcept { return in_.size() - pos_; }

private:
    std::span<const cysokl::u8> in_;
    std::size_t pos_ = 0u;
};

void writeNamedWeights(ByteWriter& w, const std::vector<NamedWeight>& list) {
    w.writeU32(static_cast<cysokl::u32>(list.size()));
    for (const auto& item : list) {
        w.writeU64(item.id);
        w.writeString(item.name);
        w.writeF32(item.value);
    }
}

bool readNamedWeights(ByteReader& r, std::vector<NamedWeight>& list) {
    cysokl::u32 count = 0;
    if (!r.readU32(count) || count > kMaxArrayItems) return false;
    list.resize(count);
    for (auto& item : list) {
        if (!r.readU64(item.id) || !r.readString(item.name) || !r.readF32(item.value)) return false;
    }
    return true;
}

Status verifyTrailingChecksum(std::span<const cysokl::u8> bytes) noexcept {
    if (bytes.size() < 20u) return Status::CorruptData;
    const std::size_t payloadLen = bytes.size() - 8u;
    const cysokl::u64 computed = hashBytes64(bytes.subspan(0u, payloadLen));
    ByteReader tail(bytes.subspan(payloadLen, 8u));
    cysokl::u64 stored = 0u;
    if (!tail.readU64(stored) || stored != computed) {
        return Status::CorruptData;
    }
    return Status::Ok;
}

}  // namespace

Status encodeDna(const DnaDocument& doc, std::vector<cysokl::u8>& outBytes) {
    const Status st = doc.validate();
    if (failed(st)) return st;

    outBytes.clear();
    ByteWriter w(outBytes);
    w.writeBytes(kDnaMagic, 8);
    w.writeU32(kDnaFormatVersion);
    w.writeU32(0u);  // flags

    w.writeString(doc.characterName);
    w.writeU64(doc.archetypePackId);
    w.writeU32(doc.topologyVersion);
    w.writeU64(doc.seed);
    w.writeU8(static_cast<cysokl::u8>(doc.rigProfile));

    writeNamedWeights(w, doc.styleWeights);
    w.writeU32(static_cast<cysokl::u32>(doc.bodyIdentityPca.size()));
    for (float f : doc.bodyIdentityPca) w.writeF32(f);
    w.writeU32(static_cast<cysokl::u32>(doc.faceIdentityPca.size()));
    for (float f : doc.faceIdentityPca) w.writeF32(f);
    writeNamedWeights(w, doc.anatomicalSliders);
    writeNamedWeights(w, doc.asymmetrySliders);

    w.writeU32(static_cast<cysokl::u32>(doc.pinnedMeasurements.size()));
    for (const auto& m : doc.pinnedMeasurements) {
        w.writeU64(m.id);
        w.writeString(m.name);
        w.writeF32(m.targetCm);
        w.writeU8(m.pinned ? 1u : 0u);
    }

    // Skin material
    w.writeU8(static_cast<cysokl::u8>(doc.skin.styleMode));
    w.writeF32(doc.skin.stylizeBlend);
    w.writeF32(doc.skin.melanin);
    w.writeF32(doc.skin.hemoglobin);
    w.writeF32(doc.skin.age);
    w.writeF32(doc.skin.freckles);
    w.writeF32(doc.skin.poreScale);
    w.writeF32(doc.skin.poreDepth);
    w.writeF32(doc.skin.oilinessTZone);
    w.writeF32(doc.skin.subsurfaceWeight);
    w.writeVec3(doc.skin.baseTone);
    w.writeVec3(doc.skin.warmSssTint);
    w.writeVec3(doc.skin.aoTint);
    w.writeF32(doc.skin.brushVariation);
    w.writeF32(doc.skin.cheekBlush);
    w.writeF32(doc.skin.specularSoftness);
    w.writeString(doc.skin.customAlbedoId);
    w.writeString(doc.skin.customNormalId);
    w.writeString(doc.skin.customOrmId);
    w.writeString(doc.skin.customWrinklePackId);

    // Eyes
    w.writeVec3(doc.eyes.irisPrimary);
    w.writeVec3(doc.eyes.irisSecondary);
    w.writeF32(doc.eyes.limbalRing);
    w.writeF32(doc.eyes.pupilScale);
    w.writeF32(doc.eyes.corneaIor);
    w.writeF32(doc.eyes.scleraVeins);

    // Attachments
    w.writeU32(static_cast<cysokl::u32>(doc.attachments.size()));
    for (const auto& a : doc.attachments) {
        w.writeU8(static_cast<cysokl::u8>(a.slot));
        w.writeString(a.assetId);
        w.writeString(a.materialId);
        w.writeVec3(a.primaryColor);
        w.writeVec3(a.accentColor);
    }

    const cysokl::u64 checksum = hashBytes64(outBytes);
    w.writeU64(checksum);
    return Status::Ok;
}

Status decodeDna(std::span<const cysokl::u8> bytes, DnaDocument& outDoc) {
    const Status chk = verifyTrailingChecksum(bytes);
    if (failed(chk)) return chk;

    ByteReader r(bytes.subspan(0u, bytes.size() - 8u));
    cysokl::u8 magic[8]{};
    cysokl::u32 version = 0, flags = 0;
    if (!r.readBytes(magic, 8) || std::memcmp(magic, kDnaMagic, 8) != 0) return Status::CorruptData;
    if (!r.readU32(version) || !r.readU32(flags)) return Status::CorruptData;
    (void)flags;
    if (version != kDnaFormatVersion) return Status::VersionMismatch;

    DnaDocument doc;
    cysokl::u8 rigProf = 0;
    if (!r.readString(doc.characterName) || !r.readU64(doc.archetypePackId) || !r.readU32(doc.topologyVersion) ||
        !r.readU64(doc.seed) || !r.readU8(rigProf)) {
        return Status::CorruptData;
    }
    doc.rigProfile = static_cast<RigTargetProfile>(rigProf);

    if (!readNamedWeights(r, doc.styleWeights)) return Status::CorruptData;
    cysokl::u32 count = 0;
    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    doc.bodyIdentityPca.resize(count);
    for (float& f : doc.bodyIdentityPca) {
        if (!r.readF32(f)) return Status::CorruptData;
    }
    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    doc.faceIdentityPca.resize(count);
    for (float& f : doc.faceIdentityPca) {
        if (!r.readF32(f)) return Status::CorruptData;
    }
    if (!readNamedWeights(r, doc.anatomicalSliders) || !readNamedWeights(r, doc.asymmetrySliders)) {
        return Status::CorruptData;
    }

    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    doc.pinnedMeasurements.resize(count);
    for (auto& m : doc.pinnedMeasurements) {
        cysokl::u8 pinned = 0;
        if (!r.readU64(m.id) || !r.readString(m.name) || !r.readF32(m.targetCm) || !r.readU8(pinned)) {
            return Status::CorruptData;
        }
        m.pinned = (pinned != 0u);
    }

    cysokl::u8 styleMode = 0;
    if (!r.readU8(styleMode) || !r.readF32(doc.skin.stylizeBlend) || !r.readF32(doc.skin.melanin) ||
        !r.readF32(doc.skin.hemoglobin) || !r.readF32(doc.skin.age) || !r.readF32(doc.skin.freckles) ||
        !r.readF32(doc.skin.poreScale) || !r.readF32(doc.skin.poreDepth) || !r.readF32(doc.skin.oilinessTZone) ||
        !r.readF32(doc.skin.subsurfaceWeight) || !r.readVec3(doc.skin.baseTone) || !r.readVec3(doc.skin.warmSssTint) ||
        !r.readVec3(doc.skin.aoTint) || !r.readF32(doc.skin.brushVariation) || !r.readF32(doc.skin.cheekBlush) ||
        !r.readF32(doc.skin.specularSoftness) || !r.readString(doc.skin.customAlbedoId) ||
        !r.readString(doc.skin.customNormalId) || !r.readString(doc.skin.customOrmId) ||
        !r.readString(doc.skin.customWrinklePackId)) {
        return Status::CorruptData;
    }
    doc.skin.styleMode = static_cast<RenderStyleMode>(styleMode);

    if (!r.readVec3(doc.eyes.irisPrimary) || !r.readVec3(doc.eyes.irisSecondary) || !r.readF32(doc.eyes.limbalRing) ||
        !r.readF32(doc.eyes.pupilScale) || !r.readF32(doc.eyes.corneaIor) || !r.readF32(doc.eyes.scleraVeins)) {
        return Status::CorruptData;
    }

    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    doc.attachments.resize(count);
    for (auto& a : doc.attachments) {
        cysokl::u8 slot = 0;
        if (!r.readU8(slot) || !r.readString(a.assetId) || !r.readString(a.materialId) ||
            !r.readVec3(a.primaryColor) || !r.readVec3(a.accentColor)) {
            return Status::CorruptData;
        }
        a.slot = static_cast<AttachmentSlot>(slot);
    }

    if (r.remaining() != 0u) return Status::CorruptData;
    const Status st = doc.validate();
    if (failed(st)) return st;
    outDoc = std::move(doc);
    return Status::Ok;
}

Status encodeArchetypePack(const ArchetypePack& pack, std::vector<cysokl::u8>& outBytes) {
    const Status st = pack.validate();
    if (failed(st)) return st;

    outBytes.clear();
    ByteWriter w(outBytes);
    w.writeBytes(kPackMagic, 8);
    w.writeU32(kPackFormatVersion);
    w.writeU32(0u);

    w.writeU64(pack.packId);
    w.writeString(pack.packName);

    // Base mesh
    w.writeU32(pack.baseMesh.topologyVersion);
    w.writeString(pack.baseMesh.topologyName);
    w.writeU32(pack.baseMesh.vertexCount());
    for (const auto& p : pack.baseMesh.positions) w.writeVec3(p);
    for (const auto& n : pack.baseMesh.normals) w.writeVec3(n);
    for (const auto& uv : pack.baseMesh.uvs) w.writeVec2(uv);
    for (CanonicalPart p : pack.baseMesh.vertexParts) w.writeU8(static_cast<cysokl::u8>(p));
    for (CanonicalUvTile t : pack.baseMesh.vertexTiles) w.writeU8(static_cast<cysokl::u8>(t));
    w.writeU32(static_cast<cysokl::u32>(pack.baseMesh.indices.size()));
    for (cysokl::u32 idx : pack.baseMesh.indices) w.writeU32(idx);

    // Morph deltas
    w.writeU32(static_cast<cysokl::u32>(pack.morphDeltas.size()));
    for (const auto& m : pack.morphDeltas) {
        w.writeU64(m.id);
        w.writeString(m.name);
        w.writeU8(static_cast<cysokl::u8>(m.category));
        w.writeU32(static_cast<cysokl::u32>(m.vertices.size()));
        w.writeU8(m.normalDeltas.empty() ? 0u : 1u);
        for (cysokl::u32 v : m.vertices) w.writeU32(v);
        for (const auto& dp : m.positionDeltas) w.writeVec3(dp);
        for (const auto& dn : m.normalDeltas) w.writeVec3(dn);
    }

    // Joints
    w.writeU32(static_cast<cysokl::u32>(pack.joints.size()));
    for (const auto& j : pack.joints) {
        w.writeString(j.name);
        w.writeI32(j.parent);
        w.writeQuat(j.restLocalRotation);
    }

    // Joint regressor
    w.writeU32(static_cast<cysokl::u32>(pack.jointRegressor.size()));
    for (const auto& row : pack.jointRegressor) {
        w.writeU32(row.jointIndex);
        w.writeVec3(row.offset);
        w.writeU32(static_cast<cysokl::u32>(row.vertices.size()));
        for (cysokl::u32 v : row.vertices) w.writeU32(v);
        for (float wt : row.weights) w.writeF32(wt);
    }

    // Skin weights
    w.writeU32(static_cast<cysokl::u32>(pack.skinWeights.size()));
    for (const auto& sw : pack.skinWeights) {
        for (cysokl::u16 j : sw.joints) w.writeU16(j);
        for (float wt : sw.weights) w.writeF32(wt);
    }

    // Eye orbits
    w.writeU32(static_cast<cysokl::u32>(pack.eyeOrbits.size()));
    for (const auto& eo : pack.eyeOrbits) {
        w.writeU32(eo.eyeJointIndex);
        w.writeU8(static_cast<cysokl::u8>(eo.eyePart));
        w.writeF32(eo.minClearanceCm);
        w.writeU32(static_cast<cysokl::u32>(eo.upperLidVertices.size()));
        for (cysokl::u32 v : eo.upperLidVertices) w.writeU32(v);
        w.writeU32(static_cast<cysokl::u32>(eo.lowerLidVertices.size()));
        for (cysokl::u32 v : eo.lowerLidVertices) w.writeU32(v);
    }

    // Surface anchors
    w.writeU32(static_cast<cysokl::u32>(pack.surfaceAnchors.size()));
    for (const auto& a : pack.surfaceAnchors) {
        w.writeU64(a.id);
        w.writeString(a.name);
        w.writeU32(a.triangleIndex);
        w.writeF32(a.u);
        w.writeF32(a.v);
        w.writeF32(a.normalOffsetCm);
    }

    // Wrinkle mappings
    w.writeU32(static_cast<cysokl::u32>(pack.wrinkleMappings.size()));
    for (const auto& wm : pack.wrinkleMappings) {
        w.writeU32(wm.facsChannel);
        w.writeU32(wm.wrinkleRegion);
        w.writeF32(wm.weight);
    }

    const cysokl::u64 checksum = hashBytes64(outBytes);
    w.writeU64(checksum);
    return Status::Ok;
}

Status decodeArchetypePack(std::span<const cysokl::u8> bytes, ArchetypePack& outPack) {
    const Status chk = verifyTrailingChecksum(bytes);
    if (failed(chk)) return chk;

    ByteReader r(bytes.subspan(0u, bytes.size() - 8u));
    cysokl::u8 magic[8]{};
    cysokl::u32 version = 0, flags = 0;
    if (!r.readBytes(magic, 8) || std::memcmp(magic, kPackMagic, 8) != 0) return Status::CorruptData;
    if (!r.readU32(version) || !r.readU32(flags)) return Status::CorruptData;
    (void)flags;
    if (version != kPackFormatVersion) return Status::VersionMismatch;

    ArchetypePack pack;
    if (!r.readU64(pack.packId) || !r.readString(pack.packName)) return Status::CorruptData;

    // Base mesh
    cysokl::u32 vCount = 0, iCount = 0;
    if (!r.readU32(pack.baseMesh.topologyVersion) || !r.readString(pack.baseMesh.topologyName) || !r.readU32(vCount) ||
        vCount > kMaxArrayItems) {
        return Status::CorruptData;
    }
    pack.baseMesh.positions.resize(vCount);
    pack.baseMesh.normals.resize(vCount);
    pack.baseMesh.uvs.resize(vCount);
    pack.baseMesh.vertexParts.resize(vCount);
    pack.baseMesh.vertexTiles.resize(vCount);
    for (auto& p : pack.baseMesh.positions) if (!r.readVec3(p)) return Status::CorruptData;
    for (auto& n : pack.baseMesh.normals) if (!r.readVec3(n)) return Status::CorruptData;
    for (auto& uv : pack.baseMesh.uvs) if (!r.readVec2(uv)) return Status::CorruptData;
    for (auto& p : pack.baseMesh.vertexParts) {
        cysokl::u8 b = 0;
        if (!r.readU8(b)) return Status::CorruptData;
        p = static_cast<CanonicalPart>(b);
    }
    for (auto& t : pack.baseMesh.vertexTiles) {
        cysokl::u8 b = 0;
        if (!r.readU8(b)) return Status::CorruptData;
        t = static_cast<CanonicalUvTile>(b);
    }
    if (!r.readU32(iCount) || iCount > kMaxArrayItems) return Status::CorruptData;
    pack.baseMesh.indices.resize(iCount);
    for (cysokl::u32& idx : pack.baseMesh.indices) if (!r.readU32(idx)) return Status::CorruptData;

    // Morph deltas
    cysokl::u32 count = 0;
    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    pack.morphDeltas.resize(count);
    for (auto& m : pack.morphDeltas) {
        cysokl::u8 cat = 0, hasNormals = 0;
        cysokl::u32 n = 0;
        if (!r.readU64(m.id) || !r.readString(m.name) || !r.readU8(cat) || !r.readU32(n) || n > kMaxArrayItems ||
            !r.readU8(hasNormals)) {
            return Status::CorruptData;
        }
        m.category = static_cast<MorphCategory>(cat);
        m.vertices.resize(n);
        m.positionDeltas.resize(n);
        for (cysokl::u32& v : m.vertices) if (!r.readU32(v)) return Status::CorruptData;
        for (auto& dp : m.positionDeltas) if (!r.readVec3(dp)) return Status::CorruptData;
        if (hasNormals != 0u) {
            m.normalDeltas.resize(n);
            for (auto& dn : m.normalDeltas) if (!r.readVec3(dn)) return Status::CorruptData;
        }
    }

    // Joints
    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    pack.joints.resize(count);
    for (auto& j : pack.joints) {
        if (!r.readString(j.name) || !r.readI32(j.parent) || !r.readQuat(j.restLocalRotation)) {
            return Status::CorruptData;
        }
    }

    // Joint regressor
    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    pack.jointRegressor.resize(count);
    for (auto& row : pack.jointRegressor) {
        cysokl::u32 n = 0;
        if (!r.readU32(row.jointIndex) || !r.readVec3(row.offset) || !r.readU32(n) || n > kMaxArrayItems) {
            return Status::CorruptData;
        }
        row.vertices.resize(n);
        row.weights.resize(n);
        for (cysokl::u32& v : row.vertices) if (!r.readU32(v)) return Status::CorruptData;
        for (float& wt : row.weights) if (!r.readF32(wt)) return Status::CorruptData;
    }

    // Skin weights
    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    pack.skinWeights.resize(count);
    for (auto& sw : pack.skinWeights) {
        for (cysokl::u16& j : sw.joints) if (!r.readU16(j)) return Status::CorruptData;
        for (float& wt : sw.weights) if (!r.readF32(wt)) return Status::CorruptData;
    }

    // Eye orbits
    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    pack.eyeOrbits.resize(count);
    for (auto& eo : pack.eyeOrbits) {
        cysokl::u8 part = 0;
        cysokl::u32 nUp = 0, nLo = 0;
        if (!r.readU32(eo.eyeJointIndex) || !r.readU8(part) || !r.readF32(eo.minClearanceCm) || !r.readU32(nUp) ||
            nUp > kMaxArrayItems) {
            return Status::CorruptData;
        }
        eo.eyePart = static_cast<CanonicalPart>(part);
        eo.upperLidVertices.resize(nUp);
        for (cysokl::u32& v : eo.upperLidVertices) if (!r.readU32(v)) return Status::CorruptData;
        if (!r.readU32(nLo) || nLo > kMaxArrayItems) return Status::CorruptData;
        eo.lowerLidVertices.resize(nLo);
        for (cysokl::u32& v : eo.lowerLidVertices) if (!r.readU32(v)) return Status::CorruptData;
    }

    // Surface anchors
    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    pack.surfaceAnchors.resize(count);
    for (auto& a : pack.surfaceAnchors) {
        if (!r.readU64(a.id) || !r.readString(a.name) || !r.readU32(a.triangleIndex) || !r.readF32(a.u) ||
            !r.readF32(a.v) || !r.readF32(a.normalOffsetCm)) {
            return Status::CorruptData;
        }
    }

    // Wrinkle mappings
    if (!r.readU32(count) || count > kMaxArrayItems) return Status::CorruptData;
    pack.wrinkleMappings.resize(count);
    for (auto& wm : pack.wrinkleMappings) {
        if (!r.readU32(wm.facsChannel) || !r.readU32(wm.wrinkleRegion) || !r.readF32(wm.weight)) {
            return Status::CorruptData;
        }
    }

    if (r.remaining() != 0u) return Status::CorruptData;
    Status st = pack.validate();
    if (failed(st)) return st;
    st = buildSeamGroups(pack.baseMesh);
    if (failed(st)) return st;
    outPack = std::move(pack);
    return Status::Ok;
}

Status saveDnaFile(const std::filesystem::path& path, const DnaDocument& doc) {
    std::vector<cysokl::u8> bytes;
    const Status st = encodeDna(doc, bytes);
    if (failed(st)) return st;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return Status::IoError;
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return f.good() ? Status::Ok : Status::IoError;
}

Status loadDnaFile(const std::filesystem::path& path, DnaDocument& outDoc) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return Status::IoError;
    const std::streamsize sz = f.tellg();
    if (sz < 0) return Status::IoError;
    f.seekg(0, std::ios::beg);
    std::vector<cysokl::u8> bytes(static_cast<std::size_t>(sz));
    if (sz > 0 && !f.read(reinterpret_cast<char*>(bytes.data()), sz)) return Status::IoError;
    return decodeDna(bytes, outDoc);
}

Status saveArchetypePackFile(const std::filesystem::path& path, const ArchetypePack& pack) {
    std::vector<cysokl::u8> bytes;
    const Status st = encodeArchetypePack(pack, bytes);
    if (failed(st)) return st;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return Status::IoError;
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return f.good() ? Status::Ok : Status::IoError;
}

Status loadArchetypePackFile(const std::filesystem::path& path, ArchetypePack& outPack) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return Status::IoError;
    const std::streamsize sz = f.tellg();
    if (sz < 0) return Status::IoError;
    f.seekg(0, std::ios::beg);
    std::vector<cysokl::u8> bytes(static_cast<std::size_t>(sz));
    if (sz > 0 && !f.read(reinterpret_cast<char*>(bytes.data()), sz)) return Status::IoError;
    return decodeArchetypePack(bytes, outPack);
}

}  // namespace cydna
