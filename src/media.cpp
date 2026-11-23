#include <cyvideolab/media.hpp>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>

#if LIBAVFORMAT_VERSION_MAJOR < 61 || LIBAVCODEC_VERSION_MAJOR < 61
#error CyVideoLab requires FFmpeg 7 or newer.
#endif

namespace cyvideolab {
namespace {

struct FormatDeleter {
    void operator()(AVFormatContext* context) const { avformat_close_input(&context); }
};
struct CodecDeleter {
    void operator()(AVCodecContext* context) const { avcodec_free_context(&context); }
};
struct PacketDeleter {
    void operator()(AVPacket* packet) const { av_packet_free(&packet); }
};
struct FrameDeleter {
    void operator()(AVFrame* frame) const { av_frame_free(&frame); }
};
struct ResamplerDeleter {
    void operator()(SwrContext* context) const { swr_free(&context); }
};
struct ChannelLayout {
    AVChannelLayout value{};
    ~ChannelLayout() { av_channel_layout_uninit(&value); }
};

using FormatPtr = std::unique_ptr<AVFormatContext, FormatDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;

void check(int status, ErrorCode code, const char* action, const std::stop_token& stop) {
    if (stop.stop_requested()) {
        throw Error(ErrorCode::cancelled, "Media operation cancelled");
    }
    if (status < 0) {
        char buffer[AV_ERROR_MAX_STRING_SIZE]{};
        av_strerror(status, buffer, sizeof(buffer));
        throw Error(code, std::string(action) + ": " + buffer);
    }
}

FormatPtr open_input(const std::filesystem::path& file, const std::stop_token& stop) {
    check(0, ErrorCode::io, "", stop);
    std::error_code error;
    const auto absolute = std::filesystem::absolute(file, error);
    if (error || !std::filesystem::is_regular_file(absolute, error)) {
        throw Error(ErrorCode::io, "Expected a readable local media file");
    }

    AVFormatContext* raw = avformat_alloc_context();
    if (!raw) {
        throw std::bad_alloc();
    }
    raw->interrupt_callback = {
        [](void* opaque) -> int { return static_cast<const std::stop_token*>(opaque)->stop_requested(); },
        const_cast<std::stop_token*>(&stop)
    };
    AVDictionary* options = nullptr;
    if (av_dict_set(&options, "protocol_whitelist", "file", 0) < 0 ||
        av_dict_set(&options, "format_whitelist", "mov,matroska,webm", 0) < 0 ||
        av_dict_set(&options, "enable_drefs", "0", 0) < 0) {
        av_dict_free(&options);
        avformat_free_context(raw);
        throw std::bad_alloc();
    }
    const auto path = absolute.u8string();
    const int status = avformat_open_input(&raw, reinterpret_cast<const char*>(path.c_str()), nullptr, &options);
    av_dict_free(&options);
    FormatPtr input(raw);
    check(status, ErrorCode::invalid_input, "Opening MP4, MOV or Matroska input", stop);
    check(avformat_find_stream_info(input.get(), nullptr), ErrorCode::decode, "Reading stream information", stop);
    return input;
}

Rational rational(AVRational value) {
    return {value.num, value.den};
}

std::optional<Timestamp> timestamp(std::int64_t value, AVRational time_base) {
    if (value == AV_NOPTS_VALUE || time_base.num <= 0 || time_base.den <= 0) {
        return {};
    }
    return Timestamp{value, rational(time_base)};
}

std::optional<Timestamp> duration(std::int64_t value, AVRational time_base) {
    return value > 0 ? timestamp(value, time_base) : std::nullopt;
}

std::vector<Tag> tags(const AVDictionary* dictionary) {
    std::vector<Tag> output;
    const AVDictionaryEntry* entry = nullptr;
    while ((entry = av_dict_get(dictionary, "", entry, AV_DICT_IGNORE_SUFFIX))) {
        output.push_back({entry->key, entry->value});
    }
    return output;
}

StreamKind stream_kind(AVMediaType type) {
    switch (type) {
    case AVMEDIA_TYPE_VIDEO: return StreamKind::video;
    case AVMEDIA_TYPE_AUDIO: return StreamKind::audio;
    case AVMEDIA_TYPE_SUBTITLE: return StreamKind::subtitle;
    case AVMEDIA_TYPE_DATA: return StreamKind::data;
    case AVMEDIA_TYPE_ATTACHMENT: return StreamKind::attachment;
    default: return StreamKind::other;
    }
}

PictureType picture_type(AVPictureType type) {
    switch (type) {
    case AV_PICTURE_TYPE_NONE: return PictureType::unknown;
    case AV_PICTURE_TYPE_I: return PictureType::i;
    case AV_PICTURE_TYPE_P: return PictureType::p;
    case AV_PICTURE_TYPE_B: return PictureType::b;
    default: return PictureType::other;
    }
}

AVStream& stream_at(AVFormatContext& input, int index) {
    if (index < 0 || static_cast<unsigned>(index) >= input.nb_streams) {
        throw Error(ErrorCode::invalid_input, "Stream index is out of range");
    }
    return *input.streams[index];
}

AVStream& select_stream(AVFormatContext& input, AVMediaType type, std::optional<int> index,
                        const std::stop_token& stop) {
    const int selected = index ? *index : av_find_best_stream(&input, type, -1, -1, nullptr, 0);
    if (!index) {
        check(selected, ErrorCode::unsupported, "Selecting a media stream", stop);
    }
    auto& stream = stream_at(input, selected);
    if (stream.codecpar->codec_type != type ||
        (type == AVMEDIA_TYPE_VIDEO && (stream.disposition & AV_DISPOSITION_ATTACHED_PIC))) {
        throw Error(ErrorCode::invalid_input, "Selected stream does not contain the requested timed media");
    }
    return stream;
}

void seek_stream(AVFormatContext& input, const AVStream& stream, double seconds, const std::stop_token& stop) {
    const auto scale = av_q2d(stream.time_base);
    const auto ticks = std::floor(seconds / scale);
    if (!(scale > 0) || !std::isfinite(ticks) || ticks <= static_cast<double>(INT64_MIN) ||
        ticks >= static_cast<double>(INT64_MAX)) {
        throw Error(ErrorCode::invalid_input, "Invalid media seek position");
    }
    auto target = static_cast<std::int64_t>(ticks);
    if (stream.start_time != AV_NOPTS_VALUE) {
        if (target <= stream.start_time) {
            return;
        }
        if (stream.duration > 0 && stream.start_time <= INT64_MAX - stream.duration) {
            target = std::min(target, stream.start_time + stream.duration - 1);
        }
    }
    const int status = av_seek_frame(&input, stream.index, target, AVSEEK_FLAG_BACKWARD);
    check(status, ErrorCode::decode, "Seeking media stream", stop);
}

constexpr int max_decode_errors = 64;

template<class Visitor>
void decode(AVFormatContext& input, AVStream& stream, const Visitor& visitor,
            const std::stop_token& stop) {
    const auto* codec = avcodec_find_decoder(stream.codecpar->codec_id);
    if (!codec) {
        throw Error(ErrorCode::unsupported, "No decoder installed for the selected stream");
    }
    std::unique_ptr<AVCodecContext, CodecDeleter> decoder(avcodec_alloc_context3(codec));
    PacketPtr packet(av_packet_alloc());
    std::unique_ptr<AVFrame, FrameDeleter> frame(av_frame_alloc());
    if (!decoder || !packet || !frame) {
        throw std::bad_alloc();
    }
    check(avcodec_parameters_to_context(decoder.get(), stream.codecpar), ErrorCode::decode, "Setting codec parameters", stop);
    decoder->pkt_timebase = stream.time_base;
    check(avcodec_open2(decoder.get(), codec, nullptr), ErrorCode::decode, "Opening decoder", stop);

    // A damaged packet must not end the traversal: forensic inputs are often truncated or altered.
    // The next decoded frame is marked corrupt; a long run of consecutive errors still fails.
    int errors = 0;
    bool damaged = false;
    const auto recoverable = [&](int status) { return status == AVERROR_INVALIDDATA && ++errors <= max_decode_errors; };
    auto drain = [&]() {
        while (true) {
            const int status = avcodec_receive_frame(decoder.get(), frame.get());
            if (status == AVERROR(EAGAIN) || status == AVERROR_EOF) {
                return true;
            }
            if (recoverable(status)) {
                damaged = true;
                continue;
            }
            check(status, ErrorCode::decode, "Decoding frame", stop);
            errors = 0;
            if (damaged) {
                damaged = false;
                frame->flags |= AV_FRAME_FLAG_CORRUPT;
            }
            if (!visitor(*frame, stream)) {
                return false;
            }
            av_frame_unref(frame.get());
        }
    };
    while (true) {
        const int status = av_read_frame(&input, packet.get());
        if (status == AVERROR_EOF) {
            break;
        }
        if (recoverable(status)) {
            damaged = true;
            av_packet_unref(packet.get());
            continue;
        }
        check(status, ErrorCode::decode, "Reading packet", stop);
        if (packet->stream_index == stream.index) {
            const int sent = avcodec_send_packet(decoder.get(), packet.get());
            if (recoverable(sent)) {
                damaged = true;
            } else {
                check(sent, ErrorCode::decode, "Submitting packet", stop);
            }
            if (!drain()) {
                return;
            }
        }
        av_packet_unref(packet.get());
    }
    check(avcodec_send_packet(decoder.get(), nullptr), ErrorCode::decode, "Flushing decoder", stop);
    drain();
}

} // namespace

double Rational::value() const noexcept {
    return denominator != 0 ? static_cast<double>(numerator) / denominator : 0.0;
}

double Timestamp::seconds() const noexcept {
    return static_cast<double>(ticks) * time_base.value();
}

std::string format_timecode(double seconds, bool milliseconds) {
    if (!std::isfinite(seconds)) return "-";
    const auto ms = static_cast<long long>(std::llround(std::clamp(std::abs(seconds), 0.0, 1e9) * 1000));
    const auto sign = seconds < 0 ? "-" : "";
    char buffer[40]{};
    if (milliseconds)
        std::snprintf(buffer, sizeof(buffer), "%s%02lld:%02lld.%03lld", sign, ms / 60000, (ms / 1000) % 60, ms % 1000);
    else
        std::snprintf(buffer, sizeof(buffer), "%s%02lld:%02lld", sign, ms / 60000, (ms / 1000) % 60);
    return buffer;
}

MediaInfo inspect_media(const std::filesystem::path& file, std::stop_token stop) {
    const auto input = open_input(file, stop);
    MediaInfo result;
    result.format = input->iformat->name;
    result.format_description = input->iformat->long_name ? input->iformat->long_name : "";
    if (input->start_time != AV_NOPTS_VALUE) {
        result.start_seconds = static_cast<double>(input->start_time) / AV_TIME_BASE;
    }
    if (input->duration != AV_NOPTS_VALUE) {
        result.duration_seconds = static_cast<double>(input->duration) / AV_TIME_BASE;
    }
    result.tags = tags(input->metadata);
    result.backend_version = av_version_info();
    result.streams.reserve(input->nb_streams);
    for (unsigned i = 0; i < input->nb_streams; ++i) {
        const auto& stream = *input->streams[i];
        const auto& parameters = *stream.codecpar;
        StreamInfo info;
        info.index = stream.index;
        info.kind = stream_kind(parameters.codec_type);
        info.codec = avcodec_get_name(parameters.codec_id);
        if (parameters.codec_tag != 0) {
            char tag[AV_FOURCC_MAX_STRING_SIZE]{};
            av_fourcc_make_string(tag, parameters.codec_tag);
            info.codec_tag = tag;
        }
        if (const auto* profile = avcodec_profile_name(parameters.codec_id, parameters.profile)) {
            info.profile = profile;
        }
        info.time_base = rational(stream.time_base);
        info.average_frame_rate = rational(stream.avg_frame_rate);
        info.start = timestamp(stream.start_time, stream.time_base);
        info.duration = duration(stream.duration, stream.time_base);
        info.width = parameters.width;
        info.height = parameters.height;
        info.sample_rate = parameters.sample_rate;
        info.channels = parameters.ch_layout.nb_channels;
        info.attached_picture = (stream.disposition & AV_DISPOSITION_ATTACHED_PIC) != 0;
        info.tags = tags(stream.metadata);
        result.streams.push_back(std::move(info));
    }
    return result;
}

void visit_packets(const std::filesystem::path& file, const PacketVisitor& visitor,
                   std::optional<int> stream_index, std::stop_token stop) {
    const auto input = open_input(file, stop);
    if (stream_index) {
        stream_at(*input, *stream_index);
    }
    PacketPtr packet(av_packet_alloc());
    if (!packet) {
        throw std::bad_alloc();
    }
    int errors = 0;
    while (true) {
        const int status = av_read_frame(input.get(), packet.get());
        if (status == AVERROR_EOF) {
            check(0, ErrorCode::decode, "", stop);
            return;
        }
        if (status == AVERROR_INVALIDDATA && ++errors <= max_decode_errors) {
            av_packet_unref(packet.get());
            continue;
        }
        check(status, ErrorCode::decode, "Reading packet", stop);
        errors = 0;
        if (!stream_index || packet->stream_index == *stream_index) {
            const auto time_base = stream_at(*input, packet->stream_index).time_base;
            PacketInfo info{
                packet->stream_index, timestamp(packet->pts, time_base), timestamp(packet->dts, time_base),
                duration(packet->duration, time_base), std::nullopt,
                static_cast<std::uint64_t>(packet->size), (packet->flags & AV_PKT_FLAG_KEY) != 0,
                (packet->flags & AV_PKT_FLAG_CORRUPT) != 0
            };
            if (packet->pos >= 0) {
                info.file_offset = static_cast<std::uint64_t>(packet->pos);
            }
            if (!visitor(info)) {
                return;
            }
        }
        av_packet_unref(packet.get());
    }
}

static void decode_video_frames(const std::filesystem::path& file, const VideoDecodeOptions& options,
    const VideoVisitor& visitor, std::optional<double> seek, std::stop_token stop) {
    if (options.max_dimension < 0) {
        throw Error(ErrorCode::invalid_input, "Maximum frame dimension cannot be negative");
    }
    const auto input = open_input(file, stop);
    auto& stream = select_stream(*input, AVMEDIA_TYPE_VIDEO, options.stream_index, stop);
    if (seek) {
        seek_stream(*input, stream, *seek, stop);
    }
    std::unique_ptr<SwsContext, decltype(&sws_freeContext)> scaler(nullptr, sws_freeContext);
    std::vector<std::uint8_t> raster;
    std::uint64_t index = 0;
    decode(*input, stream, [&](const AVFrame& frame, const AVStream& selected) {
        const AVRational base = selected.time_base;
        VideoFrame output{
            index++, selected.index, timestamp(frame.pts, base), timestamp(frame.best_effort_timestamp, base),
            timestamp(frame.pkt_dts, base), duration(frame.duration, base), picture_type(frame.pict_type),
            (frame.flags & AV_FRAME_FLAG_KEY) != 0, ((frame.flags & AV_FRAME_FLAG_CORRUPT) != 0)
                || frame.decode_error_flags != 0,
            frame.width, frame.height, options.pixel_format, 0, {}
        };
        if (options.pixel_format == PixelFormat::none) {
            return visitor(output);
        }
        if (frame.width <= 0 || frame.height <= 0) {
            throw Error(ErrorCode::decode, "Invalid decoded frame dimensions");
        }
        const int longest = std::max(frame.width, frame.height);
        if (options.max_dimension > 0 && longest > options.max_dimension) {
            output.width = std::max(1, static_cast<int>(std::int64_t{frame.width} * options.max_dimension / longest));
            output.height = std::max(1, static_cast<int>(std::int64_t{frame.height} * options.max_dimension / longest));
        }
        const bool rgb = options.pixel_format == PixelFormat::rgb24;
        const auto format = rgb ? AV_PIX_FMT_RGB24 : AV_PIX_FMT_GRAY8;
        output.stride = static_cast<std::size_t>(output.width) * (rgb ? 3 : 1);
        if (output.stride > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
            static_cast<std::size_t>(output.height) > (raster.max_size() - 64) / output.stride) {
            throw Error(ErrorCode::decode, "Decoded raster is too large");
        }
        const auto raster_size = output.stride * static_cast<std::size_t>(output.height);
        raster.resize(raster_size + 64);
        scaler.reset(sws_getCachedContext(scaler.release(), frame.width, frame.height,
            static_cast<AVPixelFormat>(frame.format), output.width, output.height, format,
            SWS_BILINEAR, nullptr, nullptr, nullptr));
        if (!scaler) {
            throw Error(ErrorCode::decode, "Creating pixel converter failed");
        }
        std::uint8_t* const planes[4]{raster.data()};
        const int lines[4]{static_cast<int>(output.stride)};
        check(sws_scale(scaler.get(), frame.data, frame.linesize, 0, frame.height, planes, lines),
              ErrorCode::decode, "Converting video pixels", stop);
        output.pixels = std::span(raster).first(raster_size);
        return visitor(output);
    }, stop);
}

void visit_video_frames(const std::filesystem::path& file, const VideoDecodeOptions& options,
                        const VideoVisitor& visitor, std::stop_token stop) {
    decode_video_frames(file, options, visitor, {}, stop);
}

void visit_video_frames_from(const std::filesystem::path& file, double seek_seconds,
    const VideoDecodeOptions& options, const VideoVisitor& visitor, std::stop_token stop) {
    decode_video_frames(file, options, visitor, seek_seconds, stop);
}

static void decode_audio_frames(const std::filesystem::path& file, const AudioVisitor& visitor,
    std::optional<int> stream_index, std::optional<double> seek, std::stop_token stop) {
    const auto input = open_input(file, stop);
    auto& stream = select_stream(*input, AVMEDIA_TYPE_AUDIO, stream_index, stop);
    if (seek) {
        seek_stream(*input, stream, *seek, stop);
    }
    std::unique_ptr<SwrContext, ResamplerDeleter> converter;
    ChannelLayout layout;
    int rate = 0;
    int format = AV_SAMPLE_FMT_NONE;
    std::vector<float> samples;
    decode(*input, stream, [&](const AVFrame& frame, const AVStream& selected) {
        const int channels = frame.ch_layout.nb_channels;
        if (channels <= 0 || frame.sample_rate <= 0 || frame.nb_samples < 0) {
            throw Error(ErrorCode::decode, "Invalid decoded audio format");
        }
        if (!converter || rate != frame.sample_rate || format != frame.format ||
            av_channel_layout_compare(&layout.value, &frame.ch_layout) != 0) {
            av_channel_layout_uninit(&layout.value);
            check(av_channel_layout_copy(&layout.value, &frame.ch_layout), ErrorCode::decode, "Copying audio layout", stop);
            rate = frame.sample_rate;
            format = frame.format;
            SwrContext* raw = nullptr;
            const int status = swr_alloc_set_opts2(&raw, &layout.value, AV_SAMPLE_FMT_FLT, rate,
                &layout.value, static_cast<AVSampleFormat>(format), rate, 0, nullptr);
            converter.reset(raw);
            check(status, ErrorCode::decode, "Configuring audio conversion", stop);
            check(swr_init(converter.get()), ErrorCode::decode, "Initializing audio conversion", stop);
        }
        const auto channel_count = static_cast<std::size_t>(channels);
        if (static_cast<std::size_t>(frame.nb_samples) > samples.max_size() / channel_count) {
            throw Error(ErrorCode::decode, "Decoded audio buffer is too large");
        }
        samples.resize(static_cast<std::size_t>(frame.nb_samples) * channel_count);
        std::uint8_t* output[] = {reinterpret_cast<std::uint8_t*>(samples.data())};
        const auto plane_count = av_sample_fmt_is_planar(static_cast<AVSampleFormat>(format)) ? channels : 1;
        std::vector<const std::uint8_t*> planes(frame.extended_data, frame.extended_data + plane_count);
        const int count = swr_convert(converter.get(), output, frame.nb_samples, planes.data(), frame.nb_samples);
        check(count, ErrorCode::decode, "Converting audio samples", stop);
        return visitor({selected.index, timestamp(frame.best_effort_timestamp, selected.time_base), rate, channels,
            std::span(samples).first(static_cast<std::size_t>(count) * channel_count)});
    }, stop);
}

void visit_audio_frames(const std::filesystem::path& file, const AudioVisitor& visitor,
                        std::optional<int> stream_index, std::stop_token stop) {
    decode_audio_frames(file, visitor, stream_index, {}, stop);
}

void visit_audio_frames_from(const std::filesystem::path& file, double seek_seconds, const AudioVisitor& visitor,
                             std::optional<int> stream_index, std::stop_token stop) {
    decode_audio_frames(file, visitor, stream_index, seek_seconds, stop);
}

} // namespace cyvideolab
