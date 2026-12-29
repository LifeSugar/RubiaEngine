#pragma once

#include "App.hpp"

namespace rubia::runtime
{
class VulkanApplicationBackend;
class App;
}

namespace rubia::test
{

/// Integration checks invoked only by the dedicated test executable.
class AppSmokeTests final
{
public:
    static runtime::VulkanApplicationBackend& vulkanBackend(runtime::App&);
    static void runAssetImportTest();
    static void runStartupTest();
    static void runEditorAssetTest();
    static void runPreparationGalleryTest();
    static void runRenderTest(render::OutputMode mode = render::OutputMode::Runtime,
                              bool debugOverlay = false);
};

} // namespace rubia::test
