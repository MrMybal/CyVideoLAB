#include "case_file.hpp"

#include <json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <thread>

namespace desktop {

namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace {

std::tm utc_parts(std::time_t time) {
    std::tm parts{};
#if defined(_WIN32)
    gmtime_s(&parts, &time);
#else
    gmtime_r(&time, &parts);
#endif
    return parts;
}

Json to_json(const CaseFile& data) {
    auto bookmarks = Json::array();
    for (const auto& bookmark : data.bookmarks) {
        bookmarks.push_back({{"id", bookmark.id}, {"presentation_seconds", bookmark.presentation},
            {"title", bookmark.title}, {"note", bookmark.note}, {"created", bookmark.created},
            {"snapshot", bookmark.snapshot}});
    }
    auto journal = Json::array();
    for (const auto& entry : data.journal) journal.push_back({{"time", entry.time}, {"event", entry.event}});
    return {{"schema_version", 1}, {"case_number", data.case_number}, {"examiner", data.examiner},
        {"organisation", data.organisation}, {"notes", data.notes}, {"next_bookmark", data.next_bookmark},
        {"bookmarks", std::move(bookmarks)}, {"journal", std::move(journal)}};
}

CaseFile from_json(const Json& root) {
    CaseFile data;
    data.case_number = root.value("case_number", std::string{});
    data.examiner = root.value("examiner", std::string{});
    data.organisation = root.value("organisation", std::string{});
    data.notes = root.value("notes", std::string{});
    data.next_bookmark = root.value("next_bookmark", std::uint64_t{1});
    for (const auto& item : root.value("bookmarks", Json::array())) {
        Bookmark bookmark;
        bookmark.id = item.value("id", std::uint64_t{});
        bookmark.presentation = item.value("presentation_seconds", 0.0);
        bookmark.title = item.value("title", std::string{});
        bookmark.note = item.value("note", std::string{});
        bookmark.created = item.value("created", std::string{});
        bookmark.snapshot = item.value("snapshot", std::string{});
        // A snapshot name is a plain file name inside the case folder.
        if (bookmark.snapshot.find_first_of("/\\:") != std::string::npos || bookmark.snapshot.starts_with('.'))
            bookmark.snapshot.clear();
        data.next_bookmark = std::max(data.next_bookmark, bookmark.id + 1);
        data.bookmarks.push_back(std::move(bookmark));
    }
    for (const auto& item : root.value("journal", Json::array()))
        data.journal.push_back({item.value("time", std::string{}), item.value("event", std::string{})});
    return data;
}

} // namespace

std::string utc_now() {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    const auto parts = utc_parts(now);
    char buffer[32]{};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &parts);
    return buffer;
}

std::string local_time_text(const std::string& utc) {
    // Expects exactly YYYY-MM-DDTHH:MM:SSZ, as written by utc_now().
    if (utc.size() != 20 || utc[4] != '-' || utc[7] != '-' || utc[10] != 'T' || utc[13] != ':' || utc[16] != ':' || utc[19] != 'Z')
        return utc;
    const auto number = [&](std::size_t at, std::size_t length) {
        int value = 0;
        for (std::size_t i = at; i < at + length; ++i) {
            if (utc[i] < '0' || utc[i] > '9') return -1;
            value = value * 10 + (utc[i] - '0');
        }
        return value;
    };
    std::tm parts{};
    parts.tm_year = number(0, 4);
    parts.tm_mon = number(5, 2);
    parts.tm_mday = number(8, 2);
    parts.tm_hour = number(11, 2);
    parts.tm_min = number(14, 2);
    parts.tm_sec = number(17, 2);
    if (parts.tm_year < 0 || parts.tm_mon < 1 || parts.tm_mday < 1 || parts.tm_hour < 0 || parts.tm_min < 0 || parts.tm_sec < 0)
        return utc;
    parts.tm_year -= 1900;
    parts.tm_mon -= 1;
#if defined(_WIN32)
    const auto time = _mkgmtime(&parts);
    std::tm local{};
    localtime_s(&local, &time);
#else
    const auto time = timegm(&parts);
    std::tm local{};
    localtime_r(&time, &local);
#endif
    char buffer[32]{};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
    return buffer;
}

void CaseStore::open(fs::path root) {
    close();
    root_ = std::move(root);
    active_ = true;
}

void CaseStore::bind(const std::string& sha256) {
    if (!active_ || bound() || sha256.size() != 64 || root_.empty()) return;
    sha256_ = sha256;
    folder_ = root_ / "cases" / sha256;
    std::error_code error;
    fs::create_directories(folder_, error);
    if (error) {
        error_ = "Cannot create the case folder";
        folder_.clear();
        return;
    }
    std::ifstream input(folder_ / "case.json", std::ios::binary);
    if (input) {
        try {
            auto saved = from_json(Json::parse(input));
            // Keep what the examiner already recorded, then this session's events.
            saved.journal.insert(saved.journal.end(), data.journal.begin(), data.journal.end());
            for (auto& bookmark : data.bookmarks) {
                bookmark.id = saved.next_bookmark++;
                saved.bookmarks.push_back(std::move(bookmark));
            }
            data = std::move(saved);
        } catch (const std::exception&) {
            error_ = "The saved case file is damaged; a new one was started";
        }
    }
    save();
}

void CaseStore::close() {
    if (bound()) save();
    data = {};
    folder_.clear();
    sha256_.clear();
    error_.clear();
    active_ = false;
}

void CaseStore::log(std::string event) {
    if (!active_) return;
    data.journal.push_back({utc_now(), std::move(event)});
    save();
}

void CaseStore::save() {
    if (!bound()) return;
    const auto target = folder_ / "case.json";
    const auto temporary = folder_ / "case.json.tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output << to_json(data).dump(2, ' ', false, Json::error_handler_t::replace);
        if (!output) {
            error_ = "Cannot save the case file";
            return;
        }
    }
    // Replace atomically. A scanner or indexer can hold the previous file for a moment on Windows:
    // retry briefly, then fall back to writing in place rather than losing the examiner's work.
    std::error_code error;
    for (int attempt = 0; attempt < 5; ++attempt) {
        fs::rename(temporary, target, error);
        if (!error) {
            error_.clear();
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    std::ofstream output(target, std::ios::binary | std::ios::trunc);
    output << to_json(data).dump(2, ' ', false, Json::error_handler_t::replace);
    output.close();
    fs::remove(temporary, error);
    if (output) error_.clear();
    else error_ = "Cannot save the case file";
}

} // namespace desktop
