#include "vulkan/VulkanRenderer.hpp"
#include "vulkan/DefaultPipelineFactory.hpp"
#include "vulkan/VulkanCommandEncoder.hpp"
#include "vulkan/VulkanContext.hpp"
#include "vulkan/VulkanGuiCommandContext.hpp"

#include <optional>
#include <stdexcept>
#include <utility>

namespace rubia::rhi::vulkan
{
VulkanRenderer::VulkanRenderer() = default;

VulkanRenderer::VulkanRenderer(const CreateInfo& createInfo)
{
    create(createInfo);
}

VulkanRenderer::~VulkanRenderer()
{
    reset();
}

void VulkanRenderer::create(const CreateInfo& createInfo)
{
    createPresentation(createInfo);
    try
    {
        createSceneResources(createInfo.graphicsPipeline,
            createInfo.presentPipeline, createInfo.maxRenderObjects);
    }
    catch (...)
    {
        reset();
        throw;
    }
}

void VulkanRenderer::createPresentation(const CreateInfo& createInfo)
{
    if (createInfo.context == nullptr || !*createInfo.context)
    {
        throw std::invalid_argument(
            "cannot create VulkanRenderer with an invalid VulkanContext");
    }
    if (createInfo.framebufferExtent.width == 0 ||
        createInfo.framebufferExtent.height == 0)
    {
        throw std::invalid_argument(
            "cannot create VulkanRenderer with an empty framebuffer extent");
    }
    if (createInfo.framesInFlight == 0)
    {
        throw std::invalid_argument(
            "VulkanRenderer requires at least one frame in flight");
    }
    if (createInfo.maxRenderObjects == 0)
    {
        throw std::invalid_argument(
            "VulkanRenderer requires a non-zero render object capacity");
    }

    if (!render::validMaterialParameterMemory(createInfo.resourcePreparation.material.parameterMemory))
        throw std::invalid_argument("invalid material parameter memory policy");
    reset();
    context_ = createInfo.context;

    try
    {
        const Device& device = context_->device();
        resourceDevice_ = std::make_unique<VulkanResourceDevice>(device);
        presentation_ = std::make_unique<VulkanPresentation>(device, resourceDevice_->id(),
            context_->surface(), createInfo.framesInFlight);
        presentation_->configure({createInfo.framebufferExtent.width, createInfo.framebufferExtent.height});
        pipelineDevice_ = std::make_unique<VulkanPipelineDevice>(*resourceDevice_);
        uploads_ = std::make_unique<VulkanUploadService>(device);
        resourceUploads_ = std::make_unique<VulkanUploadAdapter>(*uploads_);
        initializeRenderer(*resourceDevice_, *pipelineDevice_, *resourceUploads_, *presentation_,
            *presentation_, createInfo.outputMode, createInfo.resourcePreparation);
    }
    catch (...)
    {
        reset();
        throw;
    }
}

rhi::PipelineRef VulkanRenderer::preparePipeline(const GraphicsPipeline::CreateInfo& info)
{
    if (!resourceDevice_) throw std::logic_error("renderer pipeline cache is not initialized");
    return cachedPipeline(describeGraphicsPipeline(info, *resourceDevice_));
}

void VulkanRenderer::createSceneResources(
    const GraphicsPipeline::CreateInfo& graphicsPipeline,
    const GraphicsPipeline::CreateInfo& presentPipeline,
    uint32_t maxRenderObjects)
{
    if (!*this || hasSceneResources() || maxRenderObjects == 0)
    {
        throw std::logic_error("scene initialization requires presentation and no active scene");
    }
    pipelineCreateInfo_ = graphicsPipeline;
    presentPipelineCreateInfo_ = presentPipeline;
    try
    {
        const Device& device = context_->device();
        const uint32_t count = frameCount();
        frameDataResources_.create(*resourceDevice_, count, maxRenderObjects);
        targets_.create(device, *resourceDevice_, extent(), count, outputMode(), outputBindings_);
        presentOutputTransferFunction_ = render::outputTransferFunction(presentation_->output().format,
            presentation_->output().colorSpace == rhi::OutputColorSpace::SrgbNonlinear);
        scenePipelineDescription_ = describeGraphicsPipeline(makePipelineCreateInfo(), *resourceDevice_);
        graphicsPipeline_ = cachedPipeline(scenePipelineDescription_);
        presentPipeline_ = preparePipeline(makePresentPipelineCreateInfo());
    }
    catch (...)
    {
        releaseSceneResources();
        throw;
    }
}

void VulkanRenderer::createPreparedSceneResources(
    std::shared_ptr<const render::PreparedMaterialTemplate> material,
    std::shared_ptr<const render::PreparedShaderProgram> present, uint32_t maxRenderObjects)
{
    createSceneResources(makeDefaultScenePipeline(material->program(), material->layoutReference()),
        makeDefaultPresentPipeline(std::move(present)), maxRenderObjects);
}

void VulkanRenderer::releaseSceneResources() noexcept
{
    if (context_ != nullptr)
    {
        context_->waitIdle();
        collectRetiredResourcesAfterIdle();
    }
    resetSceneBindings();
    targets_.reset();
    pipelineCreateInfo_ = {};
    presentPipelineCreateInfo_ = {};
}

void VulkanRenderer::reset() noexcept
{
    shutdownRenderer();
    resourceUploads_.reset();
    if (uploads_) uploads_->shutdown();
    uploads_.reset();
    pipelineDevice_.reset();
    presentation_.reset();
    resourceDevice_.reset();
    context_ = nullptr;
}

void VulkanRenderer::waitIdle() const
{
    if (context_ != nullptr)
    {
        context_->waitIdle();
    }
}

void VulkanRenderer::resize(VkExtent2D framebufferExtent)
{
    if (!*this)
    {
        throw std::logic_error("cannot resize an uninitialized VulkanRenderer");
    }
    if (framebufferExtent.width == 0 || framebufferExtent.height == 0)
    {
        throw std::invalid_argument(
            "cannot resize VulkanRenderer to an empty framebuffer extent");
    }

    const Device& device = context_->device();
    device.waitIdle();

    // Recorded commands reference the old framebuffers and render pass.
    collectRetiredResourcesAfterIdle();

    presentation_->configure({framebufferExtent.width, framebufferExtent.height});
    if (!hasSceneResources())
    {
        return;
    }

    const auto renderExtent = outputMode() == OutputMode::Editor ? targets_.viewport(0).extent() : extent();
    targets_.resize(device, *resourceDevice_, renderExtent, outputBindings_);
    presentOutputTransferFunction_ =
        render::outputTransferFunction(presentation_->output().format,
            presentation_->output().colorSpace == rhi::OutputColorSpace::SrgbNonlinear);

    if (outputMode() == OutputMode::Runtime)
    {
        // The complete key decides compatibility, including recreated pass/layout objects.
        presentPipeline_ = preparePipeline(makePresentPipelineCreateInfo());
    }
}

void VulkanRenderer::resizeEditorViewport(VkExtent2D extent)
{
    if (!*this)
    {
        throw std::logic_error(
            "cannot resize an uninitialized VulkanRenderer");
    }
    if (outputMode() != OutputMode::Editor)
    {
        throw std::logic_error(
            "cannot resize an Editor viewport in Runtime output mode");
    }
    if (extent.width == 0 || extent.height == 0)
    {
        throw std::invalid_argument(
            "cannot resize the Editor viewport to an empty extent");
    }

    if (!hasSceneResources())
    {
        return;
    }
    const VkExtent2D currentExtent = targets_.viewport(0).extent();
    if (currentExtent.width == extent.width &&
        currentExtent.height == extent.height)
    {
        return;
    }

    drainRetiredResources();
    targets_.resize(context_->device(), *resourceDevice_, extent, outputBindings_);
}

bool VulkanRenderer::hasSceneResources() const noexcept
{
    return *this && frameDataResources_.frameCount() == frameCount() &&
        targets_.ready(frameCount(), outputMode()) && outputBindings_.layout() &&
        outputBindings_.size() == frameCount() && graphicsPipeline_ && presentPipeline_;
}

VulkanRenderer::EditorViewportOutput
VulkanRenderer::editorViewportOutput(uint32_t frameIndex) const
{
    return targets_.viewportOutput(frameIndex);
}

GraphicsPipeline::CreateInfo VulkanRenderer::makePipelineCreateInfo() const
{
    GraphicsPipeline::CreateInfo createInfo = pipelineCreateInfo_;
    createInfo.renderPass = targets_.scenePass().reference();
    // Pass-owned state is shared by bootstrap, prewarm and per-material draws.
    createInfo.multisample.samples = static_cast<VkSampleCountFlagBits>(render::sceneSamples);
    createInfo.descriptorSetLayouts.insert(
        createInfo.descriptorSetLayouts.begin(),
        nativeBindingLayout(frameDataResources_.bindingLayout()));
    return createInfo;
}

GraphicsPipeline::CreateInfo
VulkanRenderer::makePresentPipelineCreateInfo() const
{
    GraphicsPipeline::CreateInfo createInfo = presentPipelineCreateInfo_;
    createInfo.renderPass = outputMode() == OutputMode::Editor
        ? targets_.viewportPass().reference()
        : presentation_->renderPassReference();
    createInfo.descriptorSetLayouts.insert(
        createInfo.descriptorSetLayouts.begin(),
        nativeBindingLayout(outputBindings_.layout()));
    return createInfo;
}

void VulkanRenderer::recordPasses(rhi::AcquiredFrame& presentation,
    rhi::CommandEncoder& commands, uint32_t frameIndex, render::FramePasses& passes,
    const render::PreparedDrawList* drawList, const render::GuiOverlay* uiDrawData)
{
    VulkanGuiCommandContext guiContext{presentation_->commandBuffer(presentation)};
    std::optional<VulkanPassTarget> scene, viewport;
    if (drawList)
    {
        const auto& target = targets_.scene(frameIndex);
        scene.emplace(resourceDevice_->id(), targets_.scenePass().reference(), target.framebuffer(), target.extent());
        passes.scene = &*scene;
        passes.sceneResolve = target.texture(render::sceneResolveAttachment);
        if (outputMode() == OutputMode::Editor)
        {
            const auto& output = targets_.viewport(frameIndex);
            viewport.emplace(resourceDevice_->id(), targets_.viewportPass().reference(), output.framebuffer(), output.extent());
            passes.viewport = &*viewport;
        }
    }
    render::recordFramePipeline(commands, outputMode(), passes, drawList, uiDrawData, guiContext);
}

} // namespace rubia::rhi::vulkan
