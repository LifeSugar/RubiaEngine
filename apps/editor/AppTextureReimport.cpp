#include "App.hpp"

namespace rubia::editor
{
void App::processPendingTextureReimport()
{
    reimports_.process(assetManager, textureImports, resourcePreparation_.get());
}

void App::discardTextureReimport() noexcept
{
    reimports_.discard(textureImports, resourcePreparation_.get());
}
} // namespace rubia::editor
