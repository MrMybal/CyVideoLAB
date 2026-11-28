#pragma once

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

struct SDL_Process;

namespace desktop {

struct InstallerLocation {
    std::filesystem::path engine, config, cases, models;
    bool valid{}, confirm_startup{};
};

InstallerLocation installer_location(const std::filesystem::path& executable);

class Installer {
public:
    enum class Action { startup, confirm, automatic_check, manual_check };
    struct Result {
        Action action;
        int code = -1;
        std::string status, version, error;
        bool offline{};
    };

    explicit Installer(InstallerLocation location);
    ~Installer();

    [[nodiscard]] bool managed() const noexcept { return location_.valid; }
    [[nodiscard]] bool needs_confirmation() const noexcept { return location_.confirm_startup; }
    [[nodiscard]] bool busy() const noexcept { return worker_.joinable() || window_open(); }
    [[nodiscard]] bool window_open() const noexcept;
    void run(Action action);
    std::optional<Result> poll();
    bool show_window(bool rollback, const std::string& language);

private:
    InstallerLocation location_;
#if defined(_WIN32)
    void* window_job_{};
#elif defined(__linux__)
    SDL_Process* window_process_{};
#endif
    std::mutex result_mutex_;
    std::optional<Result> result_;
    std::jthread worker_;
};

} // namespace desktop
