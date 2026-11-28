#include "app.hpp"
#if CYVIDEOLAB_DESKTOP_MCP
#include "mcp_server.hpp"
#endif
#if CYVIDEOLAB_DESKTOP_TESTS
#include "forensic_view_probe.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace desktop {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

std::string tr(const char* text) { return cyui::tr(text); }
std::string label(const char* text) { return cyui::trLabel(text); }

std::string local_file_url(const fs::path& file) {
    const auto path = fs::absolute(file).lexically_normal().generic_u8string();
    std::string url = path.starts_with(u8"//") ? "file:" : path.starts_with(u8'/') ? "file://" : "file:///";
    constexpr std::string_view hex = "0123456789ABCDEF";
    for (std::size_t i = 0; i < path.size(); ++i) {
        const auto byte = path[i];
        const bool drive_separator = i == 1 && byte == u8':' && path.size() > 2 && path[2] == u8'/';
        if ((byte >= u8'a' && byte <= u8'z') || (byte >= u8'A' && byte <= u8'Z') ||
            (byte >= u8'0' && byte <= u8'9') || byte == u8'/' || byte == u8'-' || byte == u8'_' ||
            byte == u8'.' || byte == u8'~' || drive_separator) {
            url += static_cast<char>(byte);
        } else {
            url += '%';
            url += hex[byte >> 4];
            url += hex[byte & 15];
        }
    }
    return url;
}

std::string format_bytes(std::uint64_t bytes) {
    char buffer[64]{};
    const double value = static_cast<double>(bytes);
    if (bytes < 1024) std::snprintf(buffer, sizeof(buffer), "%llu %s", static_cast<unsigned long long>(bytes), cyui::locale() == "fr" ? "o" : "B");
    else if (value < 1024.0 * 1024) std::snprintf(buffer, sizeof(buffer), "%.1f KiB", value / 1024);
    else if (value < 1024.0 * 1024 * 1024) std::snprintf(buffer, sizeof(buffer), "%.2f MiB", value / (1024.0 * 1024));
    else std::snprintf(buffer, sizeof(buffer), "%.2f GiB", value / (1024.0 * 1024 * 1024));
    return buffer;
}

std::string format_seconds(double seconds) {
    if (!std::isfinite(seconds)) return "—";
    char buffer[64]{};
    if (std::abs(seconds) < 1 && seconds != 0) std::snprintf(buffer, sizeof(buffer), "%.1f ms", seconds * 1000);
    else std::snprintf(buffer, sizeof(buffer), "%.3f s", seconds);
    return buffer;
}

namespace {

struct DialogRequest { std::shared_ptr<DialogInbox> inbox; Dialog type; };

void SDLCALL dialog_callback(void* context, const char* const* paths, int) {
    const std::unique_ptr<DialogRequest> request(static_cast<DialogRequest*>(context));
    DialogResult selection{request->type, {}, {}};
    try {
        if (!paths) selection.error = SDL_GetError();
        else if (paths[0]) selection.path = path_from_utf8(paths[0]);
    } catch (const std::exception& error) {
        selection.error = error.what();
    }
    std::lock_guard lock(request->inbox->mutex);
    request->inbox->result = std::move(selection);
}

std::string lowercase_extension(const fs::path& file) {
    auto extension = utf8(file.extension());
    std::ranges::transform(extension, extension.begin(), [](char ch) {
        return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + 'a' - 'A') : ch;
    });
    return extension;
}

struct PageEntry {
    Page page;
    const char* icon;
    const char* name;
};

constexpr std::array<PageEntry, 13> page_entries{{
    {Page::overview, cyui::icon::home, "Overview"},
    {Page::review, cyui::icon::video, "Review"},
    {Page::detectors, cyui::icon::search, "Detectors"},
    {Page::case_file, cyui::icon::edit, "Case"},
    {Page::frames, cyui::icon::photo, "Frame analysis"},
    {Page::audio, cyui::icon::audio, "Audio"},
    {Page::metadata, cyui::icon::tag, "Metadata"},
    {Page::structure, cyui::icon::list, "Container structure"},
    {Page::packets, cyui::icon::grid, "Packets and GOP"},
    {Page::events, cyui::icon::clock, "Temporal events"},
    {Page::report, cyui::icon::document, "JSON report"},
    {Page::models, cyui::icon::download, "Models"},
    {Page::integration, cyui::icon::connect, "MCP integration"},
}};

const PageEntry& entry_for(Page page) {
    return *std::ranges::find(page_entries, page, &PageEntry::page);
}

} // namespace

// ---- Construction ---------------------------------------------------------------

App::App(SDL_Window* window, SDL_Renderer* renderer, bool audio, fs::path preferences, fs::path cases, fs::path cache,
    fs::path executable, InstallerLocation installer, std::vector<fs::path> plugin_paths, bool plugin_folder)
    : window_(window), player_(renderer, audio), frame_lab_(renderer), audio_lab_(renderer),
      preferences_(std::move(preferences)), cases_(std::move(cases)), cache_(std::move(cache)),
      executable_(std::move(executable)), installer_(std::move(installer)),
      plugin_paths_(std::move(plugin_paths)) {
    for (const auto& path : plugin_paths_) {
        auto plugin = lab::AnalysisPlugin::load(path);
        if (std::ranges::any_of(plugins_, [&](const lab::AnalysisPlugin& previous) {
            return previous.info().id == plugin.info().id;
        })) throw std::runtime_error("Duplicate plugin ID: " + plugin.info().id);
        plugins_.push_back(plugin);
    }
    // Plugins installed next to the application load automatically; a broken one is reported, not fatal.
    std::error_code error;
    const auto folder = executable_.parent_path() / "plugins";
    if (plugin_folder && fs::is_directory(folder, error)) {
        std::vector<fs::path> modules;
        for (const auto& entry : fs::directory_iterator(folder, error)) {
            const auto extension = lowercase_extension(entry.path());
            if (entry.is_regular_file(error) && (extension == ".dll" || extension == ".so" || extension == ".dylib"))
                modules.push_back(entry.path());
        }
        std::ranges::sort(modules);
        for (const auto& module : modules) {
            try {
                auto plugin = lab::AnalysisPlugin::load(module);
                if (std::ranges::none_of(plugins_, [&](const lab::AnalysisPlugin& previous) {
                    return previous.info().id == plugin.info().id;
                })) {
                    plugins_.push_back(plugin);
                    plugin_paths_.push_back(module);
                }
            } catch (const std::exception& failure) {
                problem_ = tr("A plugin could not be loaded") + ": " + utf8(module.filename()) + " — " + failure.what();
            }
        }
    }
    load_preferences();
    load_reliability();
    if (installer_.needs_confirmation()) installer_.run(Installer::Action::startup);
}

App::~App() {
    worker_.request_stop();
    if (worker_.joinable()) worker_.join();
}

void App::poll_installer() {
    using Action = Installer::Action;
    if (!installer_.managed()) return;
    if (const auto result = installer_.poll()) {
        if (!result->error.empty()) {
            SDL_Log("CyInstaller: %s", result->error.c_str());
            if (result->action != Action::automatic_check) {
                const auto message = tr("CyInstaller could not complete the request") + " — " + result->error;
                cyui::notify(message.c_str(), cyui::Tone::error);
            }
        } else if (result->action == Action::startup) {
            if (result->code == 103) {
                installer_auto_done_ = true;
                if (installer_.show_window(true, std::string(cyui::locale()))) {
                    request_close();
                    return;
                }
                cyui::notify(tr("CyInstaller could not open its window").c_str(), cyui::Tone::error);
            } else if (result->code == 0 && result->status == "pending") {
                installer_confirm_pending_ = true;
            }
        } else if (result->action == Action::automatic_check || result->action == Action::manual_check) {
            if (result->code == 100 || result->code == 102) {
                if (result->action == Action::manual_check) {
                    if (!installer_.show_window(false, std::string(cyui::locale())))
                        cyui::notify(tr("CyInstaller could not open its window").c_str(), cyui::Tone::error);
                } else {
                    const auto message = tr("Update available") + " — " + result->version;
                    cyui::notify(message.c_str(), cyui::Tone::neutral);
                }
            } else if (result->action == Action::manual_check) {
                const char* message = result->offline ? "Update source is offline. CyInstaller used its cache." :
                    result->status == "up_to_date" ? "CyVideoLab is up to date" : "No update is offered by CyInstaller";
                cyui::notify(tr(message).c_str(), cyui::Tone::neutral);
            }
        }
    }
    if (installer_.busy() || !ready() || failed()) return;
    if (std::exchange(installer_confirm_pending_, false)) {
        installer_.run(Action::confirm);
    } else if (!std::exchange(installer_auto_done_, true)) {
        installer_.run(Action::automatic_check);
    }
}

void App::request_close() {
    if (installer_.managed()) {
        const char* reason = nullptr;
        if (busy() || dialog_open_ || bookmark_modal_) reason = "Finish or cancel the current operation before closing.";
        else if (report_unsaved_) reason = "Save the analysis report before closing.";
        else if (case_.bound()) {
            case_.save();
            if (!case_.error().empty()) reason = "The case could not be saved. CyVideoLab is still open.";
        }
        if (reason) {
            cyui::notify(tr(reason).c_str(), cyui::Tone::warning);
            return;
        }
    }
    quit_ = true;
}

void App::load_preferences() {
    if (preferences_.empty()) return;
    {
        std::ifstream setting(preferences_ / "language.txt");
        std::string language;
        if (setting >> language && (language == "fr" || language == "en")) cyui::setLocale(language.c_str());
    }
    std::ifstream recent(preferences_ / "recent.txt", std::ios::binary);
    std::string line;
    while (recent_.size() < 8 && std::getline(recent, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) recent_.push_back(path_from_utf8(line));
    }
}

void App::remember_recent(const fs::path& file) {
    std::error_code error;
    auto absolute = fs::absolute(file, error);
    if (error) return;
    std::erase(recent_, absolute);
    recent_.insert(recent_.begin(), absolute);
    if (recent_.size() > 8) recent_.resize(8);
    if (preferences_.empty()) return;
    std::ofstream list(preferences_ / "recent.txt", std::ios::binary);
    for (const auto& item : recent_) list << utf8(item) << '\n';
}

// ---- Public entry points --------------------------------------------------------

void App::open_video(const fs::path& file, fs::path report) {
    if (file.empty()) return;
    if (busy()) {
        cyui::notify(tr("Wait for the current operation to finish or cancel it").c_str(), cyui::Tone::warning);
        return;
    }
    pending_report_ = std::move(report);
    start(Job::opening, [file](std::stop_token stop) {
        WorkResult result;
        result.video = file;
        result.media = lab::inspect_media(file, stop);
        return result;
    });
}

void App::dropped(const fs::path& file) {
    if (lowercase_extension(file) == ".json") open_report(file);
    else open_video(file);
}

bool App::ready() const {
    return !busy() && !dialog_open_ && !inspection_.busy() &&
        (page_ != Page::models || !hub_catalog_.running()) &&
        (player_.file().empty() || player_.frame_presentation());
}

bool App::set_initial_page(std::string_view name, bool detect_events) {
    constexpr std::array<std::pair<std::string_view, Page>, 13> names{{
        {"overview", Page::overview}, {"review", Page::review}, {"detectors", Page::detectors},
        {"case", Page::case_file}, {"frames", Page::frames}, {"audio", Page::audio},
        {"metadata", Page::metadata}, {"structure", Page::structure}, {"packets", Page::packets},
        {"events", Page::events}, {"report", Page::report}, {"models", Page::models}, {"integration", Page::integration}}};
    initial_events_ = detect_events;
    if (name.empty()) return true;
    const auto found = std::ranges::find(names, name, &decltype(names)::value_type::first);
    if (found == names.end()) return false;
    initial_page_ = found->second;
    page_ = found->second;
    return true;
}
bool App::failed() const { return !problem_.empty() || !player_.snapshot().error.empty(); }

#if CYVIDEOLAB_DESKTOP_TESTS
void App::exercise_timeline(std::string tool) {
    page_ = Page::review;
    view::ForensicViewProbe::start(forensic_, std::move(tool));
}
std::optional<ImVec2> App::test_target() const { return view::ForensicViewProbe::target(forensic_); }
bool App::test_seek_complete() const {
    const auto expected = view::ForensicViewProbe::selected_time(forensic_);
    const auto frame = player_.frame_presentation();
    return expected && frame && std::abs(player_.snapshot().position + player_.origin() - *expected) < 1e-7 &&
        std::abs(*frame - *expected) < .1;
}
void App::exercise_case(fs::path report) { case_exercise_ = std::move(report); }
#if CYVIDEOLAB_DESKTOP_CHAT
void App::exercise_chat(std::string url, std::string follow_up) {
    show_chat_ = true;
    chat_.exercise(std::move(url), std::move(follow_up));
}
bool App::chat_exercise_finished() const { return document_ && chat_.exercise_finished(); }
bool App::chat_exercise_failed() const { return chat_.exercise_failed(); }
void App::save_chat_exercise(const fs::path& output) const { chat_.save_exercise(output); }
#endif
#endif

void App::tick(double delta) {
#if CYVIDEOLAB_DESKTOP_CHAT
    chat_.poll();
    if (chat_request_ && chat_request_->cancelled()) worker_.request_stop();
#endif
    poll_work();
    poll_dialog();
    hub_catalog_.poll();
    if (page_ == Page::models && !hub_catalog_.result() && hub_catalog_.error().empty()) refresh_model_hub();
    inspection_.poll();
    frame_lab_.poll();
    audio_lab_.poll();
    bind_case();
#if CYVIDEOLAB_DESKTOP_TESTS
    if (!case_exercise_.empty() && !case_exercise_done_ && case_.bound() && player_.frame_presentation() && !busy() &&
        inspection_.container.result() && inspection_.packets.result()) {
        add_bookmark();
        bookmark_modal_ = false;
        case_.data.bookmarks.back().note = "Exercise observation";
        case_.data.case_number = "TEST-001";
        case_.data.examiner = "Exercise";
        case_.save();
        write_expert_report(case_exercise_, false);
        case_exercise_done_ = true;
    }
#endif
    {
        std::vector<double> bookmarks;
        for (const auto& bookmark : case_.data.bookmarks) bookmarks.push_back(bookmark.presentation);
        forensic_.set_bookmarks(std::move(bookmarks));
    }
    player_.tick(delta);
#if CYVIDEOLAB_DESKTOP_CHAT
    if (!busy() && !dialog_open_) {
        if (auto requested = chat_.take_analysis()) {
            if (player_.file().empty()) requested->fail("NoVideo", "Open a video in CyVideoLab.");
            else {
                chat_request_ = std::move(requested);
                analyze(false);
            }
        }
    }
#endif
}

// ---- Background work ------------------------------------------------------------

template<class Action>
void App::start(Job job, Action action) {
    if (busy()) return;
    problem_.clear();
    job_ = job;
    job_started_ = std::chrono::steady_clock::now();
    worker_ = std::jthread([this, action = std::move(action)](std::stop_token stop) {
        WorkResult result;
        try {
            result = action(stop);
        } catch (const std::exception& error) {
            result.error = error.what();
        }
        result.cancelled = stop.stop_requested();
        std::lock_guard lock(work_mutex_);
        work_result_ = std::move(result);
    });
}

void App::cancel_work() {
    if (busy()) worker_.request_stop();
}

void App::poll_work() {
    std::optional<WorkResult> result;
    {
        std::lock_guard lock(work_mutex_);
        result.swap(work_result_);
    }
    if (!result) return;
    if (worker_.joinable()) worker_.join();
    const auto completed = std::exchange(job_, Job::none);
    if (completed == Job::downloading) refresh_model_hub();
    const bool from_user = std::exchange(user_analysis_, false);
#if CYVIDEOLAB_DESKTOP_CHAT
    auto request = completed == Job::analyzing ? std::exchange(chat_request_, {}) : nullptr;
    if (request && request->cancelled()) result->cancelled = true;
#endif
    if (result->cancelled) {
#if CYVIDEOLAB_DESKTOP_CHAT
        if (request) request->fail("AnalysisCancelled", "The video analysis was cancelled.");
#endif
        if (completed == Job::opening) pending_report_.clear();
        cyui::notify(tr("Operation cancelled").c_str(), cyui::Tone::neutral);
        return;
    }
    if (!result->error.empty()) {
#if CYVIDEOLAB_DESKTOP_CHAT
        if (request) request->fail("AnalysisError", result->error);
#endif
        problem_ = std::move(result->error);
        if (completed == Job::opening) pending_report_.clear();
        return;
    }
    try {
        if (result->media) {
            player_.open(std::move(result->video), std::move(*result->media));
            remember_recent(player_.file());
#if CYVIDEOLAB_DESKTOP_CHAT
            chat_.open_video(player_.file(), *player_.media_info());
#endif
            inspection_.open(player_.file(), *player_.media_info());
            frame_lab_.close();
            audio_lab_.close();
            audio_stream_ = -1;
            rms_source_ = nullptr;
            case_.open(cases_);
            {
                std::error_code size_error;
                const auto size = std::filesystem::file_size(player_.file(), size_error);
                log(tr("Video opened") + ": " + utf8(fs::absolute(player_.file())) + " (" + std::to_string(size) + " " + tr("bytes") + ")");
            }
            set_report({});
            selected_element_.reset();
            selected_packet_.reset();
            selected_event_.reset();
            collapsed_elements_.clear();
            packet_stream_ = -1;
            page_ = initial_page_.value_or(Page::review);
            initial_page_.reset();
            if (std::exchange(initial_events_, false)) inspection_.scan_events(video_stream());
            auto pending = std::exchange(pending_report_, {});
            if (initial_seek_ > 0) player_.seek(std::exchange(initial_seek_, 0.0));
            if (!pending.empty()) open_report(pending);
        }
        if (result->report) {
            set_report(std::move(result->report));
            if (completed == Job::importing) {
                cyui::notify(tr("Report matched to video").c_str(), cyui::Tone::success);
                log(tr("JSON report imported and matched by SHA-256"));
            } else if (completed == Job::analyzing) {
                report_unsaved_ = true;
                const auto alerts = forensic_.alert_count();
                const auto text = tr("Analysis complete") + " · " + std::to_string(alerts) + " " + tr("alerts");
                log(text + " (CyVideoLab " + document_->report->base.library_version + ")");
                cyui::notify(text.c_str(), alerts ? cyui::Tone::warning : cyui::Tone::success);
                if (from_user) page_ = Page::overview;
            }
        }
#if CYVIDEOLAB_DESKTOP_CHAT
        if (request && document_) request->complete(document_->report);
#endif
        if (completed == Job::downloading) cyui::notify(tr("Model verified").c_str(), cyui::Tone::success);
    } catch (const std::exception& error) {
#if CYVIDEOLAB_DESKTOP_CHAT
        if (request) request->fail("AnalysisError", error.what());
#endif
        problem_ = error.what();
    }
}

void App::open_report(const fs::path& file) {
    if (busy()) {
        cyui::notify(tr("Wait for the current operation to finish or cancel it").c_str(), cyui::Tone::warning);
        return;
    }
    if (player_.file().empty()) {
        problem_ = tr("Open a video before loading a report");
        return;
    }
    start(Job::importing, [report = file, video = player_.file()](std::stop_token stop) {
        WorkResult result;
        result.report = import_report(report, video, stop);
        return result;
    });
}

void App::analyze(bool from_user) {
    if (player_.file().empty() || busy()) return;
    user_analysis_ = from_user;
    start(Job::analyzing, [file = player_.file(), cache = cache_, track = player_.video_index(),
        plugins = plugins_](std::stop_token stop) {
        const auto model_cache = model_cache_with_hub(cache);
        lab::ReportOptions options;
#if CYVIDEOLAB_HAS_FACE_SWAP
        options.face_swap.tracking.stream_index = track;
#endif
#if CYVIDEOLAB_HAS_LIP_SYNC
        options.lip_sync.tracking.stream_index = track;
#endif
#if CYVIDEOLAB_HAS_OPTICAL_FLOW
        options.object_removal.stream_index = track;
#endif
        options.double_compression.stream_index = track;
        auto report = std::make_shared<lab::ForensicReportWithPlugins>(
            lab::build_forensic_report_with_plugins(file, plugins, options, &model_cache, stop));
        auto json = lab::forensic_report_with_plugins_json(*report);
        WorkResult result;
        result.report = ReportDocument{std::move(report), std::move(json)};
        return result;
    });
}

void App::download_model(lab::ModelSpec model) {
    start(Job::downloading, [model = std::move(model)](std::stop_token stop) {
        cymodelhub::Client hub;
        install_model_weight(hub, model, stop);
        return WorkResult{};
    });
}

void App::refresh_model_hub() {
    if (hub_catalog_.running()) return;
    hub_catalog_.start([cache = cache_, models = known_models(), search = std::string(hub_search_.data())]
        (std::stop_token stop, std::atomic<float>&) { return read_model_hub(cache, models, search, stop); });
}

void App::dialog(Dialog action) {
    if (busy() || dialog_open_) return;
    static constexpr SDL_DialogFileFilter videos[]{{"MP4 / MOV / MKV / WebM", "mp4;m4v;mov;mkv;webm"}};
    static constexpr SDL_DialogFileFilter json[]{{"JSON", "json"}};
    static constexpr SDL_DialogFileFilter images[]{{"PNG", "png"}, {"BMP", "bmp"}};
    static constexpr SDL_DialogFileFilter html[]{{"HTML", "html;htm"}};
    auto* request = new DialogRequest{inbox_, action};
    dialog_open_ = true;
    switch (action) {
    case Dialog::video:
        SDL_ShowOpenFileDialog(dialog_callback, request, window_, videos, 1, nullptr, false);
        break;
    case Dialog::import_report:
        SDL_ShowOpenFileDialog(dialog_callback, request, window_, json, 1, nullptr, false);
        break;
    case Dialog::export_report:
        SDL_ShowSaveFileDialog(dialog_callback, request, window_, json, 1, nullptr);
        break;
    case Dialog::export_frame:
    case Dialog::export_view:
        SDL_ShowSaveFileDialog(dialog_callback, request, window_, images, 2, nullptr);
        break;
    case Dialog::export_case:
        SDL_ShowSaveFileDialog(dialog_callback, request, window_, html, 1, nullptr);
        break;
    case Dialog::cache:
    case Dialog::mcp_root:
        SDL_ShowOpenFolderDialog(dialog_callback, request, window_, nullptr, false);
        break;
    }
}

void App::poll_dialog() {
    std::optional<DialogResult> result;
    {
        std::lock_guard lock(inbox_->mutex);
        result.swap(inbox_->result);
    }
    if (!result) return;
    dialog_open_ = false;
    if (!result->error.empty()) {
        problem_ = tr("File dialog failed") + " — " + result->error;
        return;
    }
    if (result->path.empty()) return;
    try {
        switch (result->type) {
        case Dialog::video: open_video(result->path); break;
        case Dialog::import_report: open_report(result->path); break;
        case Dialog::export_report:
            if (document_) {
                export_report(result->path, player_.file(), *document_);
                report_unsaved_ = false;
                cyui::notify(tr("Report saved").c_str(), cyui::Tone::success);
                log(tr("JSON report saved") + ": " + utf8(result->path));
            }
            break;
        case Dialog::export_frame: {
            auto target = result->path;
            if (!target.has_extension()) target += ".png";
            player_.save_frame(target);
            cyui::notify(tr("Frame exported").c_str(), cyui::Tone::success);
            log(tr("Frame exported") + " (" + lab::format_timecode(player_.snapshot().position) + "): " + utf8(target));
            break;
        }
        case Dialog::export_view: {
            auto target = result->path;
            if (!target.has_extension()) target += ".png";
            save_png(frame_lab_.rendered(), target);
            cyui::notify(tr("View exported").c_str(), cyui::Tone::success);
            log(tr("Frame analysis view exported") + ": " + utf8(target));
            break;
        }
        case Dialog::export_case: {
            auto target = result->path;
            if (!target.has_extension()) target += ".html";
            write_expert_report(target);
            break;
        }
        case Dialog::cache:
            cache_ = result->path;
            refresh_model_hub();
            break;
        case Dialog::mcp_root: mcp_root_ = result->path; break;
        }
    } catch (const std::exception& error) {
        problem_ = error.what();
    }
}

void App::set_report(std::optional<ReportDocument> report) {
    document_ = std::move(report);
    report_unsaved_ = false;
    forensic_.set_report(document_ ? document_->report : nullptr);
#if CYVIDEOLAB_DESKTOP_CHAT
    chat_.set_report(document_ ? document_->report : nullptr);
#endif
}

// ---- Navigation helpers ---------------------------------------------------------

void App::go(Page page) {
    page_ = player_.file().empty() && page != Page::models && page != Page::integration ? Page::home : page;
}

void App::review_observation(std::string_view tool, std::size_t observation) {
    go(Page::review);
    forensic_.select_observation(tool, observation, player_);
}

void App::review_time(double presentation_seconds) {
    if (player_.file().empty() || !std::isfinite(presentation_seconds)) return;
    go(Page::review);
    forensic_.clear_selection();
    player_.play(false);
    player_.jump_to_presentation(presentation_seconds);
}

void App::copy_text(const std::string& text, const char* what) {
    if (SDL_SetClipboardText(text.c_str())) cyui::notify((tr(what) + " — " + tr("copied")).c_str(), cyui::Tone::success);
    else problem_ = SDL_GetError();
}

void App::open_help(const char* page) {
    try {
        const auto bin = executable_.parent_path();
        auto manual = bin / "Documentation" / "Documentation.html";
        if (!fs::is_regular_file(manual)) manual = bin / CYVIDEOLAB_DESKTOP_MANUAL_DIR / "Documentation.html";
        if (fs::is_regular_file(manual)) {
            auto url = local_file_url(manual);
            url += cyui::locale() == "fr" ? "#/fr/" : "#/en/";
            if (page) url += page;
            else {
                switch (page_) {
                case Page::models: url += "detectors/models"; break;
                case Page::detectors: url += "detectors/signals"; break;
                case Page::integration: url += "assistant/mcp"; break;
                case Page::case_file: url += "examination/case"; break;
                case Page::frames: url += "examination/frames"; break;
                case Page::audio: url += "examination/audio"; break;
                case Page::metadata:
                case Page::structure:
                case Page::packets:
                case Page::events: url += "examination/inspection"; break;
                case Page::report: url += "reports/json"; break;
                default: url += player_.file().empty() ? "overview" : "reports/timeline"; break;
                }
            }
            if (SDL_OpenURL(url.c_str())) return;
        }
    } catch (const fs::filesystem_error&) {
        // Reported below with the same message.
    }
    problem_ = tr("The user manual could not be opened");
}

void App::set_language(const char* language) {
    cyui::setLocale(language);
    if (!preferences_.empty()) {
        std::ofstream setting(preferences_ / "language.txt");
        setting << language << '\n';
    }
}

void App::shortcuts() {
    const auto& io = ImGui::GetIO();
    if (!dialog_open_ && ImGui::IsKeyPressed(ImGuiKey_F1, false)) open_help();
    if (io.WantTextInput || dialog_open_ || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;
#if CYVIDEOLAB_DESKTOP_CHAT
    if (show_chat_ && chat_.focused()) return;
#endif
    const bool video = !player_.file().empty();
    if (io.KeyCtrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_O, false)) dialog(Dialog::video);
        if (ImGui::IsKeyPressed(ImGuiKey_I, false) && video) dialog(Dialog::import_report);
        if (ImGui::IsKeyPressed(ImGuiKey_S, false) && document_) dialog(Dialog::export_report);
        if (ImGui::IsKeyPressed(ImGuiKey_E, false) && player_.frame_presentation()) dialog(Dialog::export_frame);
        if (ImGui::IsKeyPressed(ImGuiKey_R, false) && video) analyze();
#if CYVIDEOLAB_DESKTOP_CHAT
        if (ImGui::IsKeyPressed(ImGuiKey_L, false)) show_chat_ = !show_chat_;
#endif
        for (int i = 0; i < 9; ++i) {
            if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_1 + i), false)) go(page_entries[static_cast<std::size_t>(i)].page);
        }
        return;
    }
    if (busy() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) cancel_work();
    if (!video) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) player_.play(!player_.snapshot().playing);
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) {
        if (io.KeyShift) player_.seek_relative(-1);
        else player_.step(-1);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) {
        if (io.KeyShift) player_.seek_relative(1);
        else player_.step(1);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Home, false)) player_.seek(0);
    if (ImGui::IsKeyPressed(ImGuiKey_B, false)) add_bookmark();
    if (ImGui::IsKeyPressed(ImGuiKey_N, false)) {
        go(Page::review);
        forensic_.step_observation(1, player_);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_P, false)) {
        go(Page::review);
        forensic_.step_observation(-1, player_);
    }
}

// ---- Shell ------------------------------------------------------------------------

void App::draw() {
    shortcuts();
    menu_bar();
    top_bar();
    status_bar();
    sidebar();
    content();
    shortcuts_modal();
    bookmark_modal();
    about_modal();
}

void App::menu_bar() {
    if (!ImGui::BeginMainMenuBar()) return;
    const bool video = !player_.file().empty();
    const bool idle = !busy() && !dialog_open_;
    if (ImGui::BeginMenu(label("File").c_str())) {
        if (ImGui::MenuItem(label("Open video...").c_str(), "Ctrl+O", false, idle)) dialog(Dialog::video);
        if (ImGui::BeginMenu(label("Recent videos").c_str(), idle && !recent_.empty())) {
            for (std::size_t i = 0; i < recent_.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                const auto name = utf8(recent_[i].filename());
                if (ImGui::MenuItem(name.c_str())) open_video(recent_[i]);
                cyui::tooltip(utf8(recent_[i]).c_str());
                ImGui::PopID();
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem(label("Open report...").c_str(), "Ctrl+I", false, idle && video)) dialog(Dialog::import_report);
        if (ImGui::MenuItem(label("Save report...").c_str(), "Ctrl+S", false, idle && document_)) dialog(Dialog::export_report);
        if (ImGui::MenuItem(label("Export displayed frame...").c_str(), "Ctrl+E", false,
            idle && player_.frame_presentation().has_value())) dialog(Dialog::export_frame);
        if (ImGui::MenuItem(label("Export expert report...").c_str(), nullptr, false, idle && video)) dialog(Dialog::export_case);
        ImGui::Separator();
        if (ImGui::MenuItem(label("Quit").c_str(), "Alt+F4")) {
            if (installer_.window_open()) request_close();
            else quit_ = true;
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(label("Analysis").c_str())) {
        if (ImGui::MenuItem(label(document_ ? "Run the analysis again" : "Run the analysis").c_str(), "Ctrl+R", false,
            !busy() && video)) analyze();
        if (ImGui::MenuItem(label("Cancel").c_str(), "Esc", false, busy())) cancel_work();
        ImGui::Separator();
        if (ImGui::MenuItem(label("Detect temporal events").c_str(), nullptr, false, video && !inspection_.events.running())) {
            inspection_.scan_events(video_stream());
            go(Page::events);
        }
        if (ImGui::MenuItem(label("Analyze GOP structure").c_str(), nullptr, false, video && !inspection_.gops.running())) {
            inspection_.scan_gops(video_stream());
            packet_tab_ = 1;
            go(Page::packets);
        }
        ImGui::Separator();
        if (ImGui::MenuItem(label("Add bookmark").c_str(), "B", false, player_.frame_presentation().has_value())) add_bookmark();
        if (ImGui::MenuItem(label("Next observation").c_str(), "N", false, video && forensic_.observation_count())) {
            go(Page::review);
            forensic_.step_observation(1, player_);
        }
        if (ImGui::MenuItem(label("Previous observation").c_str(), "P", false, video && forensic_.observation_count())) {
            go(Page::review);
            forensic_.step_observation(-1, player_);
        }
        bool alerts_only = forensic_.alerts_only();
        if (ImGui::MenuItem(label("Alerts only").c_str(), nullptr, &alerts_only)) forensic_.set_alerts_only(alerts_only);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(label("View").c_str())) {
        for (std::size_t i = 0; i < page_entries.size(); ++i) {
            const auto& entry = page_entries[i];
            char shortcut[16]{};
            if (i < 9) std::snprintf(shortcut, sizeof(shortcut), "Ctrl+%zu", i + 1);
            const bool available = video || entry.page == Page::models || entry.page == Page::integration;
            if (ImGui::MenuItem(label(entry.name).c_str(), i < 9 ? shortcut : nullptr, page_ == entry.page, available)) go(entry.page);
        }
#if CYVIDEOLAB_DESKTOP_CHAT
        ImGui::Separator();
        ImGui::MenuItem(label("AI assistant").c_str(), "Ctrl+L", &show_chat_);
#endif
        ImGui::Separator();
        if (ImGui::BeginMenu(label("Language").c_str())) {
            if (ImGui::MenuItem("English", nullptr, cyui::locale() != "fr")) set_language("en");
            if (ImGui::MenuItem("Français", nullptr, cyui::locale() == "fr")) set_language("fr");
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(label("Help").c_str())) {
        if (ImGui::MenuItem(label("User manual").c_str(), "F1")) open_help();
        if (ImGui::MenuItem(label("Reading the detectors").c_str())) open_help("detectors");
        if (ImGui::MenuItem(label("Keyboard shortcuts").c_str())) show_shortcuts_ = true;
#if defined(_WIN32) || defined(__linux__)
        if (ImGui::MenuItem(label("Check for updates...").c_str(), nullptr, false, !installer_.busy())) {
            if (installer_.managed()) {
                installer_auto_done_ = true;
                installer_.run(Installer::Action::manual_check);
            } else {
                cyui::notify(tr("Install or repair CyVideoLab with its CyInstaller setup to receive updates.").c_str(),
                    cyui::Tone::neutral);
            }
        }
#endif
        ImGui::Separator();
        if (ImGui::MenuItem(label("About CyVideoLab").c_str())) show_about_ = true;
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void App::top_bar() {
    if (cyui::beginTopBar("##top")) {
        const bool video = !player_.file().empty();
        if (video) {
            const auto name = utf8(player_.file().filename());
            {
                cyui::ScopedFont bold(cyui::boldFont());
                ImGui::TextUnformatted(name.c_str());
            }
            cyui::tooltip(utf8(player_.file()).c_str());
            if (const auto* media = player_.media_info()) {
                ImGui::SameLine(0, cyui::dp(10));
                const auto video_info = std::ranges::find(media->streams, player_.video_index(), &lab::StreamInfo::index);
                if (video_info != media->streams.end()) {
                    cyui::textDim("%s · %s · %d × %d · %s", media->format.c_str(), video_info->codec.c_str(),
                        video_info->width, video_info->height, lab::format_timecode(player_.snapshot().duration).c_str());
                } else {
                    cyui::textDim("%s", media->format.c_str());
                }
            }
            if (document_) {
                ImGui::SameLine(0, cyui::dp(12));
                const auto alerts = forensic_.alert_count();
                const auto text = std::to_string(alerts) + " " + tr(alerts == 1 ? "alert" : "alerts");
                cyui::badge(text.c_str(), alerts ? cyui::Tone::warning : cyui::Tone::success);
            } else if (!busy()) {
                ImGui::SameLine(0, cyui::dp(12));
                cyui::badge(tr("Not analyzed").c_str(), cyui::Tone::neutral);
            }
        } else {
            cyui::textDim("%s", tr("No video open").c_str());
        }

        const auto open_text = label("Open");
        const auto analyze_text = label(document_ ? "Analyze again" : "Analyze");
        const auto save_text = label("Save report");
        const auto cancel_text = label("Cancel");
        // The action group is right-aligned using its width measured on the previous frame.
        ImGui::SameLine();
        cyui::alignRight(top_actions_width_);
        ImGui::BeginGroup();
        if (busy()) {
            const char* status = job_ == Job::opening ? "Opening video" : job_ == Job::importing ? "Checking report SHA-256" :
                job_ == Job::analyzing ? "Analyzing video" : "Downloading or verifying models";
            cyui::spinner("job-spinner", 6);
            ImGui::SameLine();
            const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - job_started_).count();
            cyui::progressBar(-1, {cyui::dp(150), 0}, tr(status).c_str());
            ImGui::SameLine();
            cyui::textMono("%s", lab::format_timecode(elapsed, false).c_str());
            ImGui::SameLine();
            if (cyui::button(cancel_text.c_str())) cancel_work();
            cyui::tooltip(tr("Cancel the operation (Esc)").c_str());
        } else {
            {
                cyui::ScopedDisabled disabled(dialog_open_);
                if (cyui::iconTextButton(cyui::icon::openFile, open_text.c_str())) dialog(Dialog::video);
                cyui::tooltip(tr("Open a video (Ctrl+O)").c_str());
            }
            ImGui::SameLine();
            {
                cyui::ScopedDisabled disabled(!video || dialog_open_);
                if (cyui::iconTextButton(cyui::icon::play, analyze_text.c_str(), cyui::Variant::primary)) analyze();
                cyui::tooltip(tr("Run every detector on the open video (Ctrl+R)").c_str());
            }
            ImGui::SameLine();
            {
                cyui::ScopedDisabled disabled(!video || dialog_open_);
                if (cyui::iconButton(cyui::icon::importFile, tr("Open a saved JSON report (Ctrl+I)").c_str()))
                    dialog(Dialog::import_report);
            }
            ImGui::SameLine();
            {
                cyui::ScopedDisabled disabled(!document_ || dialog_open_);
                if (cyui::iconTextButton(cyui::icon::save, save_text.c_str())) dialog(Dialog::export_report);
                cyui::tooltip(tr("Save the JSON report (Ctrl+S)").c_str());
            }
            ImGui::SameLine();
            {
                cyui::ScopedDisabled disabled(!player_.frame_presentation() || dialog_open_);
                if (cyui::iconButton(cyui::icon::camera, tr("Export the displayed frame (Ctrl+E)").c_str()))
                    dialog(Dialog::export_frame);
            }
            ImGui::SameLine();
            {
                cyui::ScopedDisabled disabled(!player_.frame_presentation());
                if (cyui::iconButton(cyui::icon::flag, tr("Bookmark this frame (B)").c_str())) add_bookmark();
            }
        }
#if CYVIDEOLAB_DESKTOP_CHAT
        ImGui::SameLine();
        cyui::toolbarSeparator();
        ImGui::SameLine();
        if (cyui::iconButton(cyui::icon::people, tr("AI assistant (Ctrl+L)").c_str(), show_chat_)) show_chat_ = !show_chat_;
#endif
        ImGui::SameLine();
        if (cyui::iconButton(cyui::icon::help, tr("User manual (F1)").c_str())) open_help();
        ImGui::EndGroup();
        top_actions_width_ = ImGui::GetItemRectSize().x + cyui::dp(2);
    }
    cyui::endTopBar();
}

void App::status_bar() {
    if (cyui::beginStatusBar("##status")) {
        const auto info = player_.snapshot();
        if (!info.error.empty()) {
            cyui::statusText(cyui::Tone::error, "%s", info.error.c_str());
        } else if (!player_.audio_error().empty()) {
            cyui::statusText(cyui::Tone::warning, "%s", player_.audio_error().c_str());
        } else if (player_.file().empty()) {
            cyui::statusText(cyui::Tone::neutral, "%s", tr("Open a video or drop a file in the window to start").c_str());
        } else {
            cyui::statusText(cyui::Tone::neutral, "%s / %s", lab::format_timecode(info.position).c_str(),
                lab::format_timecode(info.duration).c_str());
            if (const auto type = player_.frame_type()) {
                ImGui::SameLine(0, cyui::dp(14));
                cyui::statusText(cyui::Tone::neutral, "%s %c%s", tr("Frame").c_str(), type,
                    player_.frame_key() ? (" · " + tr("key")).c_str() : "");
            }
            ImGui::SameLine(0, cyui::dp(14));
            const auto& hash = inspection_.hash.result();
            const std::string sha = document_ ? document_->report->base.sha256 : hash ? hash->sha256 : std::string{};
            if (!sha.empty()) {
                cyui::statusText(cyui::Tone::neutral, "SHA-256 %s…", sha.substr(0, 16).c_str());
                cyui::tooltip(sha.c_str());
            } else if (inspection_.hash.running()) {
                cyui::statusText(cyui::Tone::neutral, "%s", tr("Computing SHA-256").c_str());
            }
            const auto task = [&](const char* name, float progress) {
                ImGui::SameLine(0, cyui::dp(14));
                if (progress >= 0) cyui::statusText(cyui::Tone::info, "%s %.0f %%", tr(name).c_str(), progress * 100);
                else cyui::statusText(cyui::Tone::info, "%s…", tr(name).c_str());
            };
            if (inspection_.packets.running()) task("Reading packets", inspection_.packets.progress());
            if (inspection_.container.running()) task("Reading container", -1);
            if (inspection_.gops.running()) task("Decoding GOP", inspection_.gops.progress());
            if (inspection_.events.running()) task("Detecting events", inspection_.events.progress());
        }
        ImGui::SameLine();
        const auto locale = cyui::locale() == "fr" ? "FR" : "EN";
        cyui::alignRight(ImGui::CalcTextSize(locale).x + cyui::dp(4));
        if (cyui::linkText(locale)) set_language(cyui::locale() == "fr" ? "en" : "fr");
        cyui::tooltip(tr("Switch language").c_str());
    }
    cyui::endStatusBar();
}

void App::sidebar() {
    if (cyui::beginSidebar("##nav", 212)) {
        cyui::sidebarHeader("CYVIDEOLAB", CYVIDEOLAB_VERSION);
        const bool video = !player_.file().empty();
        const auto item = [&](const PageEntry& entry, const std::string& badge = {}) {
            const cyui::ScopedDisabled disabled(!video && entry.page != Page::models && entry.page != Page::integration);
            if (cyui::sidebarItem(entry.icon, tr(entry.name).c_str(), page_ == entry.page, badge.empty() ? nullptr : badge.c_str()))
                go(entry.page);
        };
        cyui::sidebarGroup(tr("CASE").c_str());
        if (cyui::sidebarItem(cyui::icon::home, tr(video ? "Overview" : "Start page").c_str(), page_ == Page::overview || page_ == Page::home))
            go(Page::overview);
        item(entry_for(Page::review), document_ && forensic_.alert_count() ? std::to_string(forensic_.alert_count()) : std::string{});
        item(entry_for(Page::detectors));
        item(entry_for(Page::case_file), case_.data.bookmarks.empty() ? std::string{} : std::to_string(case_.data.bookmarks.size()));
        cyui::sidebarGroup(tr("EXAMINATION").c_str());
        item(entry_for(Page::frames));
        item(entry_for(Page::audio));
        item(entry_for(Page::events), inspection_.events.result() ? std::to_string(inspection_.events.result()->events.size()) : std::string{});
        cyui::sidebarGroup(tr("INSPECTION").c_str());
        item(entry_for(Page::metadata));
        item(entry_for(Page::structure));
        item(entry_for(Page::packets));
        {
            const cyui::ScopedDisabled disabled(!document_);
            const auto& report = entry_for(Page::report);
            if (cyui::sidebarItem(report.icon, tr(report.name).c_str(), page_ == Page::report)) go(Page::report);
        }
        cyui::sidebarGroup(tr("TOOLS").c_str());
#if CYVIDEOLAB_DESKTOP_CHAT
        if (cyui::sidebarItem(cyui::icon::people, tr("AI assistant").c_str(), show_chat_)) show_chat_ = !show_chat_;
#endif
        item(entry_for(Page::models));
#if CYVIDEOLAB_DESKTOP_MCP
        item(entry_for(Page::integration));
#endif
    }
    cyui::endSidebar();
}

void App::content() {
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    const auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin("CyVideoLab###workspace", nullptr, flags);
    if (!problem_.empty()) {
        cyui::callout(cyui::Tone::error, problem_.c_str());
        if (cyui::ghostButton(label("Dismiss").c_str())) problem_.clear();
        cyui::space(2);
    }
    const auto area = ImGui::GetContentRegionAvail();
    float page_width = area.x;
#if CYVIDEOLAB_DESKTOP_CHAT
    const float chat_width = show_chat_ ? std::clamp(area.x * .32f, cyui::dp(320), cyui::dp(500)) : 0.0f;
    const float gap = cyui::dp(8);
    if (show_chat_) page_width = std::max(cyui::dp(200), area.x - chat_width - gap);
#endif
    if (player_.file().empty() && page_ != Page::models && page_ != Page::integration) page_ = Page::home;
    const ImVec2 page_size{page_width, area.y};
    if (page_ == Page::review) {
        page_review(page_size);
    } else {
        if (ImGui::BeginChild("page", page_size, ImGuiChildFlags_None)) {
            switch (page_) {
            case Page::home: page_home(); break;
            case Page::overview: page_overview(); break;
            case Page::detectors: page_detectors(); break;
            case Page::metadata: page_metadata(); break;
            case Page::structure: page_structure(); break;
            case Page::packets: page_packets(); break;
            case Page::events: page_events(); break;
            case Page::report: page_report(); break;
            case Page::models: page_models(); break;
            case Page::integration: page_integration(); break;
            case Page::case_file: page_case(); break;
            case Page::frames: page_frames(); break;
            case Page::audio: page_audio(); break;
            case Page::review: break;
            }
        }
        ImGui::EndChild();
    }
#if CYVIDEOLAB_DESKTOP_CHAT
    if (show_chat_) {
        ImGui::SameLine(0, gap);
        chat_.draw(chat_width, area.y);
    }
#endif
    ImGui::End();
}

void App::shortcuts_modal() {
    if (!cyui::beginModal((tr("Keyboard shortcuts") + "###shortcuts").c_str(), &show_shortcuts_, 520)) return;
    constexpr std::array<std::pair<const char*, const char*>, 18> rows{{
        {"Ctrl+O", "Open a video"}, {"Ctrl+I", "Open a saved JSON report"}, {"Ctrl+S", "Save the JSON report"},
        {"Ctrl+E", "Export the displayed frame"}, {"Ctrl+R", "Run the analysis"}, {"Esc", "Cancel the operation"},
        {"Space", "Play or pause"}, {"Left / Right", "Previous or next frame"}, {"Shift+Left / Right", "One second back or forward"},
        {"Home", "Back to start"}, {"N / P", "Next or previous observation"}, {"B", "Add bookmark"}, {"Ctrl+1 … 9", "Switch page"},
        {"Ctrl+L", "Show or hide the AI assistant"}, {"F1", "User manual"},
        {"Wheel (timeline)", "Zoom the timeline"}, {"Middle drag (timeline)", "Pan the timeline"},
        {"Ctrl+F", "Filter the current list"}}};
    if (ImGui::BeginTable("shortcut-table", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("keys", ImGuiTableColumnFlags_WidthFixed, cyui::dp(170));
        ImGui::TableSetupColumn("action", ImGuiTableColumnFlags_WidthStretch);
        for (const auto& [keys, action] : rows) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            cyui::kbd(tr(keys).c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(tr(action).c_str());
        }
        ImGui::EndTable();
    }
    cyui::space(6);
    if (cyui::modalButtons("Close", nullptr) != 0) show_shortcuts_ = false;
    cyui::endModal();
}

void App::about_modal() {
    if (!cyui::beginModal((tr("About CyVideoLab") + "###about").c_str(), &show_about_, 520)) return;
    cyui::heading("CyVideoLab " CYVIDEOLAB_VERSION, 2);
    ImGui::PushTextWrapPos(0);
    cyui::textDim("%s", tr("Forensic video analysis: container inspection, packet and GOP structure, temporal events "
        "and detectors for face-swap, lip-sync, object removal and H.264 recompression.").c_str());
    ImGui::PopTextWrapPos();
    cyui::space(4);
    if (cyui::beginProperties("about-properties", 150)) {
        cyui::property(tr("Licence").c_str());
        ImGui::TextUnformatted("MIT");
        if (const auto* media = player_.media_info(); media && !media->backend_version.empty()) {
            cyui::property(tr("Decoder").c_str());
            cyui::textMono("%s", media->backend_version.c_str());
        }
        cyui::property(tr("Plugins").c_str());
        ImGui::Text("%zu", plugins_.size());
        cyui::endProperties();
    }
    cyui::space(4);
    cyui::callout(cyui::Tone::info, tr("Results are indications to examine in context. They never prove a manipulation on their own.").c_str());
    cyui::space(6);
    if (cyui::modalButtons("Close", nullptr) != 0) show_about_ = false;
    cyui::endModal();
}

} // namespace desktop
