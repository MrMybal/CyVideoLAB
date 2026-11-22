#include <cyvideolab/plugin_abi.h>

#include <filesystem>
#include <fstream>
#include <string_view>

namespace {

constexpr char manifest[] = R"({
    "id":"org.cyvideolab.test_model",
    "name":"Plugin test fixture",
    "version":"1.0.0",
    "license":"MIT",
    "source":"tests/plugin_fixture.cpp",
    "models":[{
        "id":"plugin-test-model","version":"1",
        "download_url":"https://example.test/model",
        "sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        "byte_size":3,"license":"MIT",
        "license_url":"https://example.test/license","source":"https://example.test/source"
    }]
})";

constexpr std::string_view success = R"({
    "status":"completed",
    "video_stream":0,
    "audio_stream":1,
    "settings":[{"name":"threshold","value":0.4,"unit":"ratio"}],
    "observations":[{
        "kind":"fixture_alert","alert":true,"track_id":7,
        "start":{"frame":0,"pts":{"ticks":0,"time_base":{"numerator":1,"denominator":25}}},
        "end":{"frame":1,"seconds":0.04},
        "region":{"x":1,"y":2,"width":3,"height":4,"raster_width":160,"raster_height":96,"frame":0},
        "metrics":[{"name":"score","value":0.8,"unit":"ratio"}],
        "evidence_frames":[{"position":{"frame":1,"seconds":0.04},"metric":{"name":"sample","value":null,"unit":"ratio"}}]
    }]
})";

int32_t CYVIDEOLAB_PLUGIN_CALL analyze(const CyVideoLabPluginRequestV1* request) noexcept {
    try {
        if (request->stop_requested(request->host_context) || request->model_count != 1 ||
            std::string_view(request->models[0].id) != "plugin-test-model" ||
            std::string_view(request->models[0].version) != "1" ||
            std::string_view(request->source_sha256).size() != 64 || request->source_byte_size == 0) return 1;
        const std::string_view model_path(request->models[0].path_utf8);
        std::ifstream model(std::filesystem::path(std::u8string(model_path.begin(), model_path.end())), std::ios::binary);
        char bytes[3]{};
        if (!model.read(bytes, sizeof(bytes)) || std::string_view(bytes, sizeof(bytes)) != "abc") return 2;
        const auto json = std::string_view(request->video_path_utf8).ends_with(".mkv")
            ? std::string_view(R"({"status":"completed","video_stream":-1})") : success;
        return request->publish_result(request->host_context, json.data(), static_cast<uint32_t>(json.size()));
    } catch (...) {
        return 3;
    }
}

#if defined(CYVIDEOLAB_TEST_WRONG_ABI)
constexpr uint32_t abi = 99;
#else
constexpr uint32_t abi = CYVIDEOLAB_PLUGIN_ABI_V1;
#endif
const CyVideoLabPluginV1 api{sizeof(CyVideoLabPluginV1), abi, manifest, sizeof(manifest) - 1, analyze};

} // namespace

extern "C" CYVIDEOLAB_PLUGIN_EXPORT const CyVideoLabPluginV1* CYVIDEOLAB_PLUGIN_CALL cyvideolab_plugin_v1(void) {
    return &api;
}
