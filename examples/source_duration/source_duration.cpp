#include <cyvideolab/plugin_abi.h>

#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string_view>

namespace {

constexpr char manifest[] = R"({
    "id": "org.cyvideolab.source_duration",
    "name": "Source duration",
    "version": "1.0.0",
    "license": "MIT",
    "source": "examples/source_duration/source_duration.cpp"
})";

int32_t CYVIDEOLAB_PLUGIN_CALL analyze(const CyVideoLabPluginRequestV1* request) noexcept {
    if (!request || request->struct_size < sizeof(*request) || request->stop_requested(request->host_context)) return 1;
    const auto send = [&](std::string_view json) {
        return request->publish_result(request->host_context, json.data(), static_cast<uint32_t>(json.size()));
    };
    if (!std::isfinite(request->source_duration_seconds) || request->source_duration_seconds < 0) {
        return send(R"({"status":"insufficient_data","detail":"Container duration is unavailable"})");
    }
    try {
        std::ostringstream json;
        json.imbue(std::locale::classic());
        json << std::setprecision(std::numeric_limits<double>::max_digits10);
        json << R"({"status":"completed","limitations":["Measures the duration reported by the container."],)";
        json << R"("summary":[{"name":"container_duration","unit":"s","value":)" << request->source_duration_seconds << "}]";
        if (std::isfinite(request->source_start_seconds)) {
            json << R"(,"observations":[{"kind":"container_start","alert":false,"start":{"seconds":)"
                 << request->source_start_seconds << "}}]";
        }
        json << '}';
        return send(json.str());
    } catch (...) {
        return 1;
    }
}

const CyVideoLabPluginV1 api{sizeof(CyVideoLabPluginV1), CYVIDEOLAB_PLUGIN_ABI_V1,
    manifest, sizeof(manifest) - 1, analyze};

} // namespace

extern "C" CYVIDEOLAB_PLUGIN_EXPORT const CyVideoLabPluginV1* CYVIDEOLAB_PLUGIN_CALL cyvideolab_plugin_v1(void) {
    return &api;
}
