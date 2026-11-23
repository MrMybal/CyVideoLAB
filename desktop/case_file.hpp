#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace desktop {

struct Bookmark {
    std::uint64_t id{};
    double presentation{};   // seconds on the media presentation clock
    std::string title, note, created;
    std::string snapshot;    // PNG file name inside the case folder, or empty
};

struct JournalEntry {
    std::string time;        // UTC, ISO 8601
    std::string event;
};

// The examiner's case for one video, kept in <preferences>/cases/<sha256>/case.json so it follows
// the content of the file rather than its name or location.
struct CaseFile {
    std::string case_number, examiner, organisation, notes;
    std::vector<Bookmark> bookmarks;
    std::vector<JournalEntry> journal;
    std::uint64_t next_bookmark{1};
};

[[nodiscard]] std::string utc_now();
[[nodiscard]] std::string local_time_text(const std::string& utc);

class CaseStore {
public:
    // Starts a case for a newly opened video; events are kept until the SHA-256 is known.
    void open(std::filesystem::path root);
    // Binds the case to the video's digest, merging any case saved earlier for the same content.
    void bind(const std::string& sha256);
    void close();
    void log(std::string event);
    void save();

    [[nodiscard]] bool bound() const noexcept { return !folder_.empty(); }
    [[nodiscard]] const std::filesystem::path& folder() const noexcept { return folder_; }
    [[nodiscard]] const std::string& sha256() const noexcept { return sha256_; }
    [[nodiscard]] std::string error() const { return error_; }

    CaseFile data;

private:
    std::filesystem::path root_, folder_;
    std::string sha256_, error_;
    bool active_{};
};

} // namespace desktop
