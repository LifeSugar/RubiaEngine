#include "vulkan/SpirvCode.hpp"
#include "resources/RetirementBatch.hpp"
#include "VulkanUploadTests.hpp"
#include "render/SceneResourcePreparation.hpp"
#include "vulkan/DefaultPipelineFactory.hpp"
#include "vulkan/GraphicsPipelineCache.hpp"
#include "vulkan/Device.hpp"
#include "resources/RenderAssetStore.hpp"
#include "vulkan/RenderPass.hpp"
#include "resources/ResourcePreparationService.hpp"
#include "vulkan/VulkanUploadService.hpp"
#include "vulkan/VulkanResourceDevice.hpp"
#include <array>
#include <algorithm>
#include <chrono>
#include <functional>
#include <future>
#include <stdexcept>
#include <type_traits>

namespace rubia::test
{
using namespace rhi::vulkan;
using namespace render;
namespace
{
void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}
ResourcePreparationResult prepare(ResourcePreparationService& preparations, RenderAssetStore& cache,
                                  render::ResourceAssetSnapshot source)
{
    return std::visit(
        [&](auto value)
        {
            using T = decltype(value);
            if constexpr (std::is_same_v<T, asset::AssetSnapshot<asset::TextureAsset>>)
            {
                return preparations.prepareTexture(cache, std::move(value));
            }
            else if constexpr (std::is_same_v<T, asset::AssetSnapshot<asset::MeshAsset>>)
            {
                return preparations.prepareMesh(cache, std::move(value));
            }
            else if constexpr (std::is_same_v<T, asset::AssetSnapshot<asset::ShaderAsset>>)
            {
                return preparations.prepareShader(cache, std::move(value));
            }
            else if constexpr (std::is_same_v<T, asset::AssetSnapshot<asset::ShaderProgramAsset>>)
            {
                return preparations.prepareShaderProgram(cache, std::move(value));
            }
            else if constexpr (std::is_same_v<T,
                                              asset::AssetSnapshot<asset::MaterialTemplateAsset>>)
            {
                return preparations.prepareMaterialTemplate(cache, std::move(value));
            }
            else if constexpr (std::is_same_v<T, asset::AssetSnapshot<asset::MaterialAsset>>)
            {
                return preparations.prepareMaterial(cache, std::move(value));
            }
        },
        std::move(source));
}
void finish(ResourcePreparationService& preparations, VulkanUploadService& uploads,
            ResourcePreparationResult result, bool pumpUploads = true)
{
    if (!result.accepted())
    {
        throw std::runtime_error("preparation rejected: " + result.error);
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (pumpUploads)
        {
            uploads.drain();
        }
        preparations.advance();
        const auto status = preparations.status(result.ticket);
        if (status.state == ResourcePreparationState::Ready)
        {
            return;
        }
        if (resourcePreparationFinished(status.state))
        {
            throw std::runtime_error("preparation failed: " + status.error);
        }
    }
    throw std::runtime_error("asset dependency preparation timed out");
}
} // namespace
void runAssetPreparationTests(const Device& device, asset::AssetManager& assets,
                              asset::ModelAssetHandle model,
                              asset::ShaderProgramAssetHandle present)
{
    VulkanResourceDevice resourceDevice(device);
    VulkanUploadService uploads(device);
    VulkanUploadAdapter resourceUploads(uploads);
    RenderAssetStore cache;
    // Two external subscriptions must leave room for the internal dependency chain.
    RetirementBatch preparationsRetired;
    ResourcePreparationService preparations(resourceDevice, resourceUploads, preparationsRetired, {}, 2);
    const auto meshes = render::collectModelMeshes(assets, {model, model});
    require(!meshes.empty(), "model fixture contains no meshes");
    const auto rootMesh = meshes.back();
    auto original = assets.snapshot(rootMesh);
    auto a = preparations.prepareMesh(cache, original);
    auto b = preparations.prepareMesh(cache, original);
    require(a.accepted() && b.accepted() &&
                b.disposition == ResourcePreparationDisposition::Shared &&
                a.ticket.value != b.ticket.value,
            "mesh subscribers did not share work");
    preparations.advance();
    preparations.cancel(a.ticket);
    preparations.release(a.ticket);
    finish(preparations, uploads, b);
    preparations.release(b.ticket);
    require(cache.tryMesh(rootMesh), "mesh did not publish after dependencies");
    for (auto handle : meshes)
    {
        const auto request = preparations.prepareMesh(cache, assets.snapshot(handle));
        finish(preparations, uploads, request);
        preparations.release(request.ticket);
    }

    std::array<bool, 6> seen{};
    asset::TextureAssetHandle texture;
    asset::MaterialAssetHandle material;
    asset::MeshAssetHandle mesh;
    asset::ShaderProgramAssetHandle program;
    std::function<void(const render::ResourceAssetSnapshot&)> check;
    check = [&](const render::ResourceAssetSnapshot& snapshot)
    {
        seen[snapshot.index()] = true;
        const auto hit = prepare(preparations, cache, snapshot);
        require(hit.accepted() && hit.disposition == ResourcePreparationDisposition::CacheHit &&
                    preparations.status(hit.ticket).state == ResourcePreparationState::Ready,
                "a prepared dependency did not hit its versioned cache");
        preparations.release(hit.ticket);
        std::visit(
            [&](const auto& source)
            {
                using T = std::decay_t<decltype(source)>;
                if constexpr (std::is_same_v<T, asset::AssetSnapshot<asset::TextureAsset>>)
                {
                    texture = source.version.handle;
                }
                if constexpr (std::is_same_v<T, asset::AssetSnapshot<asset::MeshAsset>>)
                {
                    mesh = source.version.handle;
                }
                if constexpr (std::is_same_v<T, asset::AssetSnapshot<asset::MaterialAsset>>)
                {
                    material = source.version.handle;
                }
                if constexpr (std::is_same_v<T, asset::AssetSnapshot<asset::ShaderProgramAsset>>)
                {
                    program = source.version.handle;
                }
                if (source.dependencies)
                {
                    for (const auto& child : source.dependencies->direct)
                    {
                        check(render::resourceSnapshot(child));
                    }
                }
            },
            snapshot);
    };
    for (auto handle : meshes) check(assets.snapshot(handle));
    for (bool value : seen)
    {
        require(value, "fixture did not cover every asset type");
    }
    require(cache.tryMaterial(material) && cache.shaderProgram(program),
            "prepared GPU objects are missing");

    // The material builder describes an owned staging transfer, not a host map.
    // Destroying the unpublished material must not invalidate queued buffer copies.
    {
        auto snapshot = assets.snapshot(material);
        auto probe = makeMaterialPreparation(cache, snapshot);
        probe->captureDependencies();
        probe->createGpuResources(resourceDevice);
        auto request = probe->buildUploadRequest();
        require(request.operations.size() == 1, "material must upload its parameter block");
        const auto& op = std::get<rhi::BufferUpload>(request.operations.front());
        require(op.destination && op.source.owner &&
                    op.destination->description().usage == (rhi::flag(rhi::BufferUsage::Uniform) | rhi::flag(rhi::BufferUsage::TransferDestination)) &&
                    op.destination->description().size == snapshot.data->parameterData().size() &&
                    op.source.size == snapshot.data->parameterData().size() &&
                    std::equal(snapshot.data->parameterData().begin(), snapshot.data->parameterData().end(), op.source.data) &&
                    op.after.usage == rhi::AccessUsage::UniformRead && op.after.stages != 0,
                "material staging request lost its bytes, destination, or uniform-read barrier");
        std::weak_ptr<const rhi::BufferResource> destination = op.destination;
        probe.reset();
        require(!destination.expired(), "unpublished material owned the only upload destination reference");
        const auto upload = resourceUploads.tryEnqueue(request);
        require(upload.accepted(), "material parameter transfer was rejected");
        request.operations.clear();
        require(!destination.expired(), "queued material upload lost its destination");
        uploads.drain();
        require(resourceUploads.query(upload.ticket).state == rhi::UploadState::Completed,
                "material parameter transfer did not complete");
        resourceUploads.releaseTicket(upload.ticket);
        require(destination.expired(), "completed material transfer leaked its destination");
    }

    // Direct writes must need no upload capacity, including the combined
    // device-local/host-visible policy when the hardware supports that memory type.
    for (const auto policy : {render::MaterialParameterMemory::HostVisible,
                             render::MaterialParameterMemory::DeviceLocal | render::MaterialParameterMemory::HostVisible})
    {
        VkMemoryPropertyFlags required = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        if (render::hasMemoryProperty(policy, render::MaterialParameterMemory::DeviceLocal))
            required |= VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        VkBufferCreateInfo probeInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        probeInfo.size = assets.material(material).parameterData().size();
        probeInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        VkBuffer probe = VK_NULL_HANDLE;
        require(vkCreateBuffer(device.get(), &probeInfo, nullptr, &probe) == VK_SUCCESS,
                "could not query material memory support");
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(device.get(), probe, &requirements);
        vkDestroyBuffer(device.get(), probe, nullptr);
        VkPhysicalDeviceMemoryProperties memory{};
        vkGetPhysicalDeviceMemoryProperties(device.physical(), &memory);
        bool supported = false;
        for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
            supported |= (requirements.memoryTypeBits & (1u << i)) &&
                         (memory.memoryTypes[i].propertyFlags & required) == required;

        UploadLimits limits;
        limits.maxRequests = 1;
        VulkanUploadService directUploads(device, limits);
        VulkanUploadAdapter directUploadAdapter(directUploads);
        RenderAssetStore directCache;
        RetirementBatch directRetired;
        render::ResourcePreparationOptions options;
        options.material.parameterMemory = policy;
        ResourcePreparationService direct(resourceDevice, directUploadAdapter, directRetired, options);
        auto snapshot = assets.snapshot(material);
        for (const auto& dependency : snapshot.dependencies->direct)
        {
            auto prepared = prepare(direct, directCache, render::resourceSnapshot(dependency));
            finish(direct, directUploads, prepared);
            direct.release(prepared.ticket);
        }
        auto blockerBuffer = std::make_shared<Buffer>(device, 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        auto bytes = std::make_shared<std::array<std::byte, 4>>();
        BufferUpload op;
        op.destination = blockerBuffer;
        op.source = {bytes, bytes->data(), bytes->size()};
        op.finalStages = VK_PIPELINE_STAGE_TRANSFER_BIT;
        op.finalAccess = VK_ACCESS_TRANSFER_WRITE_BIT;
        UploadRequest blockerRequest{{op}};
        auto blocker = directUploads.tryEnqueue(blockerRequest);
        require(blocker.accepted(), "direct-write test did not fill the upload queue");
        auto result = direct.prepareMaterial(directCache, snapshot);
        require(result.accepted(), "mapped material preparation rejected");
        const auto directDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!resourcePreparationFinished(direct.status(result.ticket).state) &&
               std::chrono::steady_clock::now() < directDeadline)
        {
            direct.advance();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (supported)
        {
            require(direct.status(result.ticket).state == ResourcePreparationState::Ready &&
                        direct.status(result.ticket).totalBytes == 0 &&
                        directUploads.query(blocker.ticket).state == UploadState::Queued,
                    "direct material writes used upload capacity or did not publish");
            const auto& buffer = directCache.material(material).parameterBufferResource();
            const uint32_t requiredProperties = rhi::flag(rhi::MemoryProperty::HostVisible) |
                (render::hasMemoryProperty(policy, render::MaterialParameterMemory::DeviceLocal)
                    ? rhi::flag(rhi::MemoryProperty::DeviceLocal) : 0u);
            require((buffer->memoryProperties() & requiredProperties) == requiredProperties &&
                        !(buffer->description().usage & rhi::flag(rhi::BufferUsage::TransferDestination)),
                    "direct material allocation did not respect requested memory properties");
        }
        else
        {
            require(direct.status(result.ticket).state == ResourcePreparationState::Failed &&
                        !direct.status(result.ticket).error.empty() && !directCache.tryMaterial(material),
                    "unsupported combined material policy silently fell back");
        }
        direct.release(result.ticket);
        directUploads.cancel(blocker.ticket);
        directUploads.releaseTicket(blocker.ticket);
    }
    {
        render::ResourcePreparationOptions invalid;
        invalid.material.parameterMemory = static_cast<render::MaterialParameterMemory>(0);
        bool rejected = false;
        try { ResourcePreparationService bad(resourceDevice, resourceUploads, preparationsRetired, invalid); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "empty material memory policy was accepted");
        invalid.material.parameterMemory = static_cast<render::MaterialParameterMemory>(4);
        rejected = false;
        try { ResourcePreparationService bad(resourceDevice, resourceUploads, preparationsRetired, invalid); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "unknown material memory policy bits were accepted");
        // Buffer writes work at byte offsets, preserve unwritten data, and move
        // the actual allocation properties with the owner.
        Buffer buffer(device, 16, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
        std::array<std::byte, 16> data{};
        buffer.write(data.data(), data.size());
        data[3] = std::byte{0x42};
        buffer.write(data.data() + 3, 1, 3);
        const auto properties = buffer.memoryProperties();
        Buffer moved(std::move(buffer));
        require(moved.memoryProperties() == properties && buffer.memoryProperties() == 0,
                "buffer move lost memory properties");
        auto* mapped = static_cast<const std::byte*>(moved.map());
        const bool equal = std::equal(data.begin(), data.end(), mapped);
        moved.unmap();
        require(equal, "mapped buffer write corrupted its range");
    }

    const auto oldView = cache.texture(texture).view();
    const auto oldVertices = cache.mesh(mesh).vertexBuffer();
    const auto oldProgram = cache.shaderProgram(program);
    struct BindingSnapshot
    {
        asset::MaterialAssetHandle handle;
        rhi::BufferRef parameters;
        rhi::BindingSetRef descriptor;
    };
    std::vector<BindingSnapshot> bindings;
    for (const auto handle : assets.materialHandles())
    {
        const auto* gpu = cache.tryMaterial(handle);
        const auto& textures = assets.material(handle).textures();
        if (gpu && std::find(textures.begin(), textures.end(), texture) != textures.end())
            bindings.push_back({handle, gpu->parameterBuffer(), gpu->descriptorSet()});
    }
    require(!bindings.empty(), "texture replacement fixture has no material users");
    // An incomplete texture table must be rejected without changing a published binding.
    bool rejectedInPlace = false;
    const auto& bound = cache.material(bindings.front().handle);
    try
    {
        static_cast<void>(bound.withTextures(resourceDevice,
            cache.materialTemplate(bound.materialTemplate())->source(), {},
            cache.materialTemplate(bound.materialTemplate())->layoutReference()));
    }
    catch (const std::invalid_argument&)
    {
        rejectedInPlace = true;
    }
    require(rejectedInPlace, "texture rebinding accepted an incomplete texture table");
    const auto& previous = assets.texture(texture);
    asset::TextureAsset::CreateInfo replacement{
        previous.name(),       previous.width(),   previous.height(),  previous.format(),
        previous.colorSpace(), previous.sampler(), previous.payload(), previous.mipLevels()};
    auto discarded = assets.replaceTexture(texture, asset::TextureAsset(std::move(replacement)));
    auto updated = assets.snapshot(rootMesh);
    require(updated.version.contentRevision == original.version.contentRevision,
            "dependency edit unexpectedly changed mesh's own revision");
    const auto refresh = preparations.prepareMesh(cache, updated);
    require(refresh.accepted() && refresh.disposition == ResourcePreparationDisposition::Started &&
                cache.texture(texture).view() == oldView,
            "dependency update was reused or published prematurely");
    finish(preparations, uploads, refresh);
    preparations.release(refresh.ticket);
    require(cache.texture(texture).view() != oldView &&
                cache.shaderProgram(program) == oldProgram,
            "dependency refresh failed replacement or rebuilt unchanged program");
    require(!preparations.prepareMesh(cache, original).accepted(),
            "stale dependency snapshot was accepted");
    check(updated);
    require(cache.mesh(mesh).vertexBuffer() == oldVertices,
            "dependency update unnecessarily re-uploaded unchanged geometry");
    for (const auto& binding : bindings)
    {
        const auto& gpu = cache.material(binding.handle);
        require(gpu.parameterBuffer() == binding.parameters &&
                    gpu.descriptorSet() != binding.descriptor,
                "texture dependency refresh reallocated parameters or rewrote an old descriptor");
    }
    require(!preparationsRetired.empty(),
            "texture/material replacement did not retain old resource owners");

    // A cancelled parent must release its internal tickets, even with only one external slot.
    {
        RenderAssetStore cancelledCache;
        RetirementBatch singleRetired;
        ResourcePreparationService single(resourceDevice, resourceUploads, singleRetired, {}, 1);
        auto root = single.prepareMesh(cancelledCache, updated);
        require(root.accepted(), "single-slot mesh rejected");
        bool submitted = false;
        const auto submitDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!submitted && std::chrono::steady_clock::now() < submitDeadline)
        {
            single.advance();
            uploads.tick();
            submitted = uploads.stagedBytes() != 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        require(submitted, "parent cancellation did not reach an in-flight dependency");
        single.cancel(root.ticket);
        single.release(root.ticket);
        require(!cancelledCache.tryMesh(rootMesh), "cancelled mesh was published");
        root = single.prepareMesh(cancelledCache, updated);
        finish(single, uploads, root);
        single.release(root.ticket);
    }

    // A stale dependency fails its parent without publishing a partly prepared mesh.
    {
        RenderAssetStore failedCache;
        RetirementBatch failuresRetired;
        ResourcePreparationService failures(resourceDevice, resourceUploads, failuresRetired, {}, 2);
        const auto currentTexture = failures.prepareTexture(failedCache, assets.snapshot(texture));
        finish(failures, uploads, currentTexture);
        failures.release(currentTexture.ticket);
        const auto staleMesh = failures.prepareMesh(failedCache, original);
        require(staleMesh.accepted(), "stale dependency test did not admit its parent");
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (!resourcePreparationFinished(failures.status(staleMesh.ticket).state) &&
               std::chrono::steady_clock::now() < limit)
        {
            uploads.drain();
            failures.advance();
        }
        require(failures.status(staleMesh.ticket).state == ResourcePreparationState::Failed &&
                    !failures.status(staleMesh.ticket).error.empty() && !failedCache.tryMesh(rootMesh),
                "dependency failure did not propagate to the mesh");
        failures.release(staleMesh.ticket);
        require(failures.empty(), "parent failure leaked internal subscription tickets");
    }

    // No-transfer preparation must work even while UploadService has no free request slots.
    {
        UploadLimits limits;
        limits.maxRequests = 1;
        VulkanUploadService fullUploads(device, limits);
        auto buffer = std::make_shared<Buffer>(device, 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        auto bytes = std::make_shared<std::array<std::byte, 4>>();
        BufferUpload op;
        op.destination = buffer;
        op.source = {bytes, bytes->data(), bytes->size()};
        op.finalStages = VK_PIPELINE_STAGE_TRANSFER_BIT;
        op.finalAccess = VK_ACCESS_TRANSFER_WRITE_BIT;
        UploadRequest request{{op}};
        const auto blocker = fullUploads.tryEnqueue(request);
        require(blocker.accepted(), "upload capacity blocker rejected");
        VulkanUploadAdapter fullUploadAdapter(fullUploads);
        RenderAssetStore noUploadCache;
        RetirementBatch noUploadRetired;
        ResourcePreparationService noUpload(resourceDevice, fullUploadAdapter, noUploadRetired, {}, 1);
        const auto result = noUpload.prepareShaderProgram(noUploadCache, assets.snapshot(present));
        finish(noUpload, fullUploads, result, false);
        require(fullUploads.query(blocker.ticket).state == UploadState::Queued &&
                    noUpload.status(result.ticket).totalBytes == 0,
                "shader program unexpectedly required transfer work");
        noUpload.release(result.ticket);

        VkAttachmentDescription color{};
        color.format = VK_FORMAT_R8G8B8A8_UNORM;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        VkAttachmentReference reference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &reference;
        VkRenderPassCreateInfo passInfo{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        passInfo.attachmentCount = 1;
        passInfo.pAttachments = &color;
        passInfo.subpassCount = 1;
        passInfo.pSubpasses = &subpass;
        RenderPass pass(device.get(), passInfo);
        auto pipelineInfo = makeDefaultPresentPipeline(noUploadCache.shaderProgram(present));
        pipelineInfo.renderPass = pass.reference();
        for (const auto& layout : noUploadCache.shaderProgram(present)->setLayoutReferences())
            pipelineInfo.descriptorSetLayouts.push_back(nativeBindingLayout(layout));
        pipelineInfo.vertexShaderSpirv.clear();
        pipelineInfo.fragmentShaderSpirv.clear();
        GraphicsPipelineCache pipelines(device);
        const auto pipeline = pipelines.getOrCreate(pipelineInfo);
        require(bool(*pipeline), "prepared modules could not create a graphics pipeline");
        auto rawInfo = pipelineInfo;
        for (const auto& shader : rawInfo.shaders)
        {
            if (shader->code().stage == rhi::ShaderStage::Vertex)
            {
                rawInfo.vertexShaderSpirv = spirvWords(shader->code().artifact);
                rawInfo.vertexEntryPoint = shader->code().entryPoint;
            }
            else
            {
                rawInfo.fragmentShaderSpirv = spirvWords(shader->code().artifact);
                rawInfo.fragmentEntryPoint = shader->code().entryPoint;
            }
        }
        rawInfo.shaders.clear();
        require(pipelines.getOrCreate(rawInfo) == pipeline && pipelines.statistics().creations == 1,
                "prepared program and equivalent SPIR-V did not share pipeline cache");
        fullUploads.cancel(blocker.ticket);
        fullUploads.releaseTicket(blocker.ticket);
    }
    // Capture immutable binding inputs, then retire their original cache owners.
    // A later worker creation must still have valid image/view/sampler dependencies.
    auto pinnedMaterial = makeMaterialPreparation(cache, assets.snapshot(material));
    pinnedMaterial->captureDependencies();
    auto pinnedTexture = cache.texture(texture).snapshot();
    const auto pinnedView = pinnedTexture.view();
    // Consecutive standalone texture updates must also share the same parameters.
    // Old binding batches remain alive until explicitly reclaimed by this test owner.
    for (int update = 0; update < 2; ++update)
    {
        for (auto& binding : bindings)
            binding.descriptor = cache.material(binding.handle).descriptorSet();
        const auto& current = assets.texture(texture);
        asset::TextureAsset::CreateInfo next{
            current.name(), current.width(), current.height(), current.format(),
            current.colorSpace(), current.sampler(), current.payload(), current.mipLevels()};
        static_cast<void>(assets.replaceTexture(texture, asset::TextureAsset(std::move(next))));
        const auto ticket = preparations.prepareTexture(cache, assets.snapshot(texture));
        finish(preparations, uploads, ticket);
        preparations.release(ticket.ticket);
        for (const auto& binding : bindings)
        {
            const auto& gpu = cache.material(binding.handle);
            require(gpu.parameterBuffer() == binding.parameters &&
                        gpu.descriptorSet() != binding.descriptor,
                    "consecutive texture replacements lost immutable parameter sharing");
        }
    }
    device.waitIdle();
    preparationsRetired.clear();
    require(pinnedTexture.view() == pinnedView && bool(pinnedTexture) &&
                cache.texture(texture).view() != pinnedView,
            "texture replacement mutated or destroyed a captured allocation");
    auto detachedCreation = std::async(std::launch::async, [&] {
        pinnedMaterial->createGpuResources(resourceDevice);
        return pinnedMaterial->buildUploadRequest();
    });
    auto detachedUpload = detachedCreation.get();
    require(!detachedUpload.operations.empty(), "detached material creation lost its upload");
    pinnedMaterial.reset();
    detachedUpload.operations.clear();
    pinnedTexture.reset();
    for (const auto& binding : bindings)
        require(cache.material(binding.handle).parameterBuffer() == binding.parameters,
                "retiring old bindings released the current parameter buffer");
    // Exercise a newer material version with resident dependencies. Parameter
    // upload admission/completion must gate publication and preserve the old binding.
    {
        UploadLimits limits;
        limits.maxRequests = 1;
        VulkanUploadService materialUploads(device, limits);
        VulkanUploadAdapter materialUploadAdapter(materialUploads);
        RetirementBatch materialRetired;
        ResourcePreparationService materials(resourceDevice, materialUploadAdapter, materialRetired);
        auto source = assets.snapshot(material);
        ++source.version.contentRevision; // Synthetic revision of the same immutable test bytes.
        const auto oldBuffer = cache.material(material).parameterBuffer();
        const auto oldSet = cache.material(material).descriptorSet();
        auto blockerBuffer = std::make_shared<Buffer>(device, 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        auto bytes = std::make_shared<std::array<std::byte, 4>>();
        BufferUpload blockerOp;
        blockerOp.destination = blockerBuffer;
        blockerOp.source = {bytes, bytes->data(), bytes->size()};
        blockerOp.finalStages = VK_PIPELINE_STAGE_TRANSFER_BIT;
        blockerOp.finalAccess = VK_ACCESS_TRANSFER_WRITE_BIT;
        UploadRequest blockerRequest{{blockerOp}};
        const auto blocker = materialUploads.tryEnqueue(blockerRequest);
        require(blocker.accepted(), "material queue blocker was rejected");
        auto request = materials.prepareMaterial(cache, source);
        require(request.accepted(), "material update rejected before upload admission");
        for (int i = 0; i < 4; ++i) materials.advance();
        require(materials.status(request.ticket).state == ResourcePreparationState::Preparing &&
                    cache.material(material).parameterBuffer() == oldBuffer &&
                    cache.material(material).descriptorSet() == oldSet,
                "queue-full material update published uninitialized parameters");
        materialUploads.cancel(blocker.ticket);
        materialUploads.releaseTicket(blocker.ticket);
        const auto uploadDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!materials.status(request.ticket).totalBytes &&
               !resourcePreparationFinished(materials.status(request.ticket).state) &&
               std::chrono::steady_clock::now() < uploadDeadline)
        {
            materials.advance();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        require(materials.status(request.ticket).totalBytes == source.data->parameterData().size(),
                "material did not retry its parameter upload after queue capacity recovered");
        materialUploads.drain();
        require(materials.status(request.ticket).state == ResourcePreparationState::Uploading &&
                    cache.material(material).parameterBuffer() == oldBuffer,
                "completed transfer bypassed material publication");
        materials.cancel(request.ticket); // Completed transfer, not yet published.
        materials.release(request.ticket);
        materials.advance();
        require(cache.material(material).parameterBuffer() == oldBuffer,
                "cancelled parameter upload replaced the old material");

        request = materials.prepareMaterial(cache, source);
        finish(materials, materialUploads, request);
        const auto ready = materials.status(request.ticket);
        require(ready.totalBytes == source.data->parameterData().size() &&
                    ready.completedBytes == ready.totalBytes && ready.submittedBytes == ready.totalBytes &&
                    cache.material(material).parameterBuffer() != oldBuffer &&
                    cache.material(material).descriptorSet() != oldSet && !materialRetired.empty(),
                "material update did not publish completed parameters and retire its old binding");
        materials.release(request.ticket);
        const auto hit = materials.prepareMaterial(cache, source);
        require(hit.accepted() && hit.disposition == ResourcePreparationDisposition::CacheHit,
                "published material revision was uploaded again");
        materials.release(hit.ticket);
        device.waitIdle();
        materialRetired.clear();
    }
    // Another texture can change a shared material while a rebind plan is being
    // built. Reject the stale plan atomically; a fresh snapshot can retry it.
    {
        asset::TextureAssetHandle otherTexture;
        for (const auto& binding : bindings)
            for (auto handle : assets.material(binding.handle).textures())
                if (handle != texture) otherTexture = handle;
        require(bool(otherTexture), "texture conflict fixture has no shared material textures");
        auto firstTarget = preparationTarget(cache, assets.snapshot(texture));
        ++firstTarget.revision;
        auto secondTarget = preparationTarget(cache, assets.snapshot(otherTexture));
        ++secondTarget.revision;
        auto firstImage = cache.texture(texture).snapshot();
        auto secondImage = cache.texture(otherTexture).snapshot();
        auto stale = cache.captureTextureRebind(texture, firstTarget.revision);
        auto newer = cache.captureTextureRebind(otherTexture, secondTarget.revision);
        auto creation = std::async(std::launch::async, [&] {
            RenderAssetStore::buildTextureRebind(resourceDevice, *stale, firstImage);
            RenderAssetStore::buildTextureRebind(resourceDevice, *newer, secondImage);
        });
        creation.get();
        cache.acceptPreparation(firstTarget);
        cache.acceptPreparation(secondTarget);
        cache.publishPreparedTexture(preparationsRetired, secondTarget, std::move(secondImage), std::move(newer));
        const auto unchangedPublication = cache.texturePublication(texture);
        const auto unchangedView = cache.texture(texture).view();
        const auto bindingAfterSecondUpdate = cache.material(bindings.front().handle).descriptorSet();
        bool rejected = false;
        try { cache.publishPreparedTexture(preparationsRetired, firstTarget, firstImage.snapshot(), std::move(stale)); }
        catch (const std::runtime_error&) { rejected = true; }
        require(rejected && cache.texturePublication(texture) == unchangedPublication &&
                    cache.texture(texture).view() == unchangedView &&
                    cache.material(bindings.front().handle).descriptorSet() == bindingAfterSecondUpdate,
                "stale texture bindings partially overwrote the newer cache state");
        auto retry = cache.captureTextureRebind(texture, firstTarget.revision);
        auto retryCreation = std::async(std::launch::async, [&] {
            RenderAssetStore::buildTextureRebind(resourceDevice, *retry, firstImage);
        });
        retryCreation.get();
        cache.publishPreparedTexture(preparationsRetired, firstTarget, std::move(firstImage), std::move(retry));
        require(cache.inspectPreparation(firstTarget).resident == firstTarget.revision,
                "fresh texture binding snapshot could not retry after conflict");
        device.waitIdle();
        preparationsRetired.clear();
    }

}
} // namespace rubia::test
