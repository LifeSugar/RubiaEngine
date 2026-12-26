#pragma once
#include "Workspace.hpp"

namespace rubia::editor::qt
{
// Only read into a fresh, private asset domain. Errors abort the entire load.
void readScene(SceneDocument& doc, const fs::path& file, const ShaderTarget& target);
void writeScene(const Workspace& workspace, const fs::path& file);
} // namespace rubia::editor::qt
