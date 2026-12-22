// CyDNA — Thin-Plate Spline RBF garment/groom deformer & barycentric 8-influence skin transfer.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/deform/RbfTransfer.h"

#include "TriangleBvh.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <utility>

namespace cydna {

namespace {

inline double tpsKernel3D(const cyskalyr::DVec3& a, const cyskalyr::DVec3& b) noexcept {
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    const double dz = a.z - b.z;
    const double r2 = dx * dx + dy * dy + dz * dz;
    const double r = std::sqrt(r2);
    return r * r2;  // biharmonic 3D TPS kernel: r^3
}

/// Solves A * X = B in place for a square dense matrix A (dim x dim) and 3 RHS columns (x, y, z)
/// using partial-pivoting Gaussian elimination in double precision.
bool solveDenseLinear3(std::vector<double>& a, std::vector<double>& bx, std::vector<double>& by,
                       std::vector<double>& bz, std::size_t dim) noexcept {
    for (std::size_t col = 0; col < dim; ++col) {
        std::size_t pivotRow = col;
        double maxAbs = std::abs(a[col * dim + col]);
        for (std::size_t r = col + 1; r < dim; ++r) {
            const double v = std::abs(a[r * dim + col]);
            if (v > maxAbs) {
                maxAbs = v;
                pivotRow = r;
            }
        }
        if (maxAbs < 1.0e-12 || !std::isfinite(maxAbs)) {
            return false;
        }
        if (pivotRow != col) {
            for (std::size_t c = col; c < dim; ++c) {
                std::swap(a[col * dim + c], a[pivotRow * dim + c]);
            }
            std::swap(bx[col], bx[pivotRow]);
            std::swap(by[col], by[pivotRow]);
            std::swap(bz[col], bz[pivotRow]);
        }
        const double invDiag = 1.0 / a[col * dim + col];
        for (std::size_t r = col + 1; r < dim; ++r) {
            const double factor = a[r * dim + col] * invDiag;
            if (factor == 0.0) continue;
            for (std::size_t c = col + 1; c < dim; ++c) {
                a[r * dim + c] -= factor * a[col * dim + c];
            }
            bx[r] -= factor * bx[col];
            by[r] -= factor * by[col];
            bz[r] -= factor * bz[col];
        }
    }

    for (std::size_t i = dim; i-- > 0;) {
        double sx = bx[i], sy = by[i], sz = bz[i];
        for (std::size_t c = i + 1; c < dim; ++c) {
            const double v = a[i * dim + c];
            sx -= v * bx[c];
            sy -= v * by[c];
            sz -= v * bz[c];
        }
        const double invDiag = 1.0 / a[i * dim + i];
        bx[i] = sx * invDiag;
        by[i] = sy * invDiag;
        bz[i] = sz * invDiag;
    }
    return true;
}

}  // namespace

Status RbfDeformer::fit(std::span<const cyskalyr::Vec3> sourceControls, std::span<const cyskalyr::Vec3> targetControls,
                        double regularization) {
    const std::size_t n = sourceControls.size();
    if (n < 4u || targetControls.size() != n || regularization < 0.0) {
        return Status::InvalidArgument;
    }

    const std::size_t dim = n + 4u;
    std::vector<double> mat(dim * dim, 0.0);
    std::vector<double> bx(dim, 0.0), by(dim, 0.0), bz(dim, 0.0);

    std::vector<cyskalyr::DVec3> centers(n);
    for (std::size_t i = 0; i < n; ++i) {
        centers[i] = cyskalyr::DVec3(sourceControls[i]);
        bx[i] = static_cast<double>(targetControls[i].x);
        by[i] = static_cast<double>(targetControls[i].y);
        bz[i] = static_cast<double>(targetControls[i].z);
    }

    for (std::size_t i = 0; i < n; ++i) {
        mat[i * dim + i] = regularization;
        for (std::size_t j = i + 1; j < n; ++j) {
            const double k = tpsKernel3D(centers[i], centers[j]);
            mat[i * dim + j] = k;
            mat[j * dim + i] = k;
        }
        // Polynomial block P and P^T
        mat[i * dim + n + 0] = 1.0;
        mat[i * dim + n + 1] = centers[i].x;
        mat[i * dim + n + 2] = centers[i].y;
        mat[i * dim + n + 3] = centers[i].z;

        mat[(n + 0) * dim + i] = 1.0;
        mat[(n + 1) * dim + i] = centers[i].x;
        mat[(n + 2) * dim + i] = centers[i].y;
        mat[(n + 3) * dim + i] = centers[i].z;
    }

    if (!solveDenseLinear3(mat, bx, by, bz, dim)) {
        return Status::NotConverged;
    }

    centers_ = std::move(centers);
    weights_.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        weights_[i] = cyskalyr::DVec3{bx[i], by[i], bz[i]};
    }
    polyC0_ = cyskalyr::DVec3{bx[n + 0], by[n + 0], bz[n + 0]};
    polyCx_ = cyskalyr::DVec3{bx[n + 1], by[n + 1], bz[n + 1]};
    polyCy_ = cyskalyr::DVec3{bx[n + 2], by[n + 2], bz[n + 2]};
    polyCz_ = cyskalyr::DVec3{bx[n + 3], by[n + 3], bz[n + 3]};
    return Status::Ok;
}

Status RbfDeformer::fitFromTopology(std::span<const cyskalyr::Vec3> basePositions,
                                    std::span<const cyskalyr::Vec3> targetPositions, const RbfFitOptions& options) {
    const std::size_t n = basePositions.size();
    if (n < 4u || targetPositions.size() != n || options.maxControlPoints < 4u) {
        return Status::InvalidArgument;
    }
    const std::size_t k = std::min<std::size_t>(n, options.maxControlPoints);

    // Deterministic farthest-point sampling on basePositions for uniform 3D spatial coverage.
    std::vector<std::size_t> picked;
    picked.reserve(k);
    std::vector<float> minDistSq(n, std::numeric_limits<float>::infinity());
    std::size_t nextIdx = 0u;
    for (std::size_t step = 0; step < k; ++step) {
        picked.push_back(nextIdx);
        const cyskalyr::Vec3& p = basePositions[nextIdx];
        std::size_t farthest = nextIdx;
        float bestDistSq = -1.0f;
        for (std::size_t i = 0; i < n; ++i) {
            const cyskalyr::Vec3 d = basePositions[i] - p;
            const float d2 = cyskalyr::dot(d, d);
            if (d2 < minDistSq[i]) minDistSq[i] = d2;
            if (minDistSq[i] > bestDistSq) {
                bestDistSq = minDistSq[i];
                farthest = i;
            }
        }
        nextIdx = farthest;
    }

    std::vector<cyskalyr::Vec3> src(k), dst(k);
    for (std::size_t i = 0; i < k; ++i) {
        src[i] = basePositions[picked[i]];
        dst[i] = targetPositions[picked[i]];
    }
    return fit(src, dst, options.regularization);
}

cyskalyr::Vec3 RbfDeformer::evaluate(const cyskalyr::Vec3& point) const noexcept {
    if (centers_.empty()) return point;
    const cyskalyr::DVec3 p(point);
    cyskalyr::DVec3 acc{
        polyC0_.x + polyCx_.x * p.x + polyCy_.x * p.y + polyCz_.x * p.z,
        polyC0_.y + polyCx_.y * p.x + polyCy_.y * p.y + polyCz_.y * p.z,
        polyC0_.z + polyCx_.z * p.x + polyCy_.z * p.y + polyCz_.z * p.z,
    };
    for (std::size_t i = 0; i < centers_.size(); ++i) {
        const double phi = tpsKernel3D(p, centers_[i]);
        acc.x += weights_[i].x * phi;
        acc.y += weights_[i].y * phi;
        acc.z += weights_[i].z * phi;
    }
    return cyskalyr::Vec3{static_cast<float>(acc.x), static_cast<float>(acc.y), static_cast<float>(acc.z)};
}

Status RbfDeformer::deform(std::span<const cyskalyr::Vec3> inPositions,
                           std::span<cyskalyr::Vec3> outPositions) const noexcept {
    if (centers_.empty() || inPositions.size() != outPositions.size()) {
        return Status::InvalidArgument;
    }
    for (std::size_t i = 0; i < inPositions.size(); ++i) {
        outPositions[i] = evaluate(inPositions[i]);
    }
    return Status::Ok;
}

Status pushOutsideSurface(const CanonicalMesh& bodyTopology, std::span<const cyskalyr::Vec3> bodyPositions,
                          std::span<const cyskalyr::Vec3> bodyNormals, std::span<cyskalyr::Vec3> assetPositions,
                          const PushOutsideOptions& options) noexcept {
    if (bodyPositions.size() != bodyTopology.vertexCount() || bodyNormals.size() != bodyTopology.vertexCount()) {
        return Status::InvalidArgument;
    }
    TriangleBvh bvh;
    try {
        const Status st = bvh.build(bodyPositions, bodyTopology.indices, assetPositions.size());
        if (failed(st)) return st;
    } catch (const std::bad_alloc&) {
        return Status::OutOfMemory;
    }

    const float maxSearchSq = options.maxSearchCm * options.maxSearchCm;
    for (auto& pt : assetPositions) {
        TriangleBvh::Hit hit;
        if (!bvh.closest(pt, maxSearchSq, hit)) continue;
        const cysokl::u32* corner = &bodyTopology.indices[hit.triangle * std::size_t{3}];
        const cyskalyr::Vec3 normal =
            safeNormalize(bodyNormals[corner[0]] * hit.weights[0] + bodyNormals[corner[1]] * hit.weights[1] +
                          bodyNormals[corner[2]] * hit.weights[2]);
        const float signedDist = cyskalyr::dot(pt - hit.point, normal);
        if (signedDist < options.marginCm) {
            pt = hit.point + normal * options.marginCm;
        }
    }
    return Status::Ok;
}

Status transferSkinWeightsBarycentric(const CanonicalMesh& bodyTopology,
                                      std::span<const cyskalyr::Vec3> bodyPositions,
                                      std::span<const SkinInfluence8> bodySkin,
                                      std::span<const cyskalyr::Vec3> assetPositions,
                                      std::vector<SkinInfluence8>& outAssetSkin) {
    if (bodyPositions.size() != bodyTopology.vertexCount() || bodySkin.size() != bodyTopology.vertexCount() ||
        bodyTopology.triangleCount() == 0u) {
        return Status::InvalidArgument;
    }

    TriangleBvh bvh;
    const Status st = bvh.build(bodyPositions, bodyTopology.indices, assetPositions.size());
    if (failed(st)) return st;
    outAssetSkin.resize(assetPositions.size());

    for (std::size_t a = 0; a < assetPositions.size(); ++a) {
        TriangleBvh::Hit hit;
        (void)bvh.closest(assetPositions[a], std::numeric_limits<float>::infinity(), hit);

        // Accumulate up to 24 influences from the 3 vertices of the closest triangle.
        std::array<std::pair<cysokl::u16, float>, 24> accum{};
        std::size_t accumCount = 0u;
        const cysokl::u32* verts = &bodyTopology.indices[hit.triangle * std::size_t{3}];
        const std::array<float, 3>& bws = hit.weights;

        for (std::size_t corner = 0; corner < 3u; ++corner) {
            if (bws[corner] <= 0.0f) continue;
            const auto& sw = bodySkin[verts[corner]];
            for (std::size_t k = 0; k < 8u; ++k) {
                const float contrib = sw.weights[k] * bws[corner];
                if (contrib <= 0.0f) continue;
                const cysokl::u16 j = sw.joints[k];
                bool merged = false;
                for (std::size_t m = 0; m < accumCount; ++m) {
                    if (accum[m].first == j) {
                        accum[m].second += contrib;
                        merged = true;
                        break;
                    }
                }
                if (!merged && accumCount < accum.size()) {
                    accum[accumCount++] = {j, contrib};
                }
            }
        }

        std::sort(accum.begin(), accum.begin() + static_cast<std::ptrdiff_t>(accumCount),
                  [](const auto& lhs, const auto& rhs) { return lhs.second > rhs.second; });

        SkinInfluence8 result{};
        const std::size_t keep = std::min<std::size_t>(accumCount, 8u);
        float sum = 0.0f;
        for (std::size_t k = 0; k < keep; ++k) {
            result.joints[k] = accum[k].first;
            result.weights[k] = accum[k].second;
            sum += accum[k].second;
        }
        if (sum > kUnitEpsilon) {
            const float inv = 1.0f / sum;
            for (std::size_t k = 0; k < keep; ++k) {
                result.weights[k] *= inv;
            }
        } else {
            result.joints[0] = 0u;
            result.weights[0] = 1.0f;
        }
        outAssetSkin[a] = result;
    }

    return Status::Ok;
}

}  // namespace cydna
