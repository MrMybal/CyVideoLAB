#pragma once

#include <cyvideolab/ui/forensic_view.hpp>

namespace cyvideolab::ui {

struct ForensicViewProbe {
    static void start(ForensicView&, std::string tool_id);
    static std::optional<ImVec2> target(const ForensicView&);
    static std::optional<double> selected_time(const ForensicView&);
};

} // namespace cyvideolab::ui
