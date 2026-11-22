#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <vector>

namespace cyvideolab {

enum class ErrorCode { io, invalid_input, unsupported, decode, cancelled, integrity, download };

class Error : public std::runtime_error {
public:
    Error(ErrorCode code, const std::string& message) : std::runtime_error(message), code_(code) {}
    [[nodiscard]] ErrorCode code() const noexcept { return code_; }

private:
    ErrorCode code_;
};

struct Rational {
    int numerator{};
    int denominator{1};
    [[nodiscard]] double value() const noexcept;
};

struct Timestamp {
    std::int64_t ticks{};
    Rational time_base;
    [[nodiscard]] double seconds() const noexcept;
};

// Formats a timeline-relative time in MM:SS or MM:SS.mmm.
[[nodiscard]] std::string format_timecode(double seconds, bool milliseconds = true);

struct Rect {
    int x{};
    int y{};
    int width{};
    int height{};
};

struct Tag {
    std::string key;
    std::string value;
};

enum class StreamKind { video, audio, subtitle, data, attachment, other };

struct StreamInfo {
    int index{};
    StreamKind kind{StreamKind::other};
    std::string codec;
    std::string codec_tag;
    std::optional<std::string> profile;
    Rational time_base;
    Rational average_frame_rate;
    std::optional<Timestamp> start;
    std::optional<Timestamp> duration;
    int width{};
    int height{};
    int sample_rate{};
    int channels{};
    bool attached_picture{};
    std::vector<Tag> tags;
};

struct MediaInfo {
    std::string format;
    std::string format_description;
    std::optional<double> start_seconds;
    std::optional<double> duration_seconds;
    std::vector<Tag> tags;
    std::vector<StreamInfo> streams;
    std::string backend_version;
};

struct PacketInfo {
    int stream_index{};
    std::optional<Timestamp> pts;
    std::optional<Timestamp> dts;
    std::optional<Timestamp> duration;
    std::optional<std::uint64_t> file_offset;
    std::uint64_t byte_size{};
    bool key_frame{};
    bool corrupt{};
};

enum class PictureType { unknown, i, p, b, other };
enum class PixelFormat { none, gray8, rgb24 };

struct VideoFrame {
    std::uint64_t index{};
    int stream_index{};
    std::optional<Timestamp> pts;
    std::optional<Timestamp> presentation_time;
    std::optional<Timestamp> packet_dts;
    std::optional<Timestamp> duration;
    PictureType picture_type{PictureType::unknown};
    bool key_frame{};
    bool corrupt{};
    int width{};
    int height{};
    PixelFormat pixel_format{PixelFormat::none};
    std::size_t stride{};
    std::span<const std::uint8_t> pixels;
};

struct AudioFrame {
    int stream_index{};
    std::optional<Timestamp> pts;
    int sample_rate{};
    int channels{};
    std::span<const float> interleaved_samples;
};

struct VideoDecodeOptions {
    std::optional<int> stream_index;
    PixelFormat pixel_format{PixelFormat::none};
    int max_dimension{};
};

// A visitor returning false ends traversal. Frame spans expire when the visitor returns.
using PacketVisitor = std::function<bool(const PacketInfo&)>;
using VideoVisitor = std::function<bool(const VideoFrame&)>;
using AudioVisitor = std::function<bool(const AudioFrame&)>;

[[nodiscard]] MediaInfo inspect_media(const std::filesystem::path& file, std::stop_token stop = {});
void visit_packets(const std::filesystem::path& file, const PacketVisitor& visitor,
                   std::optional<int> stream_index = {}, std::stop_token stop = {});
void visit_video_frames(const std::filesystem::path& file, const VideoDecodeOptions& options,
                        const VideoVisitor& visitor, std::stop_token stop = {});
// Starts from an absolute presentation time, with possible preroll from an earlier key frame.
// Frame indices are relative to this traversal.
void visit_video_frames_from(const std::filesystem::path& file, double seek_seconds,
    const VideoDecodeOptions& options, const VideoVisitor& visitor, std::stop_token stop = {});
void visit_audio_frames(const std::filesystem::path& file, const AudioVisitor& visitor,
                        std::optional<int> stream_index = {}, std::stop_token stop = {});
// Starts from an audio seek point. The caller may trim preroll using each frame's PTS.
void visit_audio_frames_from(const std::filesystem::path& file, double seek_seconds,
    const AudioVisitor& visitor, std::optional<int> stream_index = {}, std::stop_token stop = {});

[[nodiscard]] std::string sha256_file(const std::filesystem::path& file, std::stop_token stop = {});

} // namespace cyvideolab
