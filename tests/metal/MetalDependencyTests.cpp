#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#include <QuartzCore/QuartzCore.hpp>
#ifdef RUBIA_ENABLE_IMGUI_DEBUG
#include <imgui.h>
#include <imgui_impl_metal.h>
#endif

#include <iostream>

int main()
{
    auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
    auto device = NS::TransferPtr(MTL::CreateSystemDefaultDevice());
    if (!device)
    {
        std::cerr << "No Metal device available\n";
        return 77;
    }
    auto queue = NS::TransferPtr(device->newCommandQueue());
    auto* layer = CA::MetalLayer::layer();
    if (!queue || !layer) return 1;
    layer->setDevice(device.get());
    if (layer->device() != device.get()) return 1;

#ifdef RUBIA_ENABLE_IMGUI_DEBUG
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    const bool initialized = ImGui_ImplMetal_Init(device.get());
    bool textureOk = false;
    if (initialized)
    {
        ImGui_ImplMetal_NewFrame(MTL::RenderPassDescriptor::renderPassDescriptor());
        ImTextureData texture;
        texture.Create(ImTextureFormat_RGBA32, 1, 1);
        ImGui_ImplMetal_UpdateTexture(&texture);
        textureOk = texture.Status == ImTextureStatus_OK && texture.GetTexID() != ImTextureID_Invalid;
        texture.UnusedFrames = 1;
        texture.SetStatus(ImTextureStatus_WantDestroy);
        ImGui_ImplMetal_UpdateTexture(&texture);
        textureOk = textureOk && !texture.BackendUserData && texture.GetTexID() == ImTextureID_Invalid;
        ImGui_ImplMetal_Shutdown();
    }
    ImGui::DestroyContext();
    if (!initialized || !textureOk) return 1;

#endif
    std::cout << "Metal-cpp initialized on " << device->name()->utf8String() << '\n';
    return 0;
}
