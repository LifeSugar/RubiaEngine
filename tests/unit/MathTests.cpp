#include "asset/MeshAsset.hpp"
#include "math/Aabb.hpp"
#include "math/Frustum.hpp"
#include "math/Math.hpp"
#include "render/RenderData.hpp"

#include <cmath>
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{

using namespace rubia::math;

void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

bool closeScalar(float a, float b, float eps = 1.0e-4f)
{
    return std::fabs(a - b) <= eps;
}

bool closeVec3(const Vec3& a, const Vec3& b, float eps = 1.0e-4f)
{
    return closeScalar(a.x, b.x, eps) &&
        closeScalar(a.y, b.y, eps) &&
        closeScalar(a.z, b.z, eps);
}

bool closeVec4(const Vec4& a, const Vec4& b, float eps = 1.0e-4f)
{
    return closeScalar(a.x, b.x, eps) &&
        closeScalar(a.y, b.y, eps) &&
        closeScalar(a.z, b.z, eps) &&
        closeScalar(a.w, b.w, eps);
}

bool closeMat4(const Mat4& a, const Mat4& b, float eps = 1.0e-4f)
{
    for (std::size_t c = 0; c < 4; ++c)
    {
        if (!closeVec4(a[c], b[c], eps))
        {
            return false;
        }
    }
    return true;
}

Mat4 scalarMultiply(const Mat4& a, const Mat4& b)
{
    Mat4 r = Mat4::zero();
    for (std::size_t col = 0; col < 4; ++col)
    {
        for (std::size_t row = 0; row < 4; ++row)
        {
            float sum = 0.0f;
            for (std::size_t k = 0; k < 4; ++k)
            {
                sum += a[k][row] * b[col][k];
            }
            r[col][row] = sum;
        }
    }
    return r;
}

void testMemoryLayout()
{
    static_assert(sizeof(Vec2) == 8 && alignof(Vec2) == 4);
    static_assert(sizeof(Vec3) == 12 && alignof(Vec3) == 4);
    static_assert(sizeof(Vec4) == 16 && alignof(Vec4) == 4);
    static_assert(sizeof(Quat) == 16 && alignof(Quat) == 4);
    static_assert(sizeof(Mat3) == 36 && alignof(Mat3) == 4);
    static_assert(sizeof(Mat4) == 64 && alignof(Mat4) == 4);

    // Ensure packed GPU Vertex layout matches previous GLM 4-byte alignment
    static_assert(offsetof(rubia::asset::Vertex, position) == 0);
    static_assert(offsetof(rubia::asset::Vertex, normal) == 12);
    static_assert(offsetof(rubia::asset::Vertex, texCoord) == 24);
    static_assert(offsetof(rubia::asset::Vertex, tangent) == 32);
    static_assert(offsetof(rubia::asset::Vertex, texCoord2) == 48);
    static_assert(offsetof(rubia::asset::Vertex, color) == 56);
}

void testMatrixMultiplyAndTranspose()
{
    const Mat4 a(
        1.0f,  2.0f,  3.0f,  4.0f,
        5.0f,  6.0f,  7.0f,  8.0f,
        9.0f, 10.0f, 11.0f, 12.0f,
       13.0f, 14.0f, 15.0f, 16.0f);
    const Mat4 b(
        2.0f, -1.0f,  0.5f,  3.0f,
       -2.0f,  4.0f,  1.5f, -0.5f,
        0.25f, 3.0f, -2.0f,  1.0f,
        5.0f, -3.0f,  2.0f,  0.75f);

    const Mat4 prodSimd = a * b;
    const Mat4 prodRef = scalarMultiply(a, b);
    require(closeMat4(prodSimd, prodRef), "SIMD Mat4*Mat4 must match scalar reference");

    const Vec4 v(1.5f, -2.0f, 0.75f, 3.0f);
    const Vec4 mv = b * v;
    const Vec4 mvRef = b[0] * v.x + b[1] * v.y + b[2] * v.z + b[3] * v.w;
    require(closeVec4(mv, mvRef), "SIMD Mat4*Vec4 must match scalar reference");

    const Mat4 at = transpose(a);
    for (std::size_t c = 0; c < 4; ++c)
    {
        for (std::size_t r = 0; r < 4; ++r)
        {
            require(closeScalar(at[c][r], a[r][c]), "transpose must swap rows and columns");
        }
    }
    require(closeMat4(transpose(at), a), "double transpose must equal original");
}

void testMatrixInverse()
{
    // 1. General non-symmetric 4x4 matrix
    const Mat4 general(
        1.0f, 3.0f, 0.0f, 1.0f,
        2.0f, 4.0f, 1.0f, 0.0f,
        1.0f, 0.0f, 2.0f, 0.0f,
        0.0f, 2.0f, 1.0f, 1.0f);
    const Mat4 invGeneral = inverse(general);
    require(closeMat4(general * invGeneral, Mat4::identity(), 1.0e-4f),
            "general * inverse(general) must equal identity");
    require(closeMat4(invGeneral * general, Mat4::identity(), 1.0e-4f),
            "inverse(general) * general must equal identity");

    // 2. Permutation matrix (singular 2x2 diagonal blocks A=0, D=0)
    const Mat4 perm(
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f,
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f);
    require(closeMat4(perm * inverse(perm), Mat4::identity()),
            "inverse must handle singular 2x2 diagonal blocks");

    // 3. Perspective projection matrix
    const Mat4 proj = perspective(radians(60.0f), 16.0f / 9.0f, 0.1f, 250.0f);
    require(closeMat4(proj * inverse(proj), Mat4::identity(), 1.0e-3f),
            "projection * inverse(projection) must equal identity");

    // 4. Affine TRS matrix: general inverse vs inverseAffine
    const Quat q = normalize(Quat::fromEuler(radians(Vec3(25.0f, -40.0f, 15.0f))));
    const Mat4 trs = fromTrs(Vec3(3.0f, -5.0f, 12.0f), q, Vec3(2.0f, 0.5f, 3.0f));
    const Mat4 invTrs = inverse(trs);
    const Mat4 invTrsAffine = inverseAffine(trs);
    require(closeMat4(trs * invTrs, Mat4::identity(), 1.0e-4f),
            "TRS * inverse(TRS) must equal identity");
    require(closeMat4(invTrs, invTrsAffine, 1.0e-4f),
            "inverseAffine must match general inverse on affine matrices");
}

void testBatchMatrixOperations()
{
    constexpr std::size_t kCount = 64;
    std::vector<Mat4> a(kCount);
    std::vector<Mat4> b(kCount);
    std::vector<Mat4> out(kCount);
    std::vector<Mat4> outWithBase(kCount);

    const Mat4 base = fromTrs(
        Vec3(-2.0f, 4.0f, 1.0f),
        Quat::fromEuler(radians(Vec3(10.0f, 20.0f, 30.0f))),
        Vec3(1.5f, 1.5f, 1.5f));

    for (std::size_t i = 0; i < kCount; ++i)
    {
        const float f = static_cast<float>(i + 1) * 0.1f;
        a[i] = fromTrs(Vec3(f, -f, f * 0.5f), Quat::fromEuler(Vec3(f, f * 0.5f, -f)), Vec3(1.0f, 2.0f, 0.5f));
        b[i] = fromTrs(Vec3(-f, f * 2.0f, 1.0f), Quat::fromEuler(Vec3(-f * 0.3f, f, f * 0.2f)), Vec3(0.8f, 1.2f, 1.0f));
    }

    multiplyMatrixArray(a.data(), b.data(), out.data(), kCount);
    multiplyMatrixArrayWithBase(base, a.data(), b.data(), outWithBase.data(), kCount);

    for (std::size_t i = 0; i < kCount; ++i)
    {
        require(closeMat4(out[i], scalarMultiply(a[i], b[i]), 1.0e-4f),
                "multiplyMatrixArray element mismatch");
        require(closeMat4(outWithBase[i], scalarMultiply(base, scalarMultiply(a[i], b[i])), 1.0e-4f),
                "multiplyMatrixArrayWithBase element mismatch");
    }

    std::vector<Vec3> pts(kCount);
    std::vector<Vec3> transformed(kCount);
    for (std::size_t i = 0; i < kCount; ++i)
    {
        pts[i] = Vec3(static_cast<float>(i), -static_cast<float>(i) * 0.5f, 2.0f);
    }
    transformPoints3x4(base, pts.data(), transformed.data(), kCount);
    for (std::size_t i = 0; i < kCount; ++i)
    {
        const Vec3 ref = Vec3(base * Vec4(pts[i], 1.0f));
        require(closeVec3(transformed[i], ref, 1.0e-4f), "transformPoints3x4 mismatch");
    }
}

void testQuaternionAndDecompose()
{
    const Vec3 eulerDeg(23.0f, -37.0f, 19.0f);
    const Quat q = normalize(Quat::fromEuler(radians(eulerDeg)));
    const Vec3 extractedDeg = degrees(eulerAngles(q));
    require(closeVec3(eulerDeg, extractedDeg, 1.0e-3f),
            "Quat::fromEuler -> eulerAngles round-trip failed");

    const Vec3 v(1.0f, -2.0f, 3.0f);
    const Vec3 rotByQuat = q * v;
    const Vec3 rotByMat = Mat3::fromQuat(q) * v;
    require(closeVec3(rotByQuat, rotByMat, 1.0e-4f),
            "Quat*Vec3 must match Mat3::fromQuat(Quat)*Vec3");

    const Vec3 expectedTranslation(4.5f, -2.25f, 9.75f);
    const Vec3 expectedScale(2.0f, 0.75f, 3.5f);
    const Mat4 trs = fromTrs(expectedTranslation, q, expectedScale);

    Vec3 outScale{};
    Quat outRot{};
    Vec3 outTrans{};
    Vec3 outSkew{};
    Vec4 outPersp{};
    require(decompose(trs, outScale, outRot, outTrans, outSkew, outPersp),
            "decompose failed on valid TRS matrix");
    require(closeVec3(outTrans, expectedTranslation, 1.0e-4f), "decompose translation mismatch");
    require(closeVec3(outScale, expectedScale, 1.0e-4f), "decompose scale mismatch");
    require(closeVec3(outSkew, Vec3(0.0f), 1.0e-4f), "decompose skew must be zero for TRS");
    const Mat4 rebuilt = fromTrs(outTrans, outRot, outScale);
    require(closeMat4(trs, rebuilt, 1.0e-3f), "rebuilt TRS from decompose must match original");
}

} // namespace

int main()
{
    try
    {
        testMemoryLayout();
        testMatrixMultiplyAndTranspose();
        testMatrixInverse();
        testBatchMatrixOperations();
        testQuaternionAndDecompose();
        std::cout << "math tests passed (SSE2=" << RUBIA_MATH_SSE2
                  << ", FMA=" << RUBIA_MATH_FMA
                  << ", NEON=" << RUBIA_MATH_NEON << ")\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
