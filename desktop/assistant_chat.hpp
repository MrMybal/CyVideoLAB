#pragma once

#include "report_view.hpp"

#include <cymcp/chat_ui.hpp>

namespace desktop {

struct ChatAnalysisRequest {
    cymcp::Cancellation cancellation;
    std::promise<std::shared_ptr<const cyvideolab::ForensicReportWithPlugins>> result;

    [[nodiscard]] bool cancelled() const noexcept;
    void complete(std::shared_ptr<const cyvideolab::ForensicReportWithPlugins> report);
    void fail(const char* code, const std::string& message);
};

class AssistantChat {
public:
    AssistantChat();
    ~AssistantChat();
    AssistantChat(const AssistantChat&) = delete;
    AssistantChat& operator=(const AssistantChat&) = delete;

    void open_video(const std::filesystem::path& file, const cyvideolab::MediaInfo& media);
    void set_report(std::shared_ptr<const cyvideolab::ForensicReportWithPlugins> report);
    [[nodiscard]] std::shared_ptr<ChatAnalysisRequest> take_analysis();
    void poll();
    void draw(float width, float height);
    [[nodiscard]] bool focused() const noexcept;

#if CYVIDEOLAB_DESKTOP_TESTS
    void exercise(std::string url, std::string follow_up);
    [[nodiscard]] bool exercise_finished() const;
    [[nodiscard]] bool exercise_failed() const;
    void save_exercise(const std::filesystem::path& output) const;
#endif

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace desktop
