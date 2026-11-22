#include <cyvideolab/models.hpp>

#include <curl/curl.h>

#include <exception>
#include <limits>
#include <memory>

namespace cyvideolab {
namespace {

class CurlGlobal {
public:
    CurlGlobal() {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
            throw Error(ErrorCode::download, "Initializing libcurl failed");
        }
    }
    ~CurlGlobal() { curl_global_cleanup(); }
};

struct Transfer {
    const DownloadSink& sink;
    std::stop_token stop;
    std::exception_ptr error;
};

std::size_t on_data(char* data, std::size_t size, std::size_t count, void* payload) noexcept {
    auto& transfer = *static_cast<Transfer*>(payload);
    if (size == 0 || count > (std::numeric_limits<std::size_t>::max)() / size) {
        return 0;
    }
    const auto bytes = size * count;
    try {
        transfer.sink({reinterpret_cast<const std::uint8_t*>(data), bytes});
        return bytes;
    } catch (...) {
        transfer.error = std::current_exception();
        return 0;
    }
}

int on_progress(void* payload, curl_off_t, curl_off_t, curl_off_t, curl_off_t) noexcept {
    return static_cast<Transfer*>(payload)->stop.stop_requested() ? 1 : 0;
}

} // namespace

ModelDownload https_transport(const HttpsOptions& options) {
    const auto ca_bundle = options.ca_bundle.u8string();
    return [ca_bundle](const std::string& url, const DownloadSink& sink, std::stop_token stop) {
        if (stop.stop_requested()) {
            throw Error(ErrorCode::cancelled, "Model download cancelled");
        }
        static const CurlGlobal curl;
        std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle(curl_easy_init(), curl_easy_cleanup);
        if (!handle) {
            throw Error(ErrorCode::download, "Creating a libcurl transfer failed");
        }
        const auto set = [&]<class Value>(CURLoption option, Value value) {
            const auto status = curl_easy_setopt(handle.get(), option, value);
            if (status != CURLE_OK) {
                throw Error(ErrorCode::download, std::string("Configuring HTTPS failed: ") + curl_easy_strerror(status));
            }
        };
        Transfer transfer{sink, stop, {}};
        set(CURLOPT_URL, url.c_str());
        set(CURLOPT_PROTOCOLS_STR, "https");
        set(CURLOPT_REDIR_PROTOCOLS_STR, "https");
        set(CURLOPT_FOLLOWLOCATION, 1L);
        set(CURLOPT_MAXREDIRS, 5L);
        set(CURLOPT_DISALLOW_USERNAME_IN_URL, 1L);
        set(CURLOPT_SSL_VERIFYPEER, 1L);
        set(CURLOPT_SSL_VERIFYHOST, 2L);
        if (!ca_bundle.empty()) {
            set(CURLOPT_CAINFO, reinterpret_cast<const char*>(ca_bundle.c_str()));
        }
        set(CURLOPT_FAILONERROR, 1L);
        set(CURLOPT_NOSIGNAL, 1L);
        set(CURLOPT_CONNECTTIMEOUT, 15L);
        set(CURLOPT_LOW_SPEED_LIMIT, 1L);
        set(CURLOPT_LOW_SPEED_TIME, 30L);
        set(CURLOPT_USERAGENT, "CyVideoLab/0.1");
        set(CURLOPT_WRITEDATA, &transfer);
        set(CURLOPT_WRITEFUNCTION, &on_data);
        set(CURLOPT_NOPROGRESS, 0L);
        set(CURLOPT_XFERINFODATA, &transfer);
        set(CURLOPT_XFERINFOFUNCTION, &on_progress);
        const auto result = curl_easy_perform(handle.get());
        if (transfer.error) {
            std::rethrow_exception(transfer.error);
        }
        if (stop.stop_requested()) {
            throw Error(ErrorCode::cancelled, "Model download cancelled");
        }
        if (result != CURLE_OK) {
            throw Error(ErrorCode::download, std::string("HTTPS download failed: ") + curl_easy_strerror(result));
        }
    };
}

} // namespace cyvideolab
