#include "model_hub.hpp"

#include <fstream>
#include <iostream>

namespace {

void expect(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) try {
#else
int main(int argc, char** argv) try {
#endif
    namespace fs = std::filesystem;
    namespace lab = cyvideolab;
    using cymodelhub::Availability;

    if (argc != 3) return 2;
    const fs::path root = argv[1];
    const auto base_url = fs::path(argv[2]).string();
    const auto shared = root / "shared";
    const auto legacy = root / "legacy";
    fs::create_directories(shared);
    const auto weight = shared / "fixture.bin";
    std::ofstream(weight, std::ios::binary) << "test-only-weights";
    const lab::ModelSpec spec{"fixture", "1", "https://example.invalid/fixture.bin",
        lab::sha256_file(weight), fs::file_size(weight), "MIT", "https://example.invalid/license", "https://example.invalid/"};

    cymodelhub::Options options;
    options.data_directory = root / "data";
    options.start_service = false;
    cymodelhub::Client hub(options);
    hub.connect();
    expect(hub.endpoint().starts_with("http://127.0.0.1:"), "The test service did not connect over loopback");
    expect(desktop::check_model_weight(hub, spec).status == Availability::absent, "The empty catalogue must report an absent model");

    cymodelhub::Package package;
    package.name = "CyVideoLab fixture";
    package.entry = "fixture.bin";
    package.files = {{package.entry, spec.byte_size, spec.sha256, "weights"}};
    expect(hub.wait(hub.register_model(shared, package)).state == "ready", "The fake model did not register");
    const auto catalog = desktop::read_model_hub(legacy, std::span(&spec, 1), "CyVideoLab fixture", {}, options);
    expect(catalog.error.empty() && catalog.total == 1 && catalog.weights.at(0).resolution &&
        catalog.weights.at(0).resolution->entry == weight, "The catalogue did not return the shared entry");
    {
        const auto cache = desktop::model_cache_with_hub(legacy, options);
        expect(cache.find(spec) == weight, "The engine did not get the original shared path");
        const auto bytes = cache.load(spec);
        expect(bytes && std::string(bytes->begin(), bytes->end()) == "test-only-weights", "The engine could not read the shared weights");
        expect(!fs::exists(legacy), "The engine wrote a private copy of the shared weights");
    }
    expect(hub.available(), "The service must stay running after a model consumer closes");

    auto absent = spec;
    absent.download_url = "https://example.invalid/missing.bin";
    absent.sha256.assign(64, '1');
    expect(desktop::check_model_weight(hub, absent).status == Availability::absent, "A different model must remain absent");

    auto offline = options;
    offline.data_directory = root / "unavailable";
    expect(desktop::read_model_hub(legacy, std::span(&spec, 1), {}, {}, offline).error_code == "ServiceUnavailable",
        "Missing service must be distinguishable from missing weights");
    const auto cached = lab::ModelCache(legacy).download(spec, [](const auto&, const lab::DownloadSink& sink, auto) {
        constexpr std::string_view payload = "test-only-weights";
        sink({reinterpret_cast<const std::uint8_t*>(payload.data()), payload.size()});
    });
    expect(desktop::model_cache_with_hub(legacy, offline).find(spec) == cached, "Verified legacy cache must work without the service");

    const auto source = shared / "download-source.bin";
    std::ofstream(source, std::ios::binary) << "local-download-fixture";
    auto downloaded = spec;
    downloaded.download_url = base_url + "/install-test.bin";
    downloaded.byte_size = fs::file_size(source);
    downloaded.sha256 = lab::sha256_file(source);
    cymodelhub::InstallRequest request;
    request.url = downloaded.download_url;
    request.filename = "install-test.bin";
    request.sha256 = downloaded.sha256;
    const auto original = hub.install(request);
    expect(desktop::check_model_weight(hub, downloaded).status == Availability::installing, "Expected an in-flight installation");
    desktop::install_model_weight(hub, downloaded, {});
    const auto result = hub.wait(original);
    expect(desktop::check_model_weight(hub, downloaded).entry == result.path, "Both callers must get the same installed weight");
    std::cout << "Connection, exact shared path, missing model, missing service, legacy fallback and shared installation passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
