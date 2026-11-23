#pragma once

#include "inspection.hpp"
#include "player.hpp"
#include "report_view.hpp"
#if CYVIDEOLAB_DESKTOP_CHAT
#include "assistant_chat.hpp"
#endif

#include <cyui/Core.h>
#include <cyui/modules/Plots.h>

#include <array>
#include <chrono>
#include <memory>
#include <set>

namespace desktop {

namespace lab = cyvideolab;
namespace view = cyvideolab::ui;

std::string tr(const char* text);
std::string label(const char* text);
void register_locale();
std::string local_file_url(const std::filesystem::path& file);
std::string format_bytes(std::uint64_t bytes);
std::string format_seconds(double seconds);

enum class Dialog { video, import_report, export_report, cache, certificates, mcp_root, export_frame };
struct DialogResult { Dialog type; std::filesystem::path path; std::string error; };
struct DialogInbox {
    std::mutex mutex;
    std::optional<DialogResult> result;
};

enum class Job { none, opening, importing, analyzing, downloading };

enum class Page { home, overview, review, detectors, metadata, structure, packets, events, report, models, integration };

struct WorkResult {
    std::filesystem::path video;
    std::optional<lab::MediaInfo> media;
    std::optional<ReportDocument> report;
    std::string error;
    bool cancelled{};
};

// A detector or plugin result, or an entry for a detector absent from the report.
struct DetectorView {
    std::string id, title;
    std::optional<lab::AnalysisStatus> status;
    std::string_view detail, method, method_version;
    std::span<const lab::ModelSpec> models;
    std::span<const std::string> limitations;
    std::span<const lab::ReportMetric> settings, summary;
    std::span<const lab::ReportObservation> observations;
    const lab::PluginInfo* plugin{};
    std::size_t alerts{};
    int colour{};
};

class App {
public:
    App(SDL_Window* window, SDL_Renderer* renderer, bool audio, std::filesystem::path preferences,
        std::filesystem::path cache, std::filesystem::path certificates, std::filesystem::path executable,
        std::vector<std::filesystem::path> plugin_paths);
    ~App();

    void open_video(const std::filesystem::path& file, std::filesystem::path report = {});
    void dropped(const std::filesystem::path& file);
    void set_initial_seek(double seconds) { initial_seek_ = seconds; }
    void show_all_observations() { forensic_.set_alerts_only(false); }
    // Page shown once the startup video is open: overview, review, detectors, metadata, structure,
    // packets, events, report, models or integration. Returns false for an unknown name.
    bool set_initial_page(std::string_view name, bool detect_events);
    [[nodiscard]] bool ready() const;
    [[nodiscard]] bool failed() const;
    void tick(double delta);
    void draw();
    [[nodiscard]] bool quit_requested() const noexcept { return quit_; }

#if CYVIDEOLAB_DESKTOP_TESTS
    void exercise_timeline(std::string tool);
    [[nodiscard]] std::optional<ImVec2> test_target() const;
    [[nodiscard]] bool test_seek_complete() const;
#if CYVIDEOLAB_DESKTOP_CHAT
    void exercise_chat(std::string url, std::string follow_up);
    [[nodiscard]] bool chat_exercise_finished() const;
    [[nodiscard]] bool chat_exercise_failed() const;
    void save_chat_exercise(const std::filesystem::path& output) const;
#endif
#endif

private:
    // ---- Work and dialogs (app.cpp) ----
    [[nodiscard]] bool busy() const noexcept { return job_ != Job::none; }
    template<class Action> void start(Job job, Action action);
    void poll_work();
    void open_report(const std::filesystem::path& file);
    void analyze(bool from_user = true);
    void cancel_work();
#if CYVIDEOLAB_HAS_HTTPS
    void download_model(lab::ModelSpec model);
#endif
    void dialog(Dialog action);
    void poll_dialog();
    void set_report(std::optional<ReportDocument> report);
    void shortcuts();
    void open_help(const char* page = nullptr);
    void set_language(const char* language);
    void remember_recent(const std::filesystem::path& file);
    void load_preferences();
    void go(Page page);
    void review_observation(std::string_view tool, std::size_t observation);
    void review_time(double presentation_seconds);
    void copy_text(const std::string& text, const char* what);

    // ---- Shell (app.cpp) ----
    void menu_bar();
    void top_bar();
    void status_bar();
    void sidebar();
    void content();
    void shortcuts_modal();
    void about_modal();

    // ---- Pages (pages.cpp) ----
    void page_home();
    void page_overview();
    void page_review(ImVec2 size);
    void page_detectors();
    void page_metadata();
    void page_structure();
    void page_packets();
    void page_events();
    void page_report();
    void page_models();
    void page_integration();
    void no_video_state();
    void no_report_state();
    [[nodiscard]] std::vector<DetectorView> detectors() const;
    [[nodiscard]] std::vector<lab::ModelSpec> known_models() const;
    [[nodiscard]] bool model_present(const lab::ModelSpec& model) const;
    [[nodiscard]] int video_stream() const;

    SDL_Window* window_;
    Player player_;
    std::filesystem::path preferences_, cache_, certificates_, executable_, mcp_root_;
    std::vector<std::filesystem::path> plugin_paths_;
    std::vector<lab::AnalysisPlugin> plugins_;
    std::vector<std::filesystem::path> recent_;
    std::shared_ptr<DialogInbox> inbox_{std::make_shared<DialogInbox>()};
    bool dialog_open_{};
    Job job_{Job::none};
    std::chrono::steady_clock::time_point job_started_{};
    std::mutex work_mutex_;
    std::optional<WorkResult> work_result_;
    std::jthread worker_;
    bool user_analysis_{};
    std::filesystem::path pending_report_;
    std::string problem_;
    std::optional<ReportDocument> document_;
    view::ForensicView forensic_;
    Inspection inspection_;
    Page page_{Page::home};
    bool show_shortcuts_{}, show_about_{}, quit_{};
    float top_actions_width_{};
    double initial_seek_{};
    std::optional<Page> initial_page_;
    bool initial_events_{};
#if CYVIDEOLAB_DESKTOP_CHAT
    AssistantChat chat_;
    std::shared_ptr<ChatAnalysisRequest> chat_request_;
    bool show_chat_{};
#endif

    // Page state.
    std::string selected_detector_;
    cyui::TextFilter metadata_filter_, structure_filter_;
    std::set<std::size_t> collapsed_elements_;
    std::optional<std::size_t> selected_element_, selected_packet_, selected_event_;
    int packet_stream_{-1};
    int packet_tab_{};
    bool packet_key_only_{};
    std::uint64_t plot_revision_{~0ULL};
    int plot_stream_{-2};
    std::vector<cyui::Point> size_points_, key_points_, bitrate_points_;
    cyui::PlotState size_plot_, bitrate_plot_;
    bool size_plot_fit_{true}, bitrate_plot_fit_{true};
    std::array<bool, 4> event_kinds_{true, true, true, true};
};

} // namespace desktop
