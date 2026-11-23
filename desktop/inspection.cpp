#include "inspection.hpp"

#include <algorithm>
#include <cmath>

namespace desktop {

namespace fs = std::filesystem;
namespace lab = cyvideolab;

namespace {

constexpr std::size_t max_packet_rows = 2'000'000;

double seconds(const std::optional<lab::Timestamp>& value) {
    if (!value) return no_time;
    const auto t = value->seconds();
    return std::isfinite(t) ? t : no_time;
}

float fraction(double position, double start, double duration) {
    if (!(duration > 0) || !std::isfinite(position)) return -1;
    return static_cast<float>(std::clamp((position - start) / duration, 0.0, 1.0));
}

void summarize(PacketScan& scan, const lab::MediaInfo& media) {
    for (auto& stream : scan.streams) {
        double previous_key = no_time, total_interval = 0;
        std::uint64_t intervals = 0;
        double previous_dts = no_time;
        for (const auto index : stream.rows) {
            const auto& row = scan.rows[index];
            if (std::isfinite(row.dts) && std::isfinite(previous_dts) && row.dts < previous_dts) ++stream.dts_regressions;
            if (std::isfinite(row.dts)) previous_dts = row.dts;
            if (row.key && std::isfinite(row.pts)) {
                if (std::isfinite(previous_key) && row.pts > previous_key) {
                    const auto gap = row.pts - previous_key;
                    total_interval += gap;
                    ++intervals;
                    stream.max_key_interval = std::isfinite(stream.max_key_interval) ? std::max(stream.max_key_interval, gap) : gap;
                }
                previous_key = row.pts;
            }
        }
        if (intervals) stream.mean_key_interval = total_interval / static_cast<double>(intervals);
        if (std::isfinite(stream.first) && std::isfinite(stream.last) && stream.last >= stream.first) {
            const auto bins = static_cast<std::size_t>(std::min(stream.last - stream.first, 86400.0)) + 1;
            stream.bitrate.assign(bins, 0.0);
            for (const auto index : stream.rows) {
                const auto& row = scan.rows[index];
                if (!std::isfinite(row.pts)) continue;
                const auto bin = static_cast<std::size_t>(std::max(0.0, row.pts - stream.first));
                if (bin < bins) stream.bitrate[bin] += row.size * 8.0 / 1000.0;
            }
        }
        const auto info = std::ranges::find(media.streams, stream.stream, &lab::StreamInfo::index);
        if (info != media.streams.end()) stream.kind = info->kind;
    }
}

} // namespace

void Inspection::open(const fs::path& file, const lab::MediaInfo& media) {
    close();
    file_ = file;
    media_ = media;
    ++revision_;
    hash.start([file](std::stop_token stop, std::atomic<float>&) {
        SourceHash result;
        result.size = fs::file_size(file);
        result.sha256 = lab::sha256_file(file, stop);
        return result;
    });
    container.start([file, media](std::stop_token stop, std::atomic<float>&) {
        ContainerScan result;
        try {
            result.structure = lab::inspect_container(file, {}, stop);
        } catch (const lab::Error& error) {
            if (error.code() == lab::ErrorCode::cancelled) throw;
            result.error = error.what();
        }
        result.traces = lab::software_traces(media, result.structure ? &*result.structure : nullptr);
        return result;
    });
    packets.start([file, media](std::stop_token stop, std::atomic<float>& progress) {
        PacketScan scan;
        const auto start = media.start_seconds.value_or(0);
        const auto duration = media.duration_seconds.value_or(0);
        lab::visit_packets(file, [&](const lab::PacketInfo& packet) {
            if (stop.stop_requested()) return false;
            if (scan.rows.size() >= max_packet_rows) {
                scan.truncated = true;
                return false;
            }
            PacketRow row;
            row.stream = packet.stream_index;
            row.pts = seconds(packet.pts);
            row.dts = seconds(packet.dts);
            row.duration = seconds(packet.duration);
            row.offset = packet.file_offset.value_or(std::numeric_limits<std::uint64_t>::max());
            row.size = static_cast<std::uint32_t>(std::min<std::uint64_t>(packet.byte_size, std::numeric_limits<std::uint32_t>::max()));
            row.key = packet.key_frame;
            row.corrupt = packet.corrupt;
            auto stream = std::ranges::find(scan.streams, row.stream, &StreamPackets::stream);
            if (stream == scan.streams.end()) {
                scan.streams.push_back({});
                stream = scan.streams.end() - 1;
                stream->stream = row.stream;
            }
            stream->rows.push_back(scan.rows.size());
            ++stream->count;
            stream->bytes += packet.byte_size;
            stream->key_frames += row.key ? 1U : 0U;
            stream->corrupt += row.corrupt ? 1U : 0U;
            stream->min_size = std::min(stream->min_size, row.size);
            stream->max_size = std::max(stream->max_size, row.size);
            if (std::isfinite(row.pts)) {
                stream->first = std::isfinite(stream->first) ? std::min(stream->first, row.pts) : row.pts;
                stream->last = std::isfinite(stream->last) ? std::max(stream->last, row.pts) : row.pts;
            } else {
                ++stream->missing_pts;
            }
            const auto time = std::isfinite(row.dts) ? row.dts : row.pts;
            if (std::isfinite(time)) progress = fraction(time, start, duration);
            scan.rows.push_back(row);
            return true;
        }, std::nullopt, stop);
        if (stop.stop_requested()) throw lab::Error(lab::ErrorCode::cancelled, "Packet scan cancelled");
        std::ranges::sort(scan.streams, {}, &StreamPackets::stream);
        summarize(scan, media);
        return scan;
    });
}

void Inspection::scan_gops(int stream) {
    gops.start([file = file_, media = media_, stream](std::stop_token stop, std::atomic<float>& progress) {
        GopScan scan;
        scan.stream = stream;
        const auto start = media.start_seconds.value_or(0);
        const auto duration = media.duration_seconds.value_or(0);
        lab::visit_gops(file, [&](const lab::GopInfo& gop) {
            scan.gops.push_back(gop);
            const auto end = seconds(gop.end);
            if (std::isfinite(end)) progress = fraction(end, start, duration);
            return !stop.stop_requested();
        }, stream, stop);
        if (stop.stop_requested()) throw lab::Error(lab::ErrorCode::cancelled, "GOP scan cancelled");
        return scan;
    });
}

void Inspection::scan_events(int stream) {
    events.start([file = file_, media = media_, stream](std::stop_token stop, std::atomic<float>& progress) {
        EventScan scan;
        scan.stream = stream;
        lab::TimelineOptions options;
        options.stream_index = stream;
        const auto info = std::ranges::find(media.streams, stream, &lab::StreamInfo::index);
        const auto fps = info != media.streams.end() ? info->average_frame_rate.value() : 0.0;
        const auto duration = media.duration_seconds.value_or(0);
        const double expected = fps > 0 && duration > 0 ? fps * duration : 0;
        std::uint64_t decoded = 0;
        // The summary counts frames only at the end, so progress follows the events' frame indices.
        scan.summary = lab::analyze_timeline(file, options, [&](const lab::TimelineEvent& event) {
            scan.events.push_back(event);
            decoded = std::max(decoded, event.last_frame);
            if (expected > 0) progress = static_cast<float>(std::min(1.0, static_cast<double>(decoded) / expected));
        }, stop);
        if (stop.stop_requested()) throw lab::Error(lab::ErrorCode::cancelled, "Timeline scan cancelled");
        std::ranges::stable_sort(scan.events, {}, &lab::TimelineEvent::first_frame);
        return scan;
    });
}

void Inspection::close() {
    hash.reset();
    container.reset();
    packets.reset();
    gops.reset();
    events.reset();
    file_.clear();
    media_ = {};
    ++revision_;
}

void Inspection::poll() {
    bool changed = hash.poll();
    changed = container.poll() || changed;
    changed = packets.poll() || changed;
    changed = gops.poll() || changed;
    changed = events.poll() || changed;
    if (changed) ++revision_;
}

bool Inspection::busy() const noexcept {
    return hash.running() || container.running() || packets.running() || gops.running() || events.running();
}

} // namespace desktop
