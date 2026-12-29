#include "asset/AssetManager.hpp"
#include "asset/AssetId.hpp"
#include "metal/MetalBindingLayout.hpp"
#include "shader/HlslShaderCompiler.hpp"
#include "shader/SlangShaderCompiler.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <stdexcept>

using namespace rubia;

namespace
{
void require(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}
template<class Function>
void rejects(Function function, const char* diagnostic)
{
    try { function(); }
    catch (const std::exception& error)
    {
        require(std::string(error.what()).find(diagnostic) != std::string::npos,
                error.what());
        return;
    }
    throw std::runtime_error("Invalid shader unexpectedly compiled");
}
void testMetalBindings(const importer::shader::SlangShaderCompiler& compiler,
                       const std::filesystem::path& sources)
{
    using asset::ShaderStage;
    using rhi::metal::makeBindingLayout;
    const auto compile = [&](const char* file, ShaderStage stage, const char* name = "main") {
        auto shader = compiler.compile(sources / file, stage, name, {ShaderBackend::Metal});
        const auto& artifact = shader.artifact;
        const std::string text(artifact.bytes.begin(), artifact.bytes.end());
        require(artifact.format == ShaderFormat::MetalSource && !artifact.nativeEntryPoint.empty() &&
                    text.find(" " + artifact.nativeEntryPoint + "(") != std::string::npos &&
                    shader.entryPoint == name, "Metal source and native entry point disagree");
        return shader;
    };
    asset::AssetManager assets;
    const auto program = [&](auto vs, auto ps) {
        return assets.createShaderProgram({"Metal", {assets.createShader(std::move(vs)),
                                                     assets.createShader(std::move(ps))}});
    };
    // The real PBR fragment also exercises conditional discard on Metal.
    auto vs = compile("triangle.vert.hlsl", ShaderStage::Vertex);
    auto ps = compile("triangle.frag.hlsl", ShaderStage::Fragment);
    const auto& vertex = vs.artifact.bindingMap;
    const auto& fragment = ps.artifact.bindingMap;
    rhi::VertexLayoutDesc streams;
    streams.bindings = {{0, 64}};
    const auto pipeline = makeBindingLayout(vertex, fragment, streams, 8);
    require(pipeline.constants.vertex == 0 && pipeline.constants.fragment == 0 &&
                vs.interface.pushConstants.size() == 1 && vs.interface.pushConstants[0].byteSize == 12 &&
                ps.interface.pushConstants.size() == 1 && ps.interface.pushConstants[0].byteSize == 12 &&
                ps.interface.specializationConstants.size() == 1 &&
                ps.interface.specializationConstants.front().constantId == 1000,
            "Metal alpha clip constants lost the scene ABI");
    const auto& slots = pipeline.resources;
    require(slots.size() == 13 && slots.at({0, 1}).vertex == 1 && slots.at({0, 1}).fragment == 1 &&
                slots.at({0, 2}).vertex == 2 && !slots.at({0, 2}).fragment &&
                slots.at({1, 0}).fragment == 3 && pipeline.vertexBuffers.at(0) == 3,
            "frame resources, stage usage or vertex stream allocation incorrect");
    require(slots.at({1, 1}).kind == ShaderSlotKind::Texture && slots.at({1, 1}).fragment == 0 &&
                slots.at({1, 6}).kind == ShaderSlotKind::Sampler && slots.at({1, 6}).fragment == 0,
            "Metal texture and sampler namespaces collided");
    rejects([&] { makeBindingLayout(vertex, {}, streams, 3); }, "no Metal buffer slot");
    auto conflict = vertex;
    conflict.pushConstantBuffer = 1;
    rejects([&] { makeBindingLayout(conflict, fragment, streams, 8); }, "duplicate");
    auto shifted = fragment;
    shifted.resources.front().index = 5;
    const auto split = makeBindingLayout(vertex, shifted, streams, 8);
    require(split.resources.at({0, 1}).vertex == 1 && split.resources.at({0, 1}).fragment == 5,
            "stage-local buffer indices were merged");

    asset::MaterialTemplateAsset::CreateInfo info;
    info.program = program(std::move(vs), std::move(ps));
    for (std::string prefix : {"baseColor", "metallicRoughness", "normal", "occlusion", "emissive"})
        info.textureSlots.push_back({prefix, prefix + "Texture", prefix + "Sampler", false});
    asset::MaterialAsset::CreateInfo material;
    material.materialTemplate = assets.createMaterialTemplate(info);
    material.parameters = {{"baseColorFactor", math::Vec4{1.0f}}, {"emissiveFactor", math::Vec3{1, 2, 3}},
                           {"metallicFactor", 0.75f}, {"roughnessFactor", 0.25f}};
    const auto& bytes = assets.material(assets.createMaterial(material)).parameterData();
    float values[12]{};
    require(bytes.size() == sizeof(values), "unexpected Metal PBR block size");
    std::memcpy(values, bytes.data(), sizeof(values));
    require(values[4] == 1 && values[5] == 2 && values[6] == 3 && values[7] == 0 &&
                values[8] == 0.75f && values[9] == 0.25f, "incorrect Metal PBR member offsets");

    auto presentVs = compile("present.vert.hlsl", ShaderStage::Vertex);
    auto presentPs = compile("present.frag.hlsl", ShaderStage::Fragment);
    const auto output = makeBindingLayout(presentVs.artifact.bindingMap, presentPs.artifact.bindingMap, {}, 8);
    require(output.resources.size() == 2 && output.resources.at({0, 0}).fragment == 0 &&
                output.resources.at({0, 1}).fragment == 1 && output.constants.fragment == 0 &&
                !output.constants.vertex, "present bindings did not preserve explicit sampler index");
    (void)program(std::move(presentVs), std::move(presentPs));

    auto unlitVs = compile("editor_unlit.slang", ShaderStage::Vertex, "VSMain");
    auto unlitPs = compile("editor_unlit.slang", ShaderStage::Fragment, "PSMain");
    require(unlitVs.interface.resources.size() == 2 && unlitPs.interface.resources.size() == 3 &&
                unlitPs.interface.pushConstants.empty(), "unused parameters leaked across entry points");
    info.program = program(std::move(unlitVs), std::move(unlitPs));
    info.textureSlots = {{"colorTexture", "colorTexture", "colorSampler"}};
    const auto& unlit = assets.materialTemplate(assets.createMaterialTemplate(info));
    require(unlit.textureSlots().front().imageBinding.binding == 1 &&
                unlit.textureSlots().front().samplerBinding.binding == 2,
            "logical material bindings were replaced by Metal indices");
}

void run()
{
    // External UTF-8 paths, spaces and shell metacharacters must remain arguments.
    const auto directory = std::filesystem::temp_directory_path() /
        std::filesystem::u8path(u8"rubia 着色器 & compile " + asset::AssetId::generate().toString());
    require(std::filesystem::create_directory(directory), "Cannot create compiler fixture");
    struct Cleanup
    {
        std::filesystem::path path;
        ~Cleanup() { std::error_code error; std::filesystem::remove_all(path, error); }
    } cleanup{directory};
    const auto sources = std::filesystem::path(PROJECT_SOURCE_DIR) / "Assets/shaders";
    for (const auto* file : {"editor_unlit.slang", "editor_unlit.hlsl", "RenderData.hlsli"})
        std::filesystem::copy_file(sources / file, directory / file);

    const importer::shader::SlangShaderCompiler compiler;
    for (const auto* file : {"triangle.vert.hlsl", "triangle.frag.hlsl", "present.vert.hlsl", "present.frag.hlsl"})
    {
        std::cerr << "Compiling " << file << '\n';
        (void)compiler.compile(sources / file, std::string(file).find(".vert.")!=std::string::npos ? asset::ShaderStage::Vertex : asset::ShaderStage::Fragment);
    }
    testMetalBindings(compiler, sources);

    // Text targets compile on the host without a Metal/OpenGL device.
    const auto portable = directory / "portable.slang";
    {
        std::ofstream out(portable);
        out << "struct Params { float4 tint; };\n"
               "ConstantBuffer<Params> params : register(b0);\n"
               "float4 PSMain() : SV_Target { return params.tint; }\n";
    }
    for (const auto backend : {ShaderBackend::Vulkan, ShaderBackend::OpenGL, ShaderBackend::Metal, ShaderBackend::Direct3D12})
    {
        // DXIL code generation requires the optional host DXC toolchain.
        if (backend == ShaderBackend::Direct3D12 && !std::getenv("RUBIA_TEST_DXIL")) continue;
        const auto compiled = compiler.compile(portable, asset::ShaderStage::Fragment, "PSMain", {backend});
        require(compiled.artifact.target.backend == backend && !compiled.artifact.target.profile.empty() &&
                compatibleShaderFormat(backend, compiled.artifact.format) && !compiled.artifact.bytes.empty(),
                "Slang ignored the requested target");
        require(compiled.interface.parameterBlocks.size() == 1 &&
                compiled.interface.parameterBlocks[0].members[0].name == "tint" &&
                compiled.interface.parameterBlocks[0].byteSize == 16,
                "target-specific reflection lost the material layout");
        if (compiled.artifact.format == ShaderFormat::Glsl || compiled.artifact.format == ShaderFormat::MetalSource)
        {
            const std::string text(compiled.artifact.bytes.begin(), compiled.artifact.bytes.end());
            require(text.find(compiled.artifact.format == ShaderFormat::Glsl ? "#version 460" : "metal") != std::string::npos,
                    "text target did not emit target source");
        }
        (void)asset::ShaderAsset(compiled);
    }
    rejects([&] { (void)compiler.compile(portable, asset::ShaderStage::Fragment, "PSMain", {static_cast<ShaderBackend>(99)}); }, "target backend");
    rejects([&] { (void)compiler.compile(portable, asset::ShaderStage::Fragment, "PSMain", {ShaderBackend::Vulkan, "not_a_profile"}); }, "target profile");
    const auto path = directory / "editor_unlit.slang";
    auto vertexFuture = std::async(std::launch::async, [&] {
        return compiler.compile(path, asset::ShaderStage::Vertex, "VSMain");
    });
    auto fragment = compiler.compile(path, asset::ShaderStage::Fragment, "PSMain");
    auto vertex = vertexFuture.get();
    require(vertex.entryPoint == "VSMain" && vertex.interface.entryPoint == "VSMain" &&
            vertex.interface.stage == asset::ShaderStage::Vertex &&
            fragment.entryPoint == "PSMain" && fragment.interface.entryPoint == "PSMain" &&
            fragment.interface.stage == asset::ShaderStage::Fragment,
            "Slang lost entry names or stages");
    require(vertex.artifact.target.backend == ShaderBackend::Vulkan &&
            vertex.artifact.format == ShaderFormat::SpirV &&
            vertex.artifact.bytes.at(5) == 3 && vertex.artifact.bytes.at(6) == 1, "Unexpected SPIR-V target version");
    require(vertex.interface.pushConstants.size() == 1 &&
            vertex.interface.pushConstants.front().byteSize == 12,
            "Slang push constants do not match the draw ABI");
    require(std::any_of(vertex.interface.inputs.begin(), vertex.interface.inputs.end(),
            [](const auto& input) { return input.location == 3 && input.type == asset::ShaderValueType::Float2; }),
            "Slang lost explicit vertex locations");
    asset::AssetManager assets;
    const auto vs = assets.createShader(std::move(vertex));
    const auto ps = assets.createShader(std::move(fragment));
    const auto program = assets.createShaderProgram({"Slang program", {vs, ps}});
    asset::MaterialTemplateAsset::CreateInfo info;
    info.program = program;
    info.textureSlots = {{"colorTexture", "colorTexture", "colorSampler"}};
    const auto materialTemplate = assets.createMaterialTemplate(info);
    const auto& layout = assets.materialTemplate(materialTemplate);
    require(layout.parameters().size() == 1 && layout.parameters()[0].name == "tint" &&
            layout.parameters()[0].byteOffset == 0 && layout.textureSlots().size() == 1 &&
            layout.textureSlots()[0].imageBinding.binding == 1 &&
            layout.textureSlots()[0].samplerBinding.binding == 2,
            "Slang material reflection lost names, offsets or bindings");

    // Source-level column-major matrices must not inherit SPIR-V RowMajor rejection.
    {
        std::ofstream matrix(directory / "matrix.slang");
        matrix << "struct Params { float4x4 transform; float4 tint; };\n"
                  "[[vk::binding(0,1)]] ConstantBuffer<Params> materialData;\n"
                  "float4 PSMain(float2 uv : TEXCOORD0) : SV_Target { return mul(materialData.transform,float4(uv,0,1))*materialData.tint; }\n";
    }
    const auto matrixPs = assets.createShader(compiler.compile(directory / "matrix.slang", asset::ShaderStage::Fragment, "PSMain"));
    asset::MaterialTemplateAsset::CreateInfo matrixInfo;
    matrixInfo.program = assets.createShaderProgram({"Matrix program", {vs, matrixPs}});
    const auto& matrixLayout = assets.materialTemplate(assets.createMaterialTemplate(matrixInfo));
    require(matrixLayout.parameters().size()==2 && matrixLayout.parameters()[0].type==asset::MaterialValueType::Matrix4 &&
            matrixLayout.parameters()[1].byteOffset==64, "Slang matrix layout was rejected or packed incorrectly");

    // HLSL compatibility entry also uses the unified Slang path.
    const importer::shader::HlslShaderCompiler hlsl;
    const auto hlslPath = directory / "editor_unlit.hlsl";
    const auto hlslVs = assets.createShader(hlsl.compile(hlslPath, asset::ShaderStage::Vertex, "VSMain"));
    const auto hlslPs = assets.createShader(hlsl.compile(hlslPath, asset::ShaderStage::Fragment, "PSMain"));
    require(bool(assets.createShaderProgram({"HLSL regression", {hlslVs, hlslPs}})),
            "HLSL compatibility compilation regressed");

    // Includes must be read again even if the entry source did not change.
    {
        std::ofstream include(directory / "color.slangh");
        include << "float4 color() { return float4(1, 0, 0, 1); }\n";
        std::ofstream source(directory / "include.slang");
        source << "#include \"color.slangh\"\nfloat4 shade() : SV_Target { return color(); }\n";
    }
    const auto before = compiler.compile(directory / "include.slang", asset::ShaderStage::Fragment, "shade");
    {
        std::ofstream include(directory / "color.slangh");
        include << "float4 color() { return float4(0, 1, 0, 1); }\n";
    }
    const auto after = compiler.compile(directory / "include.slang", asset::ShaderStage::Fragment, "shade");
    require(before.artifact.bytes != after.artifact.bytes, "Include edit did not change shader output");
    {
        std::ofstream source(directory / "compute.slang");
        source << "[[vk::binding(0, 0)]] RWStructuredBuffer<uint> result;\n"
                  "[numthreads(1, 1, 1)] void CSMain(uint3 id : SV_DispatchThreadID) { result[id.x] = id.x; }\n";
    }
    const auto compute = compiler.compile(directory / "compute.slang", asset::ShaderStage::Compute, "CSMain");
    require(compute.interface.stage == asset::ShaderStage::Compute && !compute.interface.resources.empty(),
            "Compute compilation or reflection failed");
    const auto metalCompute = compiler.compile(directory / "compute.slang", asset::ShaderStage::Compute,
                                                "CSMain", {ShaderBackend::Metal});
    require(metalCompute.artifact.bindingMap.resources.size() == 1 &&
                metalCompute.artifact.bindingMap.resources[0].kind == ShaderSlotKind::Buffer &&
                metalCompute.artifact.nativeEntryPoint == "CSMain", "Metal compute binding missing");
    rejects([&] { (void)compiler.compile(path, asset::ShaderStage::Vertex, "MissingEntry"); }, "compilation failed");
    rejects([&] { (void)compiler.compile(path, asset::ShaderStage::Vertex, "1bad"); }, "identifier");
    rejects([&] { (void)compiler.compile(path, asset::ShaderStage::Vertex, "main;echo"); }, "identifier");
    rejects([&] { (void)compiler.compile(path, static_cast<asset::ShaderStage>(99), "VSMain"); }, "stage");
    {
        std::ofstream source(directory / "broken.slang");
        source << "this is not a shader;";
    }
    rejects([&] { (void)compiler.compile(directory / "broken.slang", asset::ShaderStage::Fragment); },
            "Slang compilation failed");
}
}

int main()
{
    try { run(); std::cout << "Shader compiler tests passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
