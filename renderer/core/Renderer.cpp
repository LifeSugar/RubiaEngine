#include "core/Renderer.hpp"
#include "core/DrawCompiler.hpp"
#include "core/PresentationFrame.hpp"

#include <stdexcept>
#include <utility>

namespace rubia::render
{
Renderer::Renderer() = default;
Renderer::~Renderer() = default;

void Renderer::initializeRenderer(rhi::Device& device, rhi::PipelineDevice& pipelines,
    rhi::UploadService& uploads, rhi::PresentationSurface& surface, rhi::FrameExecutor& executor,
    OutputMode mode, const ResourcePreparationOptions& options)
{
    scheduler_ = std::make_unique<FrameScheduler>(executor.slotCount());
    pipelineCache_ = std::make_unique<PipelineLibrary>(pipelines);
    pipelinePreparation_ = std::make_unique<PipelinePreparation>(pipelines, *pipelineCache_);
    resourcePreparation_ = std::make_unique<ResourcePreparationService>(
        device, uploads, scheduler_->pending(), options);
    outputMode_ = mode;
    uploadService_ = &uploads;
    surface_ = &surface;
    executor_ = &executor;
}

void Renderer::shutdownRenderer() noexcept
{
    resetSceneResources();
    scenePreparation_.reset();
    resourcePreparation_.reset();
    pipelinePreparation_.reset();
    pipelineCache_.reset();
    scheduler_.reset();
    uploadService_ = nullptr;
    executor_ = nullptr;
    surface_ = nullptr;
    recordingFrame_ = false;
    outputMode_ = OutputMode::Runtime;
    currentFrame_ = 0;
}

void Renderer::resetSceneBindings() noexcept
{
    presentPipeline_.reset();
    graphicsPipeline_.reset();
    scenePipelineDescription_ = {};
    if (pipelinePreparation_) pipelinePreparation_->cancelAll();
    if (pipelineCache_) pipelineCache_->clear();
    outputBindings_.reset();
    frameDataResources_.reset();
    presentOutputTransferFunction_ = 0;
    stagedViewId_ = {};
    stagedViewGpuDataRevision_ = 0;
}

rhi::PipelineRef Renderer::cachedPipeline(const rhi::GraphicsPipelineDesc& description)
{
    if (!pipelineCache_) throw std::logic_error("renderer pipeline cache is not initialized");
    return pipelineCache_->getOrCreate(description);
}

render::PipelineLibrary::Statistics Renderer::pipelineCacheStatistics() const
{
    return pipelineCache_ ? pipelineCache_->statistics() : render::PipelineLibrary::Statistics{};
}

render::PipelinePreparationResult Renderer::prewarmScenePipelines(
    const render::RenderAssetStore& resources, const std::vector<asset::MaterialAssetHandle>& materials)
{
    if (!pipelinePreparation_ || !hasSceneResources())
        return {render::ResourcePreparationCode::InvalidRequest, {}, "pipeline prewarming requires a scene pass"};
    try
    {
        const auto& pass = scenePipelineDescription_;
        std::vector<rhi::GraphicsPipelineDesc> descriptions;
        descriptions.reserve(materials.size());
        for (auto handle : materials)
        {
            const auto& material = resources.material(handle);
            const auto prepared = resources.materialTemplateForMaterial(handle);
            if (!prepared) throw std::invalid_argument("material has no resident template");
            descriptions.push_back(render::DrawCompiler::describeMaterialPipeline(*prepared,
                render::makePipelineVariantKey(material.materialTemplate(), material.renderState()), pass));
        }
        return pipelinePreparation_->request(std::move(descriptions));
    }
    catch (const std::exception& error)
    {
        return {render::ResourcePreparationCode::InvalidRequest, {}, error.what()};
    }
}
render::PipelinePreparationStatus Renderer::pipelinePreparationStatus(render::PipelinePreparationTicket ticket) const
{
    if (!pipelinePreparation_) throw std::out_of_range("pipeline preparation is not initialized");
    return pipelinePreparation_->status(ticket);
}
void Renderer::cancelPipelinePreparation(render::PipelinePreparationTicket ticket)
{
    if (!pipelinePreparation_) throw std::out_of_range("pipeline preparation is not initialized");
    pipelinePreparation_->cancel(ticket);
}
void Renderer::releasePipelinePreparation(render::PipelinePreparationTicket ticket)
{
    if (!pipelinePreparation_) throw std::out_of_range("pipeline preparation is not initialized");
    pipelinePreparation_->release(ticket);
}

void Renderer::beginScenePreparation(
    render::RenderAssetStore& renderAssets, render::SceneResourceRequest request)
{
    if (!*this || hasSceneResources() ||
        (scenePreparation_ && scenePreparation_->ownsResources()) || !renderAssets.empty() ||
        (resourcePreparation_ && !resourcePreparation_->empty()))
    {
        throw std::logic_error("scene preparation requires presentation and an empty scene/cache");
    }
    scenePreparation_ = std::make_unique<render::ScenePreparationSession>(
        *this, renderAssets, *resourcePreparation_, std::move(request));
    scenePreparation_->begin();
}

bool Renderer::canPrepareResources() const noexcept
{
    return resourcePreparation_ && executor_ && !presentationFailed() && !recordingFrame_ &&
        (!scenePreparation_ || !scenePreparation_->ownsResources());
}

render::ResourcePreparationService& Renderer::resourcePreparationService()
{
    if (!resourcePreparation_) throw std::out_of_range("resource preparation is not initialized");
    return *resourcePreparation_;
}

void Renderer::advanceResourcePreparation()
{
    if (recordingFrame_) throw std::logic_error("cannot publish resources during frame recording");
    if (!uploadService_)
    {
        return;
    }
    uploadService_->tick();
    resourcePreparation_->advance();
    if (scenePreparation_)
    {
        scenePreparation_->advance();
    }
    if (pipelinePreparation_) pipelinePreparation_->advance();
}

render::ResourcePreparationResult Renderer::prepareTexture(
    render::RenderAssetStore& cache, asset::AssetSnapshot<asset::TextureAsset> source)
{
    if (!resourcePreparation_ || (scenePreparation_ && scenePreparation_->ownsResources()))
    {
        return {render::ResourcePreparationCode::InvalidRequest,
                {},
                "texture preparation requires presentation and no scene preparation"};
    }
    return resourcePreparation_->prepareTexture(cache, std::move(source));
}

render::ResourcePreparationResult Renderer::prepareMesh(render::RenderAssetStore& cache,
                                                              asset::AssetSnapshot<asset::MeshAsset> source)
{
    if (!resourcePreparation_ || (scenePreparation_ && scenePreparation_->ownsResources()))
    {
        return {render::ResourcePreparationCode::InvalidRequest,
                {},
                "mesh preparation requires presentation and no scene preparation"};
    }
    return resourcePreparation_->prepareMesh(cache, std::move(source));
}

render::ResourcePreparationResult Renderer::prepareShader(
    render::RenderAssetStore& cache, asset::AssetSnapshot<asset::ShaderAsset> source)
{
    if (!resourcePreparation_ || (scenePreparation_ && scenePreparation_->ownsResources()))
    {
        return {render::ResourcePreparationCode::InvalidRequest,
                {},
                "resource preparation requires presentation and no scene preparation"};
    }
    return resourcePreparation_->prepareShader(cache, std::move(source));
}
render::ResourcePreparationResult Renderer::prepareShaderProgram(
    render::RenderAssetStore& cache, asset::AssetSnapshot<asset::ShaderProgramAsset> source)
{
    if (!resourcePreparation_ || (scenePreparation_ && scenePreparation_->ownsResources()))
    {
        return {render::ResourcePreparationCode::InvalidRequest,
                {},
                "resource preparation requires presentation and no scene preparation"};
    }
    return resourcePreparation_->prepareShaderProgram(cache, std::move(source));
}
render::ResourcePreparationResult Renderer::prepareMaterialTemplate(
    render::RenderAssetStore& cache, asset::AssetSnapshot<asset::MaterialTemplateAsset> source)
{
    if (!resourcePreparation_ || (scenePreparation_ && scenePreparation_->ownsResources()))
    {
        return {render::ResourcePreparationCode::InvalidRequest,
                {},
                "resource preparation requires presentation and no scene preparation"};
    }
    return resourcePreparation_->prepareMaterialTemplate(cache, std::move(source));
}
render::ResourcePreparationResult Renderer::prepareMaterial(
    render::RenderAssetStore& cache, asset::AssetSnapshot<asset::MaterialAsset> source)
{
    if (!resourcePreparation_ || (scenePreparation_ && scenePreparation_->ownsResources()))
    {
        return {render::ResourcePreparationCode::InvalidRequest,
                {},
                "resource preparation requires presentation and no scene preparation"};
    }
    return resourcePreparation_->prepareMaterial(cache, std::move(source));
}
void Renderer::setResourcePublicationTransaction(render::ResourcePreparationTicket ticket,
    std::shared_ptr<render::ResourcePublicationTransaction> publication)
{
    if (!resourcePreparation_) throw std::logic_error("resource preparation is unavailable");
    resourcePreparation_->setPublicationTransaction(ticket, std::move(publication));
}

render::ResourcePreparationStatus Renderer::resourcePreparationStatus(
    render::ResourcePreparationTicket ticket) const
{
    if (!resourcePreparation_)
    {
        throw std::out_of_range("unknown resource preparation ticket");
    }
    return resourcePreparation_->status(ticket);
}

void Renderer::cancelResourcePreparation(render::ResourcePreparationTicket ticket)
{
    if (!resourcePreparation_)
    {
        throw std::out_of_range("unknown resource preparation ticket");
    }
    resourcePreparation_->cancel(ticket);
}

void Renderer::releaseResourcePreparation(render::ResourcePreparationTicket ticket)
{
    if (!resourcePreparation_)
    {
        throw std::out_of_range("unknown resource preparation ticket");
    }
    resourcePreparation_->release(ticket);
}

render::ScenePreparationStatus Renderer::scenePreparationStatus() const
{
    return scenePreparation_ ? scenePreparation_->status() : render::ScenePreparationStatus{};
}

void Renderer::activatePreparedScene()
{
    if (!scenePreparation_)
    {
        throw std::logic_error("no scene preparation to activate");
    }
    scenePreparation_->activate();
}

void Renderer::cancelScenePreparation() noexcept
{
    if (scenePreparation_)
    {
        scenePreparation_->cancel();
    }
}

void Renderer::releasePreparedSceneResources() noexcept
{
    releaseSceneResources();
}

void Renderer::resetSceneResources() noexcept
{
    if (scenePreparation_ && scenePreparation_->ownsResources())
    {
        scenePreparation_->cancel();
        return;
    }
    releaseSceneResources();
}

void Renderer::retireExternalResource(std::shared_ptr<const void> resource)
{
    if (!*this || !resource)
        throw std::invalid_argument("retirement requires a renderer and an owned resource");
    scheduler_->pending().retire(std::move(resource));
}

void Renderer::drainRetiredResources()
{
    waitIdle();
    collectRetiredResourcesAfterIdle();
}

Renderer::RenderResult Renderer::render(
    const render::RenderFrame& frameData,
    const render::RenderAssetStore& renderAssets,
    const render::GuiOverlay* uiDrawData)
{
    if (!sceneReady())
    {
        throw std::logic_error("scene resources are not ready");
    }
    return renderFrame(&frameData, &renderAssets, uiDrawData);
}

Renderer::RenderResult Renderer::renderGui(const render::GuiOverlay* uiDrawData)
{
    return renderFrame(nullptr, nullptr, uiDrawData);
}

Renderer::RenderResult Renderer::renderFrame(
    const render::RenderFrame* sceneFrame,
    const render::RenderAssetStore* renderAssets,
    const render::GuiOverlay* uiDrawData)
{
    if (!*this)
    {
        throw std::logic_error("cannot render with an uninitialized Renderer");
    }
    if (presentationFailed()) throw std::logic_error("presentation session failed; recreate it before rendering");
    if (recordingFrame_) throw std::logic_error("recursive frame recording");
    recordingFrame_ = true;
    struct RecordingScope { bool& active; ~RecordingScope() { active = false; } } recordingScope{recordingFrame_};
    render::PreparedDrawList drawList;
    if (sceneFrame != nullptr)
    {
        const render::RenderFrame& frameData = *sceneFrame;
        if (frameData.renderList.size() >
            frameDataResources_.objectCapacity())
        {
            throw std::invalid_argument(
                "RenderFrame exceeds Renderer object capacity");
        }
        if (!frameData.view.id || frameData.view.gpuDataRevision == 0)
        {
            throw std::invalid_argument(
                "RenderFrame contains an invalid RenderView identity or revision");
        }

        if (frameData.renderList.objectData.size() !=
            frameData.renderList.size())
        {
            throw std::invalid_argument(
                "RenderList object-data count does not match its draw count");
        }
        drawList = compileDrawList(frameData.renderList, *renderAssets);
    }

    const auto result = render::executePresentationFrame(*surface_, *executor_,
        *scheduler_, currentFrame_, [&](rhi::AcquiredFrame& acquired, rhi::CommandEncoder& commands)
        {
            FramePasses passes;
            passes.presentation = &acquired.target();
            if (sceneFrame)
            {
                updateFrameData(currentFrame_, *sceneFrame);
                passes.frameBindings = frameDataResources_.bindingSet(currentFrame_);
                passes.outputBindings = outputBindings_.set(currentFrame_);
                passes.outputPipeline = presentPipeline_;
                passes.outputTransfer = outputMode_ == OutputMode::Runtime
                    ? outputTransferFunction(acquired.output().format,
                        acquired.output().colorSpace == rhi::OutputColorSpace::SrgbNonlinear)
                    : presentOutputTransferFunction_;
            }
            recordPasses(acquired, commands, currentFrame_, passes, sceneFrame ? &drawList : nullptr, uiDrawData);
        });
    if (result.submitted) currentFrame_ = (currentFrame_ + 1) % frameCount();
    if (result.status == rhi::PresentationStatus::SurfaceLost)
        throw std::runtime_error("presentation surface lost; recreate the window presentation session");
    const bool reconfigure = result.status == rhi::PresentationStatus::NeedsReconfigure ||
        result.status == rhi::PresentationStatus::Suboptimal;
    if (!result.submitted) return reconfigure ? RenderResult::NeedsResize : RenderResult::Skipped;
    return reconfigure ? RenderResult::RenderedNeedsResize : RenderResult::Rendered;
}

bool Renderer::sceneReady() const noexcept
{
    return (!scenePreparation_ || !scenePreparation_->ownsResources()) && hasSceneResources();
}

void Renderer::collectRetiredResourcesAfterIdle()
{
    if (executor_) executor_->resetCommandsAfterIdle();
    if (scheduler_) scheduler_->collectAfterIdle();
}

render::PreparedDrawList Renderer::compileDrawList(const render::RenderList& source,
                                              const render::RenderAssetStore& resources)
{
    if (!pipelineCache_ || !hasSceneResources() || !frameDataResources_.bindingLayout())
        throw std::logic_error("draw compilation requires initialized scene resources");
    return render::DrawCompiler{}.compile(source, resources, scenePipelineDescription_, *pipelineCache_);
}

void Renderer::updateFrameData(
    uint32_t frameIndex,
    const render::RenderFrame& frame)
{
    if (frame.view.id != stagedViewId_ ||
        frame.view.gpuDataRevision != stagedViewGpuDataRevision_)
    {
        frameDataResources_.setCameraData(frame.view.gpuData);
        stagedViewId_ = frame.view.id;
        stagedViewGpuDataRevision_ = frame.view.gpuDataRevision;
    }

    if (!frame.renderList.objectData.empty())
    {
        frameDataResources_.setObjectData(
            frame.renderList.objectData.data(),
            static_cast<uint32_t>(frame.renderList.objectData.size()));
    }
    frameDataResources_.sync(frameIndex);
}

} // namespace rubia::render
