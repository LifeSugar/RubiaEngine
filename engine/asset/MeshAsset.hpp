#pragma once

#include "asset/AssetFwd.hpp"
#include "math/Aabb.hpp"
#include "math/Vec2.hpp"
#include "math/Vec3.hpp"
#include "math/Vec4.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace rubia::asset
{

/// Canonical vertex layout used by renderer-ready mesh assets.
struct Vertex
{
    math::Vec3 position = math::Vec3(0.0f);
    math::Vec3 normal = math::Vec3(0.0f);
    math::Vec2 texCoord = math::Vec2(0.0f);
    /// xyz is the tangent direction; w is the bitangent handedness.
    math::Vec4 tangent = math::Vec4(1.0f, 0.0f, 0.0f, 1.0f);
    math::Vec2 texCoord2 = math::Vec2(0.0f);
    math::Vec4 color = math::Vec4(1.0f);
    std::array<int32_t, 4> boneIds = { -1, -1, -1, -1 };
    std::array<float, 4> boneWeights = { 0.0f, 0.0f, 0.0f, 0.0f };
};

/// One independently drawable range of a mesh asset.
struct SubmeshData
{
    uint32_t firstVertex = 0;
    uint32_t vertexCount = 0;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    MaterialAssetHandle material;

    [[nodiscard]] bool indexed() const noexcept { return indexCount != 0; }
};

/// Source-independent, validated CPU mesh ready for GPU upload.
class MeshAsset final
{
public:
    struct CreateInfo
    {
        std::string name;
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<SubmeshData> submeshes;
    };

    MeshAsset() = default;
    explicit MeshAsset(CreateInfo createInfo);

    void create(CreateInfo createInfo);
    void reset() noexcept;

    [[nodiscard]] const std::string& name() const noexcept { return name_; }
    [[nodiscard]] const std::vector<Vertex>& vertices() const noexcept { return vertices_; }
    [[nodiscard]] const std::vector<uint32_t>& indices() const noexcept { return indices_; }
    [[nodiscard]] const std::vector<SubmeshData>& submeshes() const noexcept { return submeshes_; }
    /// Returns the bounds of all mesh vertices in mesh-local space.
    [[nodiscard]] const math::Aabb& localBounds() const noexcept { return localBounds_; }
    [[nodiscard]] bool empty() const noexcept
    {
        return vertices_.empty() || submeshes_.empty();
    }
    [[nodiscard]] explicit operator bool() const noexcept { return !empty(); }

private:
    std::string name_;
    std::vector<Vertex> vertices_;
    std::vector<uint32_t> indices_;
    std::vector<SubmeshData> submeshes_;
    math::Aabb localBounds_;
};

} // namespace rubia::asset
