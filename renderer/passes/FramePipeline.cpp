#include "passes/FramePipeline.hpp"

#include "core/DrawRecorder.hpp"
#include "render/RenderData.hpp"

#include <stdexcept>

namespace rubia::render
{
namespace
{

constexpr uint32_t kHardwareSrgbTransfer = 0;
constexpr uint32_t kManualSrgbEncodeTransfer = 1;
constexpr int32_t kNoAttachment = -1;

rhi::RenderPassDesc makePassDesc(const rhi::PassTarget* target, bool includeDepthClear)
{
    if (!target)
    {
        throw std::invalid_argument("frame is missing a render target");
    }

    rhi::RenderPassDesc desc{target, {rhi::ClearValue{}}};
    if (includeDepthClear)
    {
        rhi::ClearValue depthClear;
        depthClear.depthStencil = true;
        desc.clears.push_back(depthClear);
    }
    return desc;
}

void recordFullscreenOutput(rhi::RenderEncoder& commands,
                            const FramePasses& frame,
                            const rhi::PassTarget& target,
                            uint32_t transferFunction)
{
    commands.bindPipeline(frame.outputPipeline);
    commands.setViewport({
        0.0f,
        0.0f,
        static_cast<float>(target.width()),
        static_cast<float>(target.height()),
        0.0f,
        1.0f});
    commands.setScissor({0, 0, target.width(), target.height()});
    commands.bindResources(0, frame.outputBindings);

    PresentPushConstants constants{};
    constants.outputTransferFunction = transferFunction;
    commands.setConstants(
        rhi::shaderStageMask(rhi::ShaderStage::Fragment),
        0,
        sizeof(constants),
        &constants);

    commands.draw(3, 1, 0, 0);
}

} // namespace

rhi::RenderPassLayoutDesc scenePassLayout(rhi::Format color, rhi::Format depth)
{
    rhi::AttachmentDesc colorMsaa;
    colorMsaa.format = color;
    colorMsaa.samples = sceneSamples;
    colorMsaa.store = rhi::StoreOp::Discard;
    colorMsaa.after = {rhi::AccessUsage::ColorWrite};

    rhi::AttachmentDesc depthMsaa = colorMsaa;
    depthMsaa.format = depth;
    depthMsaa.after = {rhi::AccessUsage::DepthReadWrite};

    rhi::AttachmentDesc resolve = colorMsaa;
    resolve.samples = 1;
    resolve.load = rhi::LoadOp::Discard;
    resolve.store = rhi::StoreOp::Store;

    return {
        {colorMsaa, depthMsaa, resolve},
        {{sceneColorAttachment, sceneResolveAttachment}},
        sceneDepthAttachment};
}

rhi::RenderPassLayoutDesc editorOutputPassLayout(rhi::Format color)
{
    rhi::AttachmentDesc output;
    output.format = color;
    output.after = {
        rhi::AccessUsage::ShaderRead,
        rhi::shaderStageMask(rhi::ShaderStage::Fragment)};

    return {{output}, {{0, kNoAttachment}}, kNoAttachment};
}

uint32_t outputTransferFunction(rhi::Format format, bool srgbNonlinear)
{
    if (format == rhi::Format::RGBA8Srgb || format == rhi::Format::BGRA8Srgb)
    {
        return kHardwareSrgbTransfer;
    }
    if (srgbNonlinear)
    {
        return kManualSrgbEncodeTransfer;
    }
    throw std::runtime_error("output shader does not support this color space");
}

void recordFramePipeline(rhi::CommandEncoder& commands,
                         OutputMode mode,
                         const FramePasses& frame,
                         const PreparedDrawList* scene,
                         const GuiOverlay* gui,
                         GuiCommandContext& guiContext)
{
    if (scene)
    {
        auto& sceneEncoder = commands.beginPass(makePassDesc(frame.scene, true));
        recordDrawList(
            sceneEncoder,
            frame.frameBindings,
            frame.scene->width(),
            frame.scene->height(),
            *scene);
        commands.endPass();

        commands.transition(
            frame.sceneResolve,
            {},
            {rhi::AccessUsage::ColorWrite},
            {rhi::AccessUsage::ShaderRead, rhi::shaderStageMask(rhi::ShaderStage::Fragment)});

        if (mode == OutputMode::Editor)
        {
            auto& editorEncoder = commands.beginPass(makePassDesc(frame.viewport, false));
            // Store display-encoded SDR in the UNORM viewport for stock GUI sampling.
            recordFullscreenOutput(editorEncoder, frame, *frame.viewport, kManualSrgbEncodeTransfer);
            commands.endPass();
        }
    }

    auto& presentEncoder = commands.beginPass(makePassDesc(frame.presentation, true));
    if (scene && mode == OutputMode::Runtime)
    {
        recordFullscreenOutput(presentEncoder, frame, *frame.presentation, frame.outputTransfer);
    }
    if (gui)
    {
        gui->record(guiContext);
    }
    // UI is terminal in this pass. No cached state is reused after native GUI draws.
    commands.endPass();
}

} // namespace rubia::render
