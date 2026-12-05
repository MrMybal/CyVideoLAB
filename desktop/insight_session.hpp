#pragma once
#include <cymcp/insight.hpp>
#if CYMCP_INSIGHT_ENABLED
#include <CyInsightLib/CyInsight.hpp>
#include <cstdlib>
#include <iostream>
#endif

namespace desktop {
// Declare before application objects: their workers join before the session stops.
class InsightSession {
#if CYMCP_INSIGHT_ENABLED
    cyi::Session session_;
    bool started_ = false;
#endif
public:
    InsightSession() noexcept {
#if CYMCP_INSIGHT_ENABLED
        try {
            const auto* file = std::getenv("CYVIDEOLAB_TRACE_FILE");
            if (!file || !*file) return;
            cyi::Config config;
            config.file = file;
            config.live = false;
            std::string error;
            started_ = session_.Start(config, error);
            if (!started_) std::cerr << "CyVideoLab: trace capture could not start\n";
        } catch (...) { std::cerr << "CyVideoLab: trace capture could not start\n"; }
#endif
    }
    ~InsightSession() {
#if CYMCP_INSIGHT_ENABLED
        if (started_) session_.Stop();
#endif
    }
    InsightSession(const InsightSession&) = delete;
    InsightSession& operator=(const InsightSession&) = delete;
};
} // namespace desktop
