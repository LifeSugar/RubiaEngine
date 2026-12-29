#pragma once

#include "math/Mat3.hpp"
#include "math/MathCommon.hpp"
#include "math/Quat.hpp"
#include "math/Simd.hpp"
#include "math/Vec3.hpp"
#include "math/Vec4.hpp"

#include <cmath>
#include <cstddef>
#include <type_traits>

namespace rubia::math
{

/// Column-major 4x4 matrix (columns[col][row]), 64 bytes, 4-byte aligned to match
/// Vulkan/GLSL std140/std430 and packed vertex/UBO layouts.
struct Mat4
{
    Vec4 columns[4];

    constexpr Mat4() noexcept
        : columns{
            { 1.0f, 0.0f, 0.0f, 0.0f },
            { 0.0f, 1.0f, 0.0f, 0.0f },
            { 0.0f, 0.0f, 1.0f, 0.0f },
            { 0.0f, 0.0f, 0.0f, 1.0f }
        }
    {
    }

    constexpr explicit Mat4(float diagonal) noexcept
        : columns{
            { diagonal, 0.0f, 0.0f, 0.0f },
            { 0.0f, diagonal, 0.0f, 0.0f },
            { 0.0f, 0.0f, diagonal, 0.0f },
            { 0.0f, 0.0f, 0.0f, diagonal }
        }
    {
    }

    constexpr Mat4(const Vec4& c0, const Vec4& c1, const Vec4& c2, const Vec4& c3) noexcept
        : columns{ c0, c1, c2, c3 }
    {
    }

    /// Column-major 16-float constructor matching GLSL mat4(c0x, c0y, c0z, c0w, ...).
    constexpr Mat4(
        float m00, float m10, float m20, float m30,
        float m01, float m11, float m21, float m31,
        float m02, float m12, float m22, float m32,
        float m03, float m13, float m23, float m33) noexcept
        : columns{
            { m00, m10, m20, m30 },
            { m01, m11, m21, m31 },
            { m02, m12, m22, m32 },
            { m03, m13, m23, m33 }
        }
    {
    }

    constexpr explicit Mat4(const Mat3& m) noexcept
        : columns{
            { m.columns[0], 0.0f },
            { m.columns[1], 0.0f },
            { m.columns[2], 0.0f },
            { 0.0f, 0.0f, 0.0f, 1.0f }
        }
    {
    }

    [[nodiscard]] static constexpr Mat4 identity() noexcept
    {
        return Mat4(1.0f);
    }

    [[nodiscard]] static constexpr Mat4 zero() noexcept
    {
        return Mat4(0.0f);
    }

    [[nodiscard]] constexpr Vec4& operator[](std::size_t col) noexcept
    {
        return columns[col];
    }

    [[nodiscard]] constexpr const Vec4& operator[](std::size_t col) const noexcept
    {
        return columns[col];
    }

    [[nodiscard]] constexpr float* data() noexcept { return &columns[0].x; }
    [[nodiscard]] constexpr const float* data() const noexcept { return &columns[0].x; }

    [[nodiscard]] constexpr Vec4 row(std::size_t rowIndex) const noexcept
    {
        return {
            columns[0][rowIndex],
            columns[1][rowIndex],
            columns[2][rowIndex],
            columns[3][rowIndex]
        };
    }
};

constexpr Mat3::Mat3(const Mat4& m) noexcept
    : columns{
        { m.columns[0].x, m.columns[0].y, m.columns[0].z },
        { m.columns[1].x, m.columns[1].y, m.columns[1].z },
        { m.columns[2].x, m.columns[2].y, m.columns[2].z }
    }
{
}

static_assert(sizeof(Mat4) == 64);
static_assert(alignof(Mat4) == 4);
static_assert(std::is_trivially_copyable_v<Mat4>);
static_assert(std::is_standard_layout_v<Mat4>);

[[nodiscard]] constexpr bool operator==(const Mat4& a, const Mat4& b) noexcept
{
    return a.columns[0] == b.columns[0] &&
        a.columns[1] == b.columns[1] &&
        a.columns[2] == b.columns[2] &&
        a.columns[3] == b.columns[3];
}

[[nodiscard]] constexpr bool operator!=(const Mat4& a, const Mat4& b) noexcept
{
    return !(a == b);
}

namespace detail
{

#if RUBIA_MATH_SSE2 || RUBIA_MATH_NEON
RUBIA_FORCEINLINE void multiplySimdRegs(
    simd::Float4 a0, simd::Float4 a1, simd::Float4 a2, simd::Float4 a3,
    simd::Float4 b0, simd::Float4 b1, simd::Float4 b2, simd::Float4 b3,
    simd::Float4& r0, simd::Float4& r1, simd::Float4& r2, simd::Float4& r3) noexcept
{
    r0 = simd::mul(a0, simd::splat<0>(b0));
    r1 = simd::mul(a0, simd::splat<0>(b1));
    r2 = simd::mul(a0, simd::splat<0>(b2));
    r3 = simd::mul(a0, simd::splat<0>(b3));

    r0 = simd::mulAdd(a1, simd::splat<1>(b0), r0);
    r1 = simd::mulAdd(a1, simd::splat<1>(b1), r1);
    r2 = simd::mulAdd(a1, simd::splat<1>(b2), r2);
    r3 = simd::mulAdd(a1, simd::splat<1>(b3), r3);

    r0 = simd::mulAdd(a2, simd::splat<2>(b0), r0);
    r1 = simd::mulAdd(a2, simd::splat<2>(b1), r1);
    r2 = simd::mulAdd(a2, simd::splat<2>(b2), r2);
    r3 = simd::mulAdd(a2, simd::splat<2>(b3), r3);

    r0 = simd::mulAdd(a3, simd::splat<3>(b0), r0);
    r1 = simd::mulAdd(a3, simd::splat<3>(b1), r1);
    r2 = simd::mulAdd(a3, simd::splat<3>(b2), r2);
    r3 = simd::mulAdd(a3, simd::splat<3>(b3), r3);
}
#endif

#if RUBIA_MATH_SSE2
[[nodiscard]] RUBIA_FORCEINLINE simd::Float4 mat2Mul(simd::Float4 a, simd::Float4 b) noexcept
{
    return simd::mulAdd(
        simd::swizzle<0, 0, 2, 2>(a),
        simd::swizzle<0, 1, 0, 1>(b),
        simd::mul(simd::swizzle<1, 1, 3, 3>(a), simd::swizzle<2, 3, 2, 3>(b)));
}

[[nodiscard]] RUBIA_FORCEINLINE simd::Float4 mat2AdjMul(simd::Float4 a, simd::Float4 b) noexcept
{
    return simd::sub(
        simd::mul(simd::swizzle<3, 3, 0, 0>(a), b),
        simd::mul(simd::swizzle<1, 1, 2, 2>(a), simd::swizzle<2, 3, 0, 1>(b)));
}

[[nodiscard]] RUBIA_FORCEINLINE simd::Float4 mat2MulAdj(simd::Float4 a, simd::Float4 b) noexcept
{
    return simd::sub(
        simd::mul(a, simd::swizzle<3, 0, 3, 0>(b)),
        simd::mul(simd::swizzle<1, 0, 3, 2>(a), simd::swizzle<2, 1, 2, 1>(b)));
}

[[nodiscard]] RUBIA_FORCEINLINE simd::Float4 mat2Adj(simd::Float4 a) noexcept
{
    return simd::mul(simd::swizzle<3, 1, 2, 0>(a), simd::set(1.0f, -1.0f, -1.0f, 1.0f));
}
#endif

} // namespace detail

[[nodiscard]] RUBIA_FORCEINLINE Vec4 operator*(const Mat4& m, const Vec4& v) noexcept
{
#if RUBIA_MATH_SSE2 || RUBIA_MATH_NEON
    const simd::Float4 c0 = simd::loadUnaligned(m.columns[0].data());
    const simd::Float4 c1 = simd::loadUnaligned(m.columns[1].data());
    const simd::Float4 c2 = simd::loadUnaligned(m.columns[2].data());
    const simd::Float4 c3 = simd::loadUnaligned(m.columns[3].data());
    const simd::Float4 vv = simd::loadUnaligned(v.data());

    simd::Float4 res = simd::mul(c0, simd::splat<0>(vv));
    res = simd::mulAdd(c1, simd::splat<1>(vv), res);
    res = simd::mulAdd(c2, simd::splat<2>(vv), res);
    res = simd::mulAdd(c3, simd::splat<3>(vv), res);

    Vec4 out;
    simd::storeUnaligned(out.data(), res);
    return out;
#else
    return m.columns[0] * v.x + m.columns[1] * v.y + m.columns[2] * v.z + m.columns[3] * v.w;
#endif
}

[[nodiscard]] RUBIA_FORCEINLINE Mat4 operator*(const Mat4& a, const Mat4& b) noexcept
{
#if RUBIA_MATH_SSE2 || RUBIA_MATH_NEON
    const simd::Float4 a0 = simd::loadUnaligned(a.columns[0].data());
    const simd::Float4 a1 = simd::loadUnaligned(a.columns[1].data());
    const simd::Float4 a2 = simd::loadUnaligned(a.columns[2].data());
    const simd::Float4 a3 = simd::loadUnaligned(a.columns[3].data());

    const simd::Float4 b0 = simd::loadUnaligned(b.columns[0].data());
    const simd::Float4 b1 = simd::loadUnaligned(b.columns[1].data());
    const simd::Float4 b2 = simd::loadUnaligned(b.columns[2].data());
    const simd::Float4 b3 = simd::loadUnaligned(b.columns[3].data());

    simd::Float4 r0, r1, r2, r3;
    detail::multiplySimdRegs(a0, a1, a2, a3, b0, b1, b2, b3, r0, r1, r2, r3);

    Mat4 out;
    simd::storeUnaligned(out.columns[0].data(), r0);
    simd::storeUnaligned(out.columns[1].data(), r1);
    simd::storeUnaligned(out.columns[2].data(), r2);
    simd::storeUnaligned(out.columns[3].data(), r3);
    return out;
#else
    return {
        a * b.columns[0],
        a * b.columns[1],
        a * b.columns[2],
        a * b.columns[3]
    };
#endif
}

inline Mat4& operator*=(Mat4& a, const Mat4& b) noexcept
{
    a = a * b;
    return a;
}

[[nodiscard]] RUBIA_FORCEINLINE Vec3 transformPoint(const Mat4& m, const Vec3& p) noexcept
{
#if RUBIA_MATH_SSE2 || RUBIA_MATH_NEON
    const simd::Float4 c0 = simd::loadUnaligned(m.columns[0].data());
    const simd::Float4 c1 = simd::loadUnaligned(m.columns[1].data());
    const simd::Float4 c2 = simd::loadUnaligned(m.columns[2].data());
    const simd::Float4 c3 = simd::loadUnaligned(m.columns[3].data());

    simd::Float4 res = simd::mulAdd(c0, simd::setAll(p.x), c3);
    res = simd::mulAdd(c1, simd::setAll(p.y), res);
    res = simd::mulAdd(c2, simd::setAll(p.z), res);

    alignas(16) float tmp[4];
    simd::storeUnaligned(tmp, res);
    return { tmp[0], tmp[1], tmp[2] };
#else
    return {
        m.columns[0].x * p.x + m.columns[1].x * p.y + m.columns[2].x * p.z + m.columns[3].x,
        m.columns[0].y * p.x + m.columns[1].y * p.y + m.columns[2].y * p.z + m.columns[3].y,
        m.columns[0].z * p.x + m.columns[1].z * p.y + m.columns[2].z * p.z + m.columns[3].z
    };
#endif
}

[[nodiscard]] RUBIA_FORCEINLINE Vec3 transformVector(const Mat4& m, const Vec3& v) noexcept
{
#if RUBIA_MATH_SSE2 || RUBIA_MATH_NEON
    const simd::Float4 c0 = simd::loadUnaligned(m.columns[0].data());
    const simd::Float4 c1 = simd::loadUnaligned(m.columns[1].data());
    const simd::Float4 c2 = simd::loadUnaligned(m.columns[2].data());

    simd::Float4 res = simd::mul(c0, simd::setAll(v.x));
    res = simd::mulAdd(c1, simd::setAll(v.y), res);
    res = simd::mulAdd(c2, simd::setAll(v.z), res);

    alignas(16) float tmp[4];
    simd::storeUnaligned(tmp, res);
    return { tmp[0], tmp[1], tmp[2] };
#else
    return {
        m.columns[0].x * v.x + m.columns[1].x * v.y + m.columns[2].x * v.z,
        m.columns[0].y * v.x + m.columns[1].y * v.y + m.columns[2].y * v.z,
        m.columns[0].z * v.x + m.columns[1].z * v.y + m.columns[2].z * v.z
    };
#endif
}

[[nodiscard]] RUBIA_FORCEINLINE Mat4 transpose(const Mat4& m) noexcept
{
#if RUBIA_MATH_SSE2
    const simd::Float4 c0 = simd::loadUnaligned(m.columns[0].data());
    const simd::Float4 c1 = simd::loadUnaligned(m.columns[1].data());
    const simd::Float4 c2 = simd::loadUnaligned(m.columns[2].data());
    const simd::Float4 c3 = simd::loadUnaligned(m.columns[3].data());

    const simd::Float4 t0 = simd::unpackLo(c0, c1);
    const simd::Float4 t1 = simd::unpackHi(c0, c1);
    const simd::Float4 t2 = simd::unpackLo(c2, c3);
    const simd::Float4 t3 = simd::unpackHi(c2, c3);

    Mat4 out;
    simd::storeUnaligned(out.columns[0].data(), simd::moveLowHigh(t0, t2));
    simd::storeUnaligned(out.columns[1].data(), simd::moveHighLow(t2, t0));
    simd::storeUnaligned(out.columns[2].data(), simd::moveLowHigh(t1, t3));
    simd::storeUnaligned(out.columns[3].data(), simd::moveHighLow(t3, t1));
    return out;
#else
    return {
        { m[0].x, m[1].x, m[2].x, m[3].x },
        { m[0].y, m[1].y, m[2].y, m[3].y },
        { m[0].z, m[1].z, m[2].z, m[3].z },
        { m[0].w, m[1].w, m[2].w, m[3].w }
    };
#endif
}

/// General 4x4 matrix inverse using 2x2 block cofactor decomposition (SIMD-accelerated on SSE2/FMA).
[[nodiscard]] inline Mat4 inverse(const Mat4& m) noexcept
{
#if RUBIA_MATH_SSE2
    const simd::Float4 c0 = simd::loadUnaligned(m.columns[0].data());
    const simd::Float4 c1 = simd::loadUnaligned(m.columns[1].data());
    const simd::Float4 c2 = simd::loadUnaligned(m.columns[2].data());
    const simd::Float4 c3 = simd::loadUnaligned(m.columns[3].data());

    // Partition M into four 2x2 row-major sub-matrices: [A B; C D]
    const simd::Float4 A = simd::unpackLo(c0, c1); // (m00, m01, m10, m11)
    const simd::Float4 B = simd::unpackLo(c2, c3); // (m02, m03, m12, m13)
    const simd::Float4 C = simd::unpackHi(c0, c1); // (m20, m21, m30, m31)
    const simd::Float4 D = simd::unpackHi(c2, c3); // (m22, m23, m32, m33)

    // Compute all four 2x2 determinants simultaneously: (|A|, |B|, |C|, |D|)
    const simd::Float4 detSub = simd::sub(
        simd::mul(simd::shuffle<0, 2, 0, 2>(c0, c2), simd::shuffle<1, 3, 1, 3>(c1, c3)),
        simd::mul(simd::shuffle<1, 3, 1, 3>(c0, c2), simd::shuffle<0, 2, 0, 2>(c1, c3)));
    const simd::Float4 detA = simd::splat<0>(detSub);
    const simd::Float4 detC = simd::splat<1>(detSub);
    const simd::Float4 detB = simd::splat<2>(detSub);
    const simd::Float4 detD = simd::splat<3>(detSub);

    const simd::Float4 adjDC = detail::mat2AdjMul(D, C);
    const simd::Float4 adjAB = detail::mat2AdjMul(A, B);

    // Adjugate 2x2 blocks (row-major)
    const simd::Float4 xA = detail::mat2Adj(simd::sub(simd::mul(detD, A), detail::mat2Mul(B, adjDC)));
    const simd::Float4 xD = detail::mat2Adj(simd::sub(simd::mul(detA, D), detail::mat2Mul(C, adjAB)));
    const simd::Float4 xB = simd::sub(simd::mul(detB, detail::mat2Adj(C)), detail::mat2MulAdj(adjAB, D));
    const simd::Float4 xC = simd::sub(simd::mul(detC, detail::mat2Adj(B)), detail::mat2MulAdj(adjDC, A));

    // det(M) = |A||D| + |B||C| - tr((adj(A)*B) * (adj(D)*C))
    const simd::Float4 trVec = simd::mul(adjAB, simd::swizzle<0, 2, 1, 3>(adjDC));
    const simd::Float4 trPair = simd::add(trVec, simd::swizzle<2, 3, 0, 1>(trVec));
    const simd::Float4 trSum = simd::add(trPair, simd::swizzle<1, 0, 3, 2>(trPair));
    const simd::Float4 detM = simd::sub(simd::add(simd::mul(detA, detD), simd::mul(detB, detC)), trSum);

    const float detScalar = simd::extract0(detM);
    if (std::fabs(detScalar) <= 1.0e-20f)
    {
        return Mat4::zero();
    }

    const simd::Float4 invDet = simd::setAll(1.0f / detScalar);
    const simd::Float4 rA = simd::mul(xA, invDet);
    const simd::Float4 rB = simd::mul(xB, invDet);
    const simd::Float4 rC = simd::mul(xC, invDet);
    const simd::Float4 rD = simd::mul(xD, invDet);

    // Repack row-major 2x2 blocks back into 4 column vectors
    Mat4 out;
    simd::storeUnaligned(out.columns[0].data(), simd::shuffle<0, 2, 0, 2>(rA, rC));
    simd::storeUnaligned(out.columns[1].data(), simd::shuffle<1, 3, 1, 3>(rA, rC));
    simd::storeUnaligned(out.columns[2].data(), simd::shuffle<0, 2, 0, 2>(rB, rD));
    simd::storeUnaligned(out.columns[3].data(), simd::shuffle<1, 3, 1, 3>(rB, rD));
    return out;
#else
    const float c00 = m[2][2] * m[3][3] - m[3][2] * m[2][3];
    const float c02 = m[1][2] * m[3][3] - m[3][2] * m[1][3];
    const float c03 = m[1][2] * m[2][3] - m[2][2] * m[1][3];

    const float c04 = m[2][1] * m[3][3] - m[3][1] * m[2][3];
    const float c06 = m[1][1] * m[3][3] - m[3][1] * m[1][3];
    const float c07 = m[1][1] * m[2][3] - m[2][1] * m[1][3];

    const float c08 = m[2][1] * m[3][2] - m[3][1] * m[2][2];
    const float c10 = m[1][1] * m[3][2] - m[3][1] * m[1][2];
    const float c11 = m[1][1] * m[2][2] - m[2][1] * m[1][2];

    const float c12 = m[2][0] * m[3][3] - m[3][0] * m[2][3];
    const float c14 = m[1][0] * m[3][3] - m[3][0] * m[1][3];
    const float c15 = m[1][0] * m[2][3] - m[2][0] * m[1][3];

    const float c16 = m[2][0] * m[3][2] - m[3][0] * m[2][2];
    const float c18 = m[1][0] * m[3][2] - m[3][0] * m[1][2];
    const float c19 = m[1][0] * m[2][2] - m[2][0] * m[1][2];

    const float c20 = m[2][0] * m[3][1] - m[3][0] * m[2][1];
    const float c22 = m[1][0] * m[3][1] - m[3][0] * m[1][1];
    const float c23 = m[1][0] * m[2][1] - m[2][0] * m[1][1];

    const Vec4 fac0(c00, c00, c02, c03);
    const Vec4 fac1(c04, c04, c06, c07);
    const Vec4 fac2(c08, c08, c10, c11);
    const Vec4 fac3(c12, c12, c14, c15);
    const Vec4 fac4(c16, c16, c18, c19);
    const Vec4 fac5(c20, c20, c22, c23);

    const Vec4 v0(m[1][0], m[0][0], m[0][0], m[0][0]);
    const Vec4 v1(m[1][1], m[0][1], m[0][1], m[0][1]);
    const Vec4 v2(m[1][2], m[0][2], m[0][2], m[0][2]);
    const Vec4 v3(m[1][3], m[0][3], m[0][3], m[0][3]);

    const Vec4 signA(1.0f, -1.0f, 1.0f, -1.0f);
    const Vec4 signB(-1.0f, 1.0f, -1.0f, 1.0f);

    const Vec4 inv0 = (v1 * fac0 - v2 * fac1 + v3 * fac2) * signA;
    const Vec4 inv1 = (v0 * fac0 - v2 * fac3 + v3 * fac4) * signB;
    const Vec4 inv2 = (v0 * fac1 - v1 * fac3 + v3 * fac5) * signA;
    const Vec4 inv3 = (v0 * fac2 - v1 * fac4 + v2 * fac5) * signB;

    const float det = dot(m.columns[0], Vec4(inv0.x, inv1.x, inv2.x, inv3.x));
    if (std::fabs(det) <= 1.0e-20f)
    {
        return Mat4::zero();
    }

    const float invDet = 1.0f / det;
    return { inv0 * invDet, inv1 * invDet, inv2 * invDet, inv3 * invDet };
#endif
}

/// Fast inverse for affine 3D transforms (bottom row == [0, 0, 0, 1]).
[[nodiscard]] inline Mat4 inverseAffine(const Mat4& m) noexcept
{
    const Mat3 linearInv = inverse(Mat3(m));
    const Vec3 invTrans = -(linearInv * m.columns[3].xyz());
    return {
        { linearInv.columns[0], 0.0f },
        { linearInv.columns[1], 0.0f },
        { linearInv.columns[2], 0.0f },
        { invTrans, 1.0f }
    };
}

/// Batch matrix multiplication: out[i] = a[i] * b[i].
inline void multiplyMatrixArray(
    const Mat4* RUBIA_RESTRICT a,
    const Mat4* RUBIA_RESTRICT b,
    Mat4* RUBIA_RESTRICT out,
    std::size_t count) noexcept
{
#if RUBIA_MATH_SSE2 || RUBIA_MATH_NEON
    for (std::size_t i = 0; i < count; ++i)
    {
        if (i + 1 < count)
        {
            simd::prefetch(&a[i + 1]);
            simd::prefetch(&b[i + 1]);
        }

        const simd::Float4 a0 = simd::loadUnaligned(a[i].columns[0].data());
        const simd::Float4 a1 = simd::loadUnaligned(a[i].columns[1].data());
        const simd::Float4 a2 = simd::loadUnaligned(a[i].columns[2].data());
        const simd::Float4 a3 = simd::loadUnaligned(a[i].columns[3].data());

        const simd::Float4 b0 = simd::loadUnaligned(b[i].columns[0].data());
        const simd::Float4 b1 = simd::loadUnaligned(b[i].columns[1].data());
        const simd::Float4 b2 = simd::loadUnaligned(b[i].columns[2].data());
        const simd::Float4 b3 = simd::loadUnaligned(b[i].columns[3].data());

        simd::Float4 r0, r1, r2, r3;
        detail::multiplySimdRegs(a0, a1, a2, a3, b0, b1, b2, b3, r0, r1, r2, r3);

        simd::storeUnaligned(out[i].columns[0].data(), r0);
        simd::storeUnaligned(out[i].columns[1].data(), r1);
        simd::storeUnaligned(out[i].columns[2].data(), r2);
        simd::storeUnaligned(out[i].columns[3].data(), r3);
    }
#else
    for (std::size_t i = 0; i < count; ++i)
    {
        out[i] = a[i] * b[i];
    }
#endif
}

/// Batch matrix multiplication with a shared base matrix pinned in SIMD registers:
/// out[i] = base * (a[i] * b[i]).
inline void multiplyMatrixArrayWithBase(
    const Mat4& base,
    const Mat4* RUBIA_RESTRICT a,
    const Mat4* RUBIA_RESTRICT b,
    Mat4* RUBIA_RESTRICT out,
    std::size_t count) noexcept
{
#if RUBIA_MATH_SSE2 || RUBIA_MATH_NEON
    const simd::Float4 base0 = simd::loadUnaligned(base.columns[0].data());
    const simd::Float4 base1 = simd::loadUnaligned(base.columns[1].data());
    const simd::Float4 base2 = simd::loadUnaligned(base.columns[2].data());
    const simd::Float4 base3 = simd::loadUnaligned(base.columns[3].data());

    for (std::size_t i = 0; i < count; ++i)
    {
        if (i + 1 < count)
        {
            simd::prefetch(&a[i + 1]);
            simd::prefetch(&b[i + 1]);
        }

        const simd::Float4 a0 = simd::loadUnaligned(a[i].columns[0].data());
        const simd::Float4 a1 = simd::loadUnaligned(a[i].columns[1].data());
        const simd::Float4 a2 = simd::loadUnaligned(a[i].columns[2].data());
        const simd::Float4 a3 = simd::loadUnaligned(a[i].columns[3].data());

        const simd::Float4 b0 = simd::loadUnaligned(b[i].columns[0].data());
        const simd::Float4 b1 = simd::loadUnaligned(b[i].columns[1].data());
        const simd::Float4 b2 = simd::loadUnaligned(b[i].columns[2].data());
        const simd::Float4 b3 = simd::loadUnaligned(b[i].columns[3].data());

        simd::Float4 ab0, ab1, ab2, ab3;
        detail::multiplySimdRegs(a0, a1, a2, a3, b0, b1, b2, b3, ab0, ab1, ab2, ab3);

        simd::Float4 r0, r1, r2, r3;
        detail::multiplySimdRegs(base0, base1, base2, base3, ab0, ab1, ab2, ab3, r0, r1, r2, r3);

        simd::storeUnaligned(out[i].columns[0].data(), r0);
        simd::storeUnaligned(out[i].columns[1].data(), r1);
        simd::storeUnaligned(out[i].columns[2].data(), r2);
        simd::storeUnaligned(out[i].columns[3].data(), r3);
    }
#else
    for (std::size_t i = 0; i < count; ++i)
    {
        out[i] = base * (a[i] * b[i]);
    }
#endif
}

/// Batch affine transform of 3D points with matrix columns pinned in SIMD registers.
inline void transformPoints3x4(
    const Mat4& m,
    const Vec3* RUBIA_RESTRICT input,
    Vec3* RUBIA_RESTRICT output,
    std::size_t count) noexcept
{
#if RUBIA_MATH_SSE2 || RUBIA_MATH_NEON
    const simd::Float4 c0 = simd::loadUnaligned(m.columns[0].data());
    const simd::Float4 c1 = simd::loadUnaligned(m.columns[1].data());
    const simd::Float4 c2 = simd::loadUnaligned(m.columns[2].data());
    const simd::Float4 c3 = simd::loadUnaligned(m.columns[3].data());

    alignas(16) float tmp[4];
    for (std::size_t i = 0; i < count; ++i)
    {
        const Vec3& p = input[i];
        simd::Float4 res = simd::mulAdd(c0, simd::setAll(p.x), c3);
        res = simd::mulAdd(c1, simd::setAll(p.y), res);
        res = simd::mulAdd(c2, simd::setAll(p.z), res);
        simd::storeUnaligned(tmp, res);
        output[i] = { tmp[0], tmp[1], tmp[2] };
    }
#else
    for (std::size_t i = 0; i < count; ++i)
    {
        output[i] = transformPoint(m, input[i]);
    }
#endif
}

/// Right-handed perspective projection with logical Y-up and zero-to-one [0, 1] depth (Vulkan depth convention).
[[nodiscard]] inline Mat4 perspective(
    float fovYRadians,
    float aspectRatio,
    float zNear,
    float zFar) noexcept
{
    const float tanHalfFovY = std::tan(fovYRadians * 0.5f);
    Mat4 result = Mat4::zero();
    result[0][0] = 1.0f / (aspectRatio * tanHalfFovY);
    result[1][1] = 1.0f / tanHalfFovY;
    result[2][2] = zFar / (zNear - zFar);
    result[2][3] = -1.0f;
    result[3][2] = -(zFar * zNear) / (zFar - zNear);
    return result;
}

/// Right-handed orthographic projection with zero-to-one [0, 1] depth.
[[nodiscard]] constexpr Mat4 ortho(
    float left,
    float right,
    float bottom,
    float top,
    float zNear,
    float zFar) noexcept
{
    Mat4 result = Mat4::identity();
    result[0][0] = 2.0f / (right - left);
    result[1][1] = 2.0f / (top - bottom);
    result[2][2] = -1.0f / (zFar - zNear);
    result[3][0] = -(right + left) / (right - left);
    result[3][1] = -(top + bottom) / (top - bottom);
    result[3][2] = -zNear / (zFar - zNear);
    return result;
}

/// Right-handed look-at view matrix.
[[nodiscard]] inline Mat4 lookAt(
    const Vec3& eye,
    const Vec3& center,
    const Vec3& up) noexcept
{
    const Vec3 f = normalize(center - eye);
    const Vec3 s = normalize(cross(f, up));
    const Vec3 u = cross(s, f);

    Mat4 result = Mat4::identity();
    result[0][0] = s.x;
    result[1][0] = s.y;
    result[2][0] = s.z;
    result[0][1] = u.x;
    result[1][1] = u.y;
    result[2][1] = u.z;
    result[0][2] = -f.x;
    result[1][2] = -f.y;
    result[2][2] = -f.z;
    result[3][0] = -dot(s, eye);
    result[3][1] = -dot(u, eye);
    result[3][2] = dot(f, eye);
    return result;
}

[[nodiscard]] constexpr Mat4 translationMatrix(const Vec3& t) noexcept
{
    Mat4 m = Mat4::identity();
    m[3] = { t.x, t.y, t.z, 1.0f };
    return m;
}

[[nodiscard]] constexpr Mat4 scaleMatrix(const Vec3& s) noexcept
{
    Mat4 m = Mat4::identity();
    m[0][0] = s.x;
    m[1][1] = s.y;
    m[2][2] = s.z;
    return m;
}

[[nodiscard]] constexpr Mat4 fromQuat(const Quat& q) noexcept
{
    return Mat4(Mat3::fromQuat(q));
}

[[nodiscard]] constexpr Mat4 fromTrs(const Vec3& t, const Quat& r, const Vec3& s) noexcept
{
    const Mat3 rot = Mat3::fromQuat(r);
    return {
        { rot.columns[0] * s.x, 0.0f },
        { rot.columns[1] * s.y, 0.0f },
        { rot.columns[2] * s.z, 0.0f },
        { t.x, t.y, t.z, 1.0f }
    };
}

/// Decomposes a 4x4 homogeneous transform matrix into scale, rotation, translation, skew, and perspective
/// using the Graphics Gems II (Spencer W. Thomas) algorithm.
[[nodiscard]] inline bool decompose(
    const Mat4& modelMatrix,
    Vec3& scale,
    Quat& orientation,
    Vec3& translation,
    Vec3& skew,
    Vec4& perspectiveOut) noexcept
{
    Mat4 localMatrix = modelMatrix;

    if (nearlyEqual(localMatrix[3][3], 0.0f))
    {
        return false;
    }

    const float invW = 1.0f / localMatrix[3][3];
    for (std::size_t col = 0; col < 4; ++col)
    {
        localMatrix[col] *= invW;
    }

    Mat4 perspectiveMatrix = localMatrix;
    perspectiveMatrix[0][3] = 0.0f;
    perspectiveMatrix[1][3] = 0.0f;
    perspectiveMatrix[2][3] = 0.0f;
    perspectiveMatrix[3][3] = 1.0f;

    if (nearlyEqual(determinant(Mat3(perspectiveMatrix)), 0.0f))
    {
        return false;
    }

    if (!nearlyEqual(localMatrix[0][3], 0.0f) ||
        !nearlyEqual(localMatrix[1][3], 0.0f) ||
        !nearlyEqual(localMatrix[2][3], 0.0f))
    {
        const Vec4 rhs(
            localMatrix[0][3],
            localMatrix[1][3],
            localMatrix[2][3],
            localMatrix[3][3]);
        const Mat4 invPerspective = inverse(perspectiveMatrix);
        const Mat4 transposedInvPerspective = transpose(invPerspective);
        perspectiveOut = transposedInvPerspective * rhs;

        localMatrix[0][3] = 0.0f;
        localMatrix[1][3] = 0.0f;
        localMatrix[2][3] = 0.0f;
        localMatrix[3][3] = 1.0f;
    }
    else
    {
        perspectiveOut = { 0.0f, 0.0f, 0.0f, 1.0f };
    }

    translation = localMatrix[3].xyz();
    localMatrix[3] = { 0.0f, 0.0f, 0.0f, localMatrix[3].w };

    Vec3 col[3] = {
        localMatrix[0].xyz(),
        localMatrix[1].xyz(),
        localMatrix[2].xyz()
    };

    // X scale and normalize col[0]
    scale.x = length(col[0]);
    if (scale.x > kEpsilon)
    {
        col[0] /= scale.x;
    }

    // XY shear factor and make col[1] orthogonal to col[0]
    skew.z = dot(col[0], col[1]);
    col[1] -= col[0] * skew.z;

    // Y scale and normalize col[1]
    scale.y = length(col[1]);
    if (scale.y > kEpsilon)
    {
        col[1] /= scale.y;
        skew.z /= scale.y;
    }

    // XZ and YZ shears, orthogonalize col[2]
    skew.y = dot(col[0], col[2]);
    col[2] -= col[0] * skew.y;
    skew.x = dot(col[1], col[2]);
    col[2] -= col[1] * skew.x;

    // Z scale and normalize col[2]
    scale.z = length(col[2]);
    if (scale.z > kEpsilon)
    {
        col[2] /= scale.z;
        skew.y /= scale.z;
        skew.x /= scale.z;
    }

    // Ensure right-handed coordinate frame (determinant +1)
    if (dot(col[0], cross(col[1], col[2])) < 0.0f)
    {
        scale = -scale;
        col[0] = -col[0];
        col[1] = -col[1];
        col[2] = -col[2];
    }

    // Convert orthonormal rotation matrix [col[0], col[1], col[2]] to quaternion (Shepperd's method)
    // Column-major: R(row, c) == col[c][row]
    const float trace = col[0].x + col[1].y + col[2].z;
    if (trace > 0.0f)
    {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        const float invS = 1.0f / s;
        orientation.w = 0.25f * s;
        orientation.x = (col[1].z - col[2].y) * invS;
        orientation.y = (col[2].x - col[0].z) * invS;
        orientation.z = (col[0].y - col[1].x) * invS;
    }
    else if (col[0].x > col[1].y && col[0].x > col[2].z)
    {
        const float s = std::sqrt(1.0f + col[0].x - col[1].y - col[2].z) * 2.0f;
        const float invS = 1.0f / s;
        orientation.w = (col[1].z - col[2].y) * invS;
        orientation.x = 0.25f * s;
        orientation.y = (col[1].x + col[0].y) * invS;
        orientation.z = (col[2].x + col[0].z) * invS;
    }
    else if (col[1].y > col[2].z)
    {
        const float s = std::sqrt(1.0f + col[1].y - col[0].x - col[2].z) * 2.0f;
        const float invS = 1.0f / s;
        orientation.w = (col[2].x - col[0].z) * invS;
        orientation.x = (col[1].x + col[0].y) * invS;
        orientation.y = 0.25f * s;
        orientation.z = (col[2].y + col[1].z) * invS;
    }
    else
    {
        const float s = std::sqrt(1.0f + col[2].z - col[0].x - col[1].y) * 2.0f;
        const float invS = 1.0f / s;
        orientation.w = (col[0].y - col[1].x) * invS;
        orientation.x = (col[2].x + col[0].z) * invS;
        orientation.y = (col[2].y + col[1].z) * invS;
        orientation.z = 0.25f * s;
    }

    orientation = normalize(orientation);
    return true;
}

} // namespace rubia::math
