#pragma once
#include "render/ResourcePreparation.hpp"
#include "core/FrameScheduler.hpp"
#include "core/RenderResult.hpp"
#include "core/TextureOutput.hpp"
#include "resources/ResourcePreparationSession.hpp"

#include "asset/AssetSnapshot.hpp"
#include "render/RenderFrame.hpp"
#include "render/SceneResourcePreparation.hpp"
#include "render/ResourcePreparationOptions.hpp"
#include "core/FrameBindings.hpp"
#include "passes/FramePipeline.hpp"
#include "passes/OutputBindings.hpp"
#include "pipeline/PipelineLibrary.hpp"
#include "resources/RenderAssetStore.hpp"
#include "core/PreparedDrawList.hpp"
#include "resources/ScenePreparationSession.hpp"
#include "pipeline/PipelinePreparation.hpp"
#include "render/ResourcePreparationTypes.hpp"

#include <cstdint>
#include <memory>
#include <vector>

#include "render/GuiOverlay.hpp"

#include "rhi/Presentation.hpp"
#include "rhi/UploadService.hpp"

namespace rubia::render
{
/// Shared renderer session. Backends bind their RHI services after creation
/// and detach them before destroying any device-owned objects.
class Renderer : public ResourcePreparationHost
{
public:
    ~Renderer() override;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    using OutputMode = render::OutputMode;

    using RenderResult = render::RenderResult;
    static constexpr bool wasSubmitted(RenderResult result) noexcept { return render::wasSubmitted(result); }
    static constexpr bool needsResize(RenderResult result) noexcept { return render::needsResize(result); }

    /// Main-thread-only preparation into an empty scene/cache. The cache must
    /// outlive this renderer and remain untouched during preparation. CPU assets
    /// are retained until activation, cancellation, or failure.
    void beginScenePreparation(
        render::RenderAssetStore& renderAssets, render::SceneResourceRequest request);
    // Called once per frame, including when no scene is loading.
    void advanceResourcePreparation() override;
    bool canPrepareResources() const noexcept override;
    render::ResourcePreparationService& resourcePreparationService() override;
    render::PipelineLibrary::Statistics pipelineCacheStatistics() const;
    /// Captures resident material versions for the current scene pass. No PSO creation here.
    render::PipelinePreparationResult prewarmScenePipelines(const render::RenderAssetStore& resources,
        const std::vector<asset::MaterialAssetHandle>& materials) override;
    render::PipelinePreparationStatus pipelinePreparationStatus(render::PipelinePreparationTicket ticket) const override;
    void cancelPipelinePreparation(render::PipelinePreparationTicket ticket) override;
    void releasePipelinePreparation(render::PipelinePreparationTicket ticket) override;
    /// Resolves resident draws and synchronously warms missing pipelines for the scene pass.
    /// The result borrows mesh/material residency and must be consumed before publication.
    [[nodiscard]] render::PreparedDrawList compileDrawList(const render::RenderList& source,
                                                const render::RenderAssetStore& resources);
    // Versioned asset/dependency preparation; call before recording frame commands. Cache
    // must outlive the ticket and all published GPU uses. Replaced owners and
    // texture binding versions retire via frame fences.
    render::ResourcePreparationResult prepareTexture(render::RenderAssetStore& cache,
                                                     asset::AssetSnapshot<asset::TextureAsset> source);
    render::ResourcePreparationResult prepareMesh(render::RenderAssetStore& cache,
                                                  asset::AssetSnapshot<asset::MeshAsset> source);
    render::ResourcePreparationResult prepareShader(render::RenderAssetStore& cache,
                                                    asset::AssetSnapshot<asset::ShaderAsset> source);
    render::ResourcePreparationResult prepareShaderProgram(
        render::RenderAssetStore& cache, asset::AssetSnapshot<asset::ShaderProgramAsset> source);
    render::ResourcePreparationResult prepareMaterialTemplate(
        render::RenderAssetStore& cache, asset::AssetSnapshot<asset::MaterialTemplateAsset> source);
    render::ResourcePreparationResult prepareMaterial(render::RenderAssetStore& cache,
                                                      asset::AssetSnapshot<asset::MaterialAsset> source);

    // Attach an exclusive main-thread transaction before creation is dispatched.
    // Its final commit brackets ordinary asynchronous preparation publication.
    void setResourcePublicationTransaction(render::ResourcePreparationTicket,
        std::shared_ptr<render::ResourcePublicationTransaction>);
    render::ResourcePreparationStatus resourcePreparationStatus(render::ResourcePreparationTicket ticket) const;
    void cancelResourcePreparation(render::ResourcePreparationTicket ticket);
    void releaseResourcePreparation(render::ResourcePreparationTicket ticket);

    [[nodiscard]] render::ScenePreparationStatus scenePreparationStatus() const;
    /// Publishes ready GPU resources; caller then publishes matching CPU content.
    void activatePreparedScene();
    /// Cancels pending/ready work and safely releases its partial resources.
    /// May wait for in-flight uploads. Activated scene resources are unaffected.
    void cancelScenePreparation() noexcept;
    void releasePreparedSceneResources() noexcept override;
    /// Releases scene resources while keeping the GUI presentation alive.
    void resetSceneResources() noexcept;
    [[nodiscard]] bool sceneReady() const noexcept;
    virtual void waitIdle() const = 0;
    /// Retains a backend-owned registration until a future frame fence completes.
    /// Call outside command recording, before any future use switches to its replacement.
    void retireExternalResource(std::shared_ptr<const void> resource);
    /// Explicit blocking drain, required before shutting down an external backend
    /// whose resources are awaiting retirement here.
    void drainRetiredResources();

    /// Records, submits, and presents one scene snapshot.
    [[nodiscard]] RenderResult render(
        const render::RenderFrame& frame,
        const render::RenderAssetStore& renderAssets,
        const render::GuiOverlay* uiDrawData = nullptr);
    [[nodiscard]] RenderResult renderGui(const render::GuiOverlay* uiDrawData);

    /// Returns the frame slot that will be used by the next render call.
    [[nodiscard]] uint32_t currentFrameIndex() const noexcept
    {
        return currentFrame_;
    }
    [[nodiscard]] uint32_t frameCount() const noexcept
    {
        return executor_ ? executor_->slotCount() : 0;
    }
    [[nodiscard]] OutputMode outputMode() const noexcept
    {
        return outputMode_;
    }

    [[nodiscard]] explicit operator bool() const noexcept { return frameCount() != 0; }

protected:
    Renderer();
    void initializeRenderer(rhi::Device&, rhi::PipelineDevice&, rhi::UploadService&,
        rhi::PresentationSurface&, rhi::FrameExecutor&, OutputMode, const ResourcePreparationOptions&);
    void shutdownRenderer() noexcept;
    virtual bool presentationFailed() const noexcept = 0;
    virtual bool hasSceneResources() const noexcept = 0;
    virtual void releaseSceneResources() noexcept = 0;
    // Native pass targets and GUI command handles are borrowed only during recording.
    virtual void recordPasses(rhi::AcquiredFrame&, rhi::CommandEncoder&, uint32_t slot,
        FramePasses&, const PreparedDrawList*, const GuiOverlay*) = 0;
    void resetSceneBindings() noexcept;
    rhi::PipelineRef cachedPipeline(const rhi::GraphicsPipelineDesc&);
    /// Requires device idle; resets recorded uses before releasing retired owners.
    void collectRetiredResourcesAfterIdle();

    FrameBindings frameDataResources_;
    OutputBindings outputBindings_;
    rhi::PipelineRef graphicsPipeline_;
    rhi::PipelineRef presentPipeline_;
    rhi::GraphicsPipelineDesc scenePipelineDescription_;
    uint32_t presentOutputTransferFunction_ = 0;

private:
    [[nodiscard]] RenderResult renderFrame(
        const render::RenderFrame* frame,
        const render::RenderAssetStore* renderAssets,
        const render::GuiOverlay* uiDrawData);
    /// Stages and uploads camera and object data for one frame slot.
    void updateFrameData(uint32_t frameIndex, const render::RenderFrame& frame);

    rhi::PresentationSurface* surface_ = nullptr;
    rhi::FrameExecutor* executor_ = nullptr;
    rhi::UploadService* uploadService_ = nullptr;
    OutputMode outputMode_ = OutputMode::Runtime;
    std::unique_ptr<render::PipelineLibrary> pipelineCache_;
    std::unique_ptr<render::PipelinePreparation> pipelinePreparation_;
    /// Generic scheduler owns retirement independently of presentation images.
    std::unique_ptr<render::FrameScheduler> scheduler_;
    bool recordingFrame_ = false;
    /// Frame slot selected for the next submission.
    uint32_t currentFrame_ = 0;
    /// Identity of the view whose GPU payload is currently staged.
    render::RenderViewId stagedViewId_{};
    /// Revision of the currently staged view GPU payload.
    uint64_t stagedViewGpuDataRevision_ = 0;
    std::unique_ptr<render::ResourcePreparationService> resourcePreparation_;
    std::unique_ptr<render::ScenePreparationSession> scenePreparation_;
};

} // namespace rubia::render
