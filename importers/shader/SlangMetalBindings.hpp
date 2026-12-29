#pragma once

#include "asset/ShaderAsset.hpp"
#include <slang.h>

namespace rubia::importer::shader::detail
{
// The two layouts belong to the same linked Slang component. Match the
// declaration itself, never the order, generated MSL names or slot numbers.
slang::VariableLayoutReflection* logicalParameter(slang::ProgramLayout* logical,
                                                  slang::VariableLayoutReflection* native);

// Returns false for a parameter eliminated from this entry point.
bool reflectMetalBinding(slang::VariableLayoutReflection* logical,
                         slang::VariableLayoutReflection* native,
                         slang::IMetadata& metadata, ShaderBindingMap& map);

void finalizeMetalArtifact(ShaderArtifact& artifact, asset::ShaderStage stage);
}
