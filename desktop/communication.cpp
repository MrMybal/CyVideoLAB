#include "communication.hpp"

namespace desktop {

const cytools::Json& native_communication() {
    static const auto info = [] {
        auto actual = cytools::Json::parse(cytools_native_info());
        if (actual.at("abi") != 1 || actual.at("version") != CYVIDEOLAB_CYTOOLS_VERSION ||
            actual.at("cymcp") != cymcp::version || actual.at("cymcpRevision") != CYVIDEOLAB_CYMCP_REVISION) {
            throw std::runtime_error("Incompatible CyToolsCore communication library. Reinstall the complete CyVideoLab package.");
        }
        return actual;
    }();
    return info;
}

} // namespace desktop
