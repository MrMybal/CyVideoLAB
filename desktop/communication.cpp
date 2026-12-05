#include "communication.hpp"
#include <cymcp/insight.hpp>

namespace desktop {

const cymcp::Json& native_communication() {
    static_assert(std::string_view(cymcp::version) == "0.8.0");
    static const cymcp::Json info{{"cymcp", cymcp::version}, {"cymcpRevision", CYVIDEOLAB_CYMCP_REVISION},
        {"codeModeCompiled", bool(CYVIDEOLAB_CODE_MODE)}, {"insight", bool(CYMCP_INSIGHT_ENABLED)}};
    return info;
}

} // namespace desktop
