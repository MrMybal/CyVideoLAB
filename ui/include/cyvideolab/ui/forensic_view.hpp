#pragma once

#include <cyui/modules/Media.h>
#include <cyvideolab/plugin.hpp>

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

    // Borrowed tool ID remains valid until the next set_report() or destruction.
    [[nodiscard]] std::optional<EvidenceSelection> selection() const noexcept;
    [[nodiscard]] std::string_view error() const noexcept;

    // Draw inside an active ImGui window. Zero size fills the available area,
    // except for the separate timeline's height, which follows its tracks.
    void draw(const char* id, Playback& playback, ImVec2 size = {});
    void draw_player(const char* id, Playback& playback, ImVec2 size = {});
    void draw_timeline(const char* id, Playback& playback, ImVec2 size = {});
    void draw_observations(const char* id, Playback& playback, ImVec2 size = {});

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    friend struct ForensicViewProbe;
};

} // namespace cyvideolab::ui
