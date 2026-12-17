#pragma once

#include "rhi/Resources.hpp"

#include <array>

namespace rubia::rhi
{

/// Engine clip coordinates are Y-up, with depth in [0, 1]. Backends apply this
/// column-major correction to clip coordinates before rasterization.
/// Identity is appropriate when the backend uses the same convention.
struct ClipSpaceConvention
{
    std::array<float, 16> correction{
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1};
};

/// Resource creation is allowed on the dedicated creation worker. Implementations
/// isolate allocator/descriptor state as required. Queue submission is a separate port.
class Device
{
public:
    virtual ~Device() = default;

    virtual DeviceId id() const noexcept = 0;
    virtual DeviceLimits limits() const noexcept = 0;
    virtual ClipSpaceConvention clipSpaceConvention() const noexcept { return {}; }

    virtual BufferRef createBuffer(const BufferDesc& desc) const = 0;
    /// Only unpublished allocations or externally synchronized ranges may be written.
    virtual void writeBuffer(const BufferRef& buffer,
                             const void* bytes,
                             uint64_t size,
                             uint64_t offset = 0) const = 0;

    virtual TextureRef createTexture(const TextureDesc& desc) const = 0;
    virtual TextureViewRef createTextureView(TextureRef texture,
                                             const TextureViewDesc& desc) const = 0;
    virtual SamplerRef createSampler(const SamplerDesc& desc) const = 0;
    virtual ShaderRef createShader(const ShaderCode& code) const = 0;

    virtual BindingLayoutRef createBindingLayout(const BindingLayoutDesc& desc) const = 0;
    virtual BindingSetRef createBindingSet(const BindingSetDesc& desc) const = 0;
};

} // namespace rubia::rhi
