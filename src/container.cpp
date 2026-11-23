#include <cyvideolab/container.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <string_view>

namespace cyvideolab {
namespace {

class Reader {
public:
    explicit Reader(const std::filesystem::path& file) : stream_(file, std::ios::binary | std::ios::ate) {
        if (!stream_ || stream_.tellg() < 0) {
            throw Error(ErrorCode::io, "Cannot open container for binary inspection");
        }
        size_ = static_cast<std::uint64_t>(stream_.tellg());
    }

    [[nodiscard]] std::uint64_t size() const { return size_; }

    void read(std::uint64_t offset, std::span<char> bytes) {
        if (offset > size_ || bytes.size() > size_ - offset) {
            throw Error(ErrorCode::invalid_input, "Container element extends beyond the file");
        }
        stream_.seekg(static_cast<std::streamoff>(offset));
        if (!stream_.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) {
            throw Error(ErrorCode::io, "Reading container bytes failed");
        }
    }

    std::uint64_t integer(std::uint64_t offset, unsigned count) {
        std::array<char, 8> bytes{};
        read(offset, std::span(bytes).first(count));
        std::uint64_t value = 0;
        for (unsigned i = 0; i < count; ++i) {
            value = (value << 8) | static_cast<unsigned char>(bytes[i]);
        }
        return value;
    }

    std::string text(std::uint64_t offset, std::size_t size) {
        std::string value(size, '\0');
        read(offset, value);
        return value;
    }

private:
    std::ifstream stream_;
    std::uint64_t size_{};
};

void require(bool condition, const char* message) {
    if (!condition) {
        throw Error(ErrorCode::invalid_input, message);
    }
}

std::string hexadecimal(std::uint64_t value) {
    std::array<char, 16> buffer{};
    const auto [end, error] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, 16);
    return error == std::errc{} ? "0x" + std::string(buffer.data(), end) : "unknown";
}

bool printable(char byte) {
    return byte >= ' ' && byte <= '~';
}

std::string box_name(std::string_view value) {
    if (std::ranges::all_of(value, printable)) {
        return std::string(value);
    }
    if (static_cast<unsigned char>(value.front()) == 0xA9 && std::ranges::all_of(value.substr(1), printable)) {
        return "\xC2\xA9" + std::string(value.substr(1));
    }
    std::uint64_t raw = 0;
    for (char byte : value) {
        raw = (raw << 8) | static_cast<unsigned char>(byte);
    }
    return hexadecimal(raw);
}

bool iso_parent(std::string_view type) {
    constexpr std::string_view parents[]{
        "moov", "trak", "mdia", "minf", "stbl", "edts", "dinf", "udta",
        "meta", "ilst", "moof", "traf", "mvex", "mfra", "\xA9" "too"
    };
    return std::ranges::find(parents, type) != std::end(parents);
}

struct EbmlType {
    std::string_view name;
    bool parent{};
    bool text{};
};

EbmlType ebml_type(std::uint64_t id) {
    switch (id) {
    case 0x1a45dfa3: return {"EBML", true};
    case 0x4282: return {"DocType", false, true};
    case 0x18538067: return {"Segment", true};
    case 0x1549a966: return {"Info", true};
    case 0x1654ae6b: return {"Tracks", true};
    case 0xae: return {"TrackEntry", true};
    case 0x6240: return {"ContentEncoding", true};
    case 0x1c53bb6b: return {"Cues"};
    case 0x1f43b675: return {"Cluster"};
    case 0x114d9b74: return {"SeekHead", true};
    case 0x4dbb: return {"Seek", true};
    case 0x4d80: return {"MuxingApp", false, true};
    case 0x5741: return {"WritingApp", false, true};
    case 0x7ba9: return {"Title", false, true};
    case 0x86: return {"CodecID", false, true};
    case 0x1254c367: return {"Tags", true};
    case 0x7373: return {"Tag", true};
    case 0x67c8: return {"SimpleTag", true};
    case 0x45a3: return {"TagName", false, true};
    case 0x4487: return {"TagString", false, true};
    case 0xec: return {"Void"};
    case 0xbf: return {"CRC-32"};
    default: return {};
    }
}

struct Vint {
    std::uint64_t value{};
    unsigned length{};
    bool unknown{};
};

Vint ebml_vint(Reader& reader, std::uint64_t offset, std::uint64_t end, bool id) {
    require(offset < end, "Missing EBML element header");
    const auto first = reader.integer(offset, 1);
    require(first != 0, "Invalid EBML variable-length integer");
    unsigned length = 1;
    while ((first & (0x80U >> (length - 1))) == 0) {
        ++length;
    }
    require(length <= (id ? 4U : 8U) && length <= end - offset, "Invalid EBML header length");
    const auto raw = reader.integer(offset, length);
    const auto mask = (std::uint64_t{1} << (7 * length)) - 1;
    const auto value = id ? raw : raw & mask;
    return {value, length, !id && value == mask};
}

class Scanner {
public:
    Scanner(Reader& reader, const ContainerOptions& options, std::stop_token stop)
        : reader_(reader), options_(options), stop_(stop) {}

    ContainerStructure run() {
        if (reader_.size() >= 4 && reader_.integer(0, 4) == 0x1a45dfa3) {
            result_.kind = ContainerKind::matroska;
            scan_ebml(0, reader_.size(), 0);
            for (const auto& element : result_.elements) {
                if (element.name == "DocType" && element.text && !element.text_truncated) {
                    require(*element.text == "matroska" || *element.text == "webm", "Unsupported EBML document type");
                }
            }
            return std::move(result_);
        }
        require(reader_.size() >= 8, "Container header is incomplete");
        const auto type = reader_.text(4, 4);
        constexpr std::string_view starts[]{"ftyp", "moov", "free", "wide", "mdat", "skip", "pnot", "styp"};
        if (std::ranges::find(starts, type) == std::end(starts)) {
            throw Error(ErrorCode::unsupported, "Unrecognized MP4, MOV or Matroska container");
        }
        result_.kind = ContainerKind::iso_base_media;
        scan_iso(0, reader_.size(), 0, "");
        return std::move(result_);
    }

private:
    bool room(std::uint32_t depth) {
        if (stop_.stop_requested()) {
            throw Error(ErrorCode::cancelled, "Container inspection cancelled");
        }
        if (result_.elements.size() >= options_.max_elements || depth > options_.max_depth) {
            result_.truncated = true;
            return false;
        }
        return true;
    }

    void set_text(ContainerElement& element, std::uint64_t offset, std::uint64_t bytes) {
        const auto size = static_cast<std::size_t>(std::min<std::uint64_t>(bytes, options_.max_text_bytes));
        element.text = reader_.text(offset, size);
        element.text_truncated = bytes > size;
        while (!element.text->empty() && element.text->back() == '\0') {
            element.text->pop_back();
        }
    }

    void scan_iso(std::uint64_t offset, std::uint64_t end, std::uint32_t depth, std::string_view parent) {
        while (offset < end && room(depth)) {
            require(end - offset >= 8, "Incomplete ISO media box header");
            const auto small_size = reader_.integer(offset, 4);
            const auto type = reader_.text(offset + 4, 4);
            std::uint64_t header = 8;
            std::uint64_t size = small_size;
            if (small_size == 1) {
                require(end - offset >= 16, "Incomplete extended ISO media box header");
                size = reader_.integer(offset + 8, 8);
                header = 16;
            } else if (small_size == 0) {
                size = end - offset;
            }
            require(size >= header && size <= end - offset, "Invalid ISO media box size");
            ContainerElement element{box_name(type), depth, offset, offset + header, size - header, {}, false};
            const auto payload = element.payload_offset;
            const auto payload_size = *element.payload_size;
            if (type == "XMP_") {
                set_text(element, payload, payload_size);
            } else if (type == "uuid") {
                require(payload_size >= 16, "Incomplete ISO media UUID");
                constexpr std::string_view xmp_uuid("\xBE\x7A\xCF\xCB\x97\xA9\x42\xE8"
                                                    "\x9C\x71\x99\x94\x91\xE3\xAF\xAC", 16);
                // Content Credentials (C2PA) manifests are stored in this UUID box in ISO media files.
                constexpr std::string_view c2pa_uuid("\xD8\xFE\xC3\xD6\x1B\x0E\x48\x3C"
                                                     "\x92\x97\x58\x28\x87\x7E\xC4\x81", 16);
                const auto identifier = reader_.text(payload, 16);
                if (identifier == xmp_uuid) {
                    element.name = "uuid (XMP)";
                    set_text(element, payload + 16, payload_size - 16);
                } else if (identifier == c2pa_uuid) {
                    element.name = "uuid (C2PA)";
                }
                element.payload_offset += 16;
                *element.payload_size -= 16;
            } else if (type == "data" && parent == "\xA9" "too" && payload_size >= 8) {
                if (reader_.integer(payload, 4) == 1) {
                    set_text(element, payload + 8, payload_size - 8);
                }
            }
            result_.elements.push_back(std::move(element));
            if (iso_parent(type) || parent == "ilst") {
                std::uint64_t children = payload;
                if (type == "meta" && payload_size >= 4) {
                    // QuickTime also permits a meta box without the full-box version and flags.
                    if (payload_size < 8 || reader_.text(payload + 4, 4) != "hdlr") {
                        children += 4;
                    }
                }
                scan_iso(children, offset + size, depth + 1, type);
            }
            offset += size;
        }
    }

    void scan_ebml(std::uint64_t offset, std::uint64_t end, std::uint32_t depth) {
        while (offset < end && room(depth)) {
            const auto id = ebml_vint(reader_, offset, end, true);
            const auto size = ebml_vint(reader_, offset + id.length, end, false);
            const auto payload = offset + id.length + size.length;
            require(size.unknown || size.value <= end - payload, "EBML element exceeds its parent");
            const auto type = ebml_type(id.value);
            ContainerElement element{
                type.name.empty() ? hexadecimal(id.value) : std::string(type.name), depth, offset, payload,
                size.unknown ? std::nullopt : std::optional(size.value), {}, false
            };
            if (!size.unknown && type.text) {
                set_text(element, payload, size.value);
            }
            result_.elements.push_back(std::move(element));
            const auto limit = size.unknown ? end : payload + size.value;
            if (type.parent && (!size.unknown || id.value == 0x18538067)) {
                scan_ebml(payload, limit, depth + 1);
            } else if (size.unknown) {
                result_.truncated = true;
            }
            offset = limit;
        }
    }

    Reader& reader_;
    const ContainerOptions& options_;
    std::stop_token stop_;
    ContainerStructure result_;
};

bool software_tag(std::string key) {
    for (auto& byte : key) {
        if (byte >= 'A' && byte <= 'Z') {
            byte = static_cast<char>(byte + ('a' - 'A'));
        }
    }
    constexpr std::string_view keys[]{
        "encoder", "encoded_by", "software", "writing_application", "writingapp", "muxingapp",
        "com.apple.quicktime.software", "creatortool", "xmp:creatortool"
    };
    return std::ranges::find(keys, key) != std::end(keys);
}

} // namespace

ContainerStructure inspect_container(const std::filesystem::path& file,
    const ContainerOptions& options, std::stop_token stop) {
    if (options.max_depth > 64 || options.max_text_bytes > 16 * 1024 * 1024) {
        throw Error(ErrorCode::invalid_input, "Container inspection limits are too large");
    }
    Reader reader(file);
    return Scanner(reader, options, stop).run();
}

std::vector<SoftwareTrace> software_traces(const MediaInfo& media, const ContainerStructure* structure) {
    std::vector<SoftwareTrace> result;
    const auto append = [&](std::span<const Tag> tags, const std::string& prefix) {
        for (const auto& tag : tags) {
            if (software_tag(tag.key)) {
                result.push_back({prefix + tag.key, tag.value});
            }
        }
    };
    append(media.tags, "format/");
    for (const auto& stream : media.streams) {
        append(stream.tags, "stream/" + std::to_string(stream.index) + "/");
    }
    if (!structure) {
        return result;
    }
    const ContainerElement* previous = nullptr;
    for (const auto& element : structure->elements) {
        const bool encoder = element.name == "data" && previous && previous->name == "\xC2\xA9too"
            && element.depth == previous->depth + 1;
        if (element.text && (encoder || element.name == "MuxingApp" || element.name == "WritingApp")) {
            result.push_back({(encoder ? "\xC2\xA9too/" : "") + element.name + '@' + std::to_string(element.offset),
                              *element.text});
        }
        previous = &element;
    }
    return result;
}

} // namespace cyvideolab
