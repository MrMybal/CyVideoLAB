#pragma once

#include <cyvideolab/cyvideolab.hpp>

#include <atomic>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace desktop {

// A background computation with progress, polled from the UI thread.
template<class T>
class Task {
public:
    Task() = default;
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;
    ~Task() { cancel(); }

    // Work signature: T(std::stop_token, std::atomic<float>& progress). Progress is 0..1, or < 0 when unknown.
    template<class Work>
    void start(Work work) {
        cancel();
        result_.reset();
        error_.clear();
        progress_ = -1;
        running_ = true;
        thread_ = std::jthread([this, work = std::move(work)](std::stop_token stop) mutable {
            std::optional<T> value;
            std::string error;
            try {
                value.emplace(work(stop, progress_));
            } catch (const std::exception& failure) {
                error = failure.what();
            }
            std::lock_guard lock(mutex_);
            if (!stop.stop_requested()) {
                pending_ = std::move(value);
                pending_error_ = std::move(error);
            }
            finished_ = true;
        });
    }

    void cancel() {
        thread_.request_stop();
        if (thread_.joinable()) thread_.join();
        std::lock_guard lock(mutex_);
        finished_ = false;
        pending_.reset();
        pending_error_.clear();
        running_ = false;
    }

    void reset() {
        cancel();
        result_.reset();
        error_.clear();
    }

    // Collects a finished computation. True on the frame it completes.
    bool poll() {
        {
            std::lock_guard lock(mutex_);
            if (!finished_) return false;
            finished_ = false;
            result_ = std::move(pending_);
            error_ = std::move(pending_error_);
            pending_.reset();
        }
        if (thread_.joinable()) thread_.join();
        running_ = false;
        return true;
    }

    [[nodiscard]] bool running() const noexcept { return running_; }
    [[nodiscard]] float progress() const noexcept { return progress_.load(); }
    [[nodiscard]] const std::optional<T>& result() const noexcept { return result_; }
    [[nodiscard]] const std::string& error() const noexcept { return error_; }

private:
    std::jthread thread_;
    std::mutex mutex_;
    std::atomic<float> progress_{-1};
    std::optional<T> pending_, result_;
    std::string pending_error_, error_;
    bool finished_{}, running_{};
};

constexpr double no_time = std::numeric_limits<double>::quiet_NaN();

struct PacketRow {
    double pts{no_time}, dts{no_time}, duration{no_time};
    std::uint64_t offset{std::numeric_limits<std::uint64_t>::max()};
    std::uint32_t size{};
    std::int32_t stream{};
    bool key{}, corrupt{};
};

struct StreamPackets {
    int stream{};
    cyvideolab::StreamKind kind{cyvideolab::StreamKind::other};
    std::uint64_t count{}, bytes{}, key_frames{}, corrupt{}, missing_pts{}, dts_regressions{};
    std::uint32_t min_size{std::numeric_limits<std::uint32_t>::max()}, max_size{};
    double first{no_time}, last{no_time};
    double mean_key_interval{no_time}, max_key_interval{no_time};
    std::vector<double> bitrate;  // kbit/s per one-second bin from the stream start
    std::vector<std::size_t> rows; // indices into PacketScan::rows, in file order
};

struct PacketScan {
    std::vector<PacketRow> rows;
    std::vector<StreamPackets> streams;
    bool truncated{};
};

struct ContainerScan {
    std::optional<cyvideolab::ContainerStructure> structure;
    std::string error;
    std::vector<cyvideolab::SoftwareTrace> traces;
};

struct SourceHash {
    std::string sha256;
    std::uint64_t size{};
};

struct GopScan {
    int stream{};
    std::vector<cyvideolab::GopInfo> gops;
};

struct EventScan {
    int stream{};
    cyvideolab::TimelineSummary summary;
    std::vector<cyvideolab::TimelineEvent> events;
};

// Everything the forensic pages compute about the open video, besides the detector report.
class Inspection {
public:
    void open(const std::filesystem::path& file, const cyvideolab::MediaInfo& media);
    void close();
    void poll();
    void scan_gops(int stream);
    void scan_events(int stream);

    [[nodiscard]] bool busy() const noexcept;
    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }

    Task<SourceHash> hash;
    Task<ContainerScan> container;
    Task<PacketScan> packets;
    Task<GopScan> gops;
    Task<EventScan> events;

private:
    std::filesystem::path file_;
    cyvideolab::MediaInfo media_;
    std::uint64_t revision_{};
};

} // namespace desktop
