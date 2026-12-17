#pragma once

#include "resources/PreparedAssets.hpp"
#include "vulkan/GraphicsPipeline.hpp"

namespace rubia::rhi::vulkan
{

[[nodiscard]] GraphicsPipeline::CreateInfo makeDefaultScenePipeline(
    std::shared_ptr<const render::PreparedShaderProgram> program,
    rhi::BindingLayoutRef materialDescriptorSetLayout);

[[nodiscard]] GraphicsPipeline::CreateInfo makeDefaultPresentPipeline(
    std::shared_ptr<const render::PreparedShaderProgram> program);

} // namespace rubia::rhi::vulkan
