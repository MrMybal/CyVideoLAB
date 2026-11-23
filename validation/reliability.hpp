#pragma once

#include "evaluate.hpp"

#include <cyvideolab/plugin.hpp>

#include <span>

namespace cyvideolab::validation {

// Runs every video of a labelled manifest and counts, per detector, alerts on videos without the
// manipulation it targets and detections on videos with it. Reports are written to `work`.
[[nodiscard]] Json measure_reliability(const std::filesystem::path& manifest, const std::filesystem::path& work,
    std::span<const AnalysisPlugin> plugins, const ModelCache* cache);

} // namespace cyvideolab::validation
