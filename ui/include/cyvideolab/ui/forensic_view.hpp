#pragma once

#include <cyui/modules/Media.h>
#include <cyvideolab/plugin.hpp>

#include <string>
#include <string_view>

namespace cyvideolab::ui {

// All calls are on the current ImGui context thread. The host owns media I/O and textures.
class Playback : public cyui::MediaBackend {
public:
    virtual void step(int direction) = 0;
    [[nodiscard]] virtual double origin() const noexcept { return 0; }
    [[nodiscard]] virtual std::optional<double> frame_presentation() const noexcept { return {}; }
    [[nodiscard]] virtual const MediaInfo* media_info() const noexcept { return nullptr; }
    [[nodiscard]] virtual int video_index() const noexcept { return -1; }
    [[nodiscard]] virtual bool has_audio() const noexcept { return true; }
    // Short description of the displayed frame (picture type, key frame...), shown under the video.
    [[nodiscard]] virtual std::string frame_details() const { return {}; }
    virtual bool select_video(int) { return false; }
    virtual void jump_to_presentation(double seconds) { seek(seconds - origin()); }
    virtual void show_frame_before(double seconds) { jump_to_presentation(seconds - 1e-7); }
};

struct EvidenceSelection {
    std::string_view tool_id;
    std::size_t observation_index{};
    std::optional<std::size_t> evidence_index;
    std::optional<double> presentation_seconds;
};

// Register the module's English/French labels once during host initialization.
void register_translations();

// Shared presentation helpers, translated in the current locale.
[[nodiscard]] std::string status_caption(std::optional<AnalysisStatus> status);
[[nodiscard]] std::string status_explanation(std::optional<AnalysisStatus> status);
[[nodiscard]] cyui::Tone status_tone(std::optional<AnalysisStatus> status);
[[nodiscard]] std::string metric_name(std::string_view name);
[[nodiscard]] std::string metric_value(const ReportMetric& metric);
[[nodiscard]] std::string observation_kind(std::string_view kind);
// Built-in detector names and explanations; plugins return their ID and an empty description.
[[nodiscard]] std::string detector_title(std::string_view tool_id);
[[nodiscard]] std::string detector_description(std::string_view tool_id);
// Translates the fixed English texts the built-in detectors write in reports.
[[nodiscard]] std::string report_text(std::string_view text);

// One view per media panel. Use one playback adapter for all of its widgets.
class ForensicView {
public:
    ForensicView();
    ~ForensicView();
    ForensicView(const ForensicView&) = delete;
    ForensicView& operator=(const ForensicView&) = delete;

    // The host associates the report with the media. Pass an empty pointer to clear it.
    void set_report(std::shared_ptr<const ForensicReportWithPlugins> report);
    void set_alerts_only(bool value) noexcept;
    [[nodiscard]] bool alerts_only() const noexcept;
    // Limits the observation list and timeline to one detector or plugin ID; empty shows all.
    void set_tool_filter(std::string_view tool_id);
    [[nodiscard]] std::string_view tool_filter() const noexcept;
    [[nodiscard]] std::size_t alert_count() const noexcept;
    [[nodiscard]] std::size_t observation_count() const noexcept;

    // Borrowed tool ID remains valid until the next set_report() or destruction.
    [[nodiscard]] std::optional<EvidenceSelection> selection() const noexcept;
    [[nodiscard]] std::string_view error() const noexcept;
    // Selects an observation and moves the playback to it. False when it is absent.
    bool select_observation(std::string_view tool_id, std::size_t observation_index, Playback& playback);
    // Selects the next (direction > 0) or previous listed observation. False at either end.
    bool step_observation(int direction, Playback& playback);
    void clear_selection() noexcept;
    // Host bookmarks drawn on the scrub bar, in presentation seconds.
    void set_bookmarks(std::vector<double> presentation_seconds);

    // Draw inside an active ImGui window. Zero size fills the available area,
    // except for the separate timeline's height, which follows its tracks.
    void draw(const char* id, Playback& playback, ImVec2 size = {});
    void draw_player(const char* id, Playback& playback, ImVec2 size = {});
    void draw_timeline(const char* id, Playback& playback, ImVec2 size = {});
    void draw_observations(const char* id, Playback& playback, ImVec2 size = {});
    // Preferred height of draw_timeline for the current report.
    [[nodiscard]] float timeline_height() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    friend struct ForensicViewProbe;
};

} // namespace cyvideolab::ui
