#include "installer.hpp"
#include "report_view.hpp"

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

namespace desktop {
namespace {

namespace fs = std::filesystem;
using Json = nlohmann::json;
using namespace std::chrono_literals;

#if defined(_WIN32) || defined(__linux__)
#if defined(_WIN32)
constexpr auto engine_cli = "cyinstall.exe";
constexpr auto engine_ui = "cyinstall-ui.exe";
#else
constexpr auto engine_cli = "cyinstall";
constexpr auto engine_ui = "cyinstall-ui";
#endif

Json read_json(const fs::path& file) {
    std::ifstream input(file, std::ios::binary);
    return input ? Json::parse(input, nullptr, false) : Json{};
}

fs::path portable_data_path(const fs::path& root, const std::string& value) {
    const auto path = path_from_utf8(value);
    if (path.empty() || path.is_absolute()) return {};
    const auto destination = fs::weakly_canonical(root / path);
    const auto relative = destination.lexically_relative(fs::weakly_canonical(root));
    if (relative.empty() || relative == "." || *relative.begin() == "..") return {};
    return destination;
}
#endif

SDL_Process* launch_process(const fs::path& executable, const std::vector<std::string>& arguments, bool capture) {
    const auto program = utf8(executable);
    const auto cwd = utf8(executable.parent_path());
    std::vector<const char*> args{program.c_str()};
    for (const auto& argument : arguments) args.push_back(argument.c_str());
    args.push_back(nullptr);
    const auto props = SDL_CreateProperties();
    if (!props) return nullptr;
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args.data());
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, cwd.c_str());
    if (capture) {
#ifdef _WIN32
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
#endif
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    }
    auto* process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    return process;
}

Installer::Result command(const fs::path& cli, Installer::Action action, std::stop_token stop) {
    using Action = Installer::Action;
    Installer::Result result{action};
    std::vector<std::string> args{"--json"};
    switch (action) {
    case Action::startup: args.emplace_back("startup"); break;
    case Action::confirm: args.emplace_back("confirm"); break;
    case Action::automatic_check: args.insert(args.end(), {"check", "--auto"}); break;
    case Action::manual_check: args.emplace_back("check"); break;
    }
    const std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process(
        launch_process(cli, args, true), SDL_DestroyProcess);
    if (!process) {
        result.error = SDL_GetError();
        return result;
    }
    auto* output = SDL_GetProcessOutput(process.get());
    std::string lines;
    const auto drain = [&] {
        std::array<char, 4096> buffer;
        while (const auto size = SDL_ReadIO(output, buffer.data(), buffer.size())) {
            lines.append(buffer.data(), size);
            if (lines.size() > 4 * 1024 * 1024) lines.erase(0, 1024 * 1024);
        }
    };
    const auto deadline = std::chrono::steady_clock::now() + 90s;
    for (;;) {
        if (output) drain();
        if (SDL_WaitProcess(process.get(), false, nullptr)) break;
        if (stop.stop_requested() || std::chrono::steady_clock::now() >= deadline) {
            SDL_KillProcess(process.get(), true);
            result.error = "CyInstaller timed out";
            return result;
        }
        std::this_thread::sleep_for(20ms);
    }
    if (output) drain();

    Json final;
    std::istringstream stream(std::move(lines));
    for (std::string line; std::getline(stream, line);) {
        auto event = Json::parse(line, nullptr, false);
        if (event.is_object() && event.value("type", std::string{}) == "result") final = std::move(event);
    }
    if (!final.is_object() || !final.contains("code") || !final["code"].is_number_integer()) {
        result.error = "CyInstaller returned no result code";
        return result;
    }
    // SDL hides the console in background mode. CyInstaller includes its exit code in the JSON event.
    result.code = final["code"].get<int>();
    result.status = final.value("status", "");
    result.version = final.value("latest_version", "");
    result.offline = final.value("offline", false);
    if (result.code != 0 && result.code != 100 && result.code != 102 && result.code != 103)
        result.error = final.value("message", "CyInstaller failed") + std::string(" (code ") + std::to_string(result.code) + ")";
    return result;
}

} // namespace

InstallerLocation installer_location(const fs::path& executable) {
    InstallerLocation location;
#if defined(_WIN32) || defined(__linux__)
    if (!executable.is_absolute()) return location;
    const auto root = (executable.parent_path() / CYVIDEOLAB_DESKTOP_ROOT_DIR).lexically_normal();
    location.engine = root / "_cyinstall";
    std::error_code error;
    if (!fs::is_regular_file(location.engine / engine_cli, error) ||
        !fs::is_regular_file(location.engine / engine_ui, error)) return location;
    try {
        const auto record = read_json(location.engine / "app-install.json");
        if (!record.is_object() || record.value("schema_version", 0) != 1 ||
            record.value("app_id", "") != std::string_view("mrmybal.cyvideolab")) return location;
        const bool portable = record.value("portable", false);
        if (portable) {
            const auto marker = read_json(location.engine / "portable.json");
            if (!marker.is_object() || marker.value("portable_format", 0) != 1 ||
                marker.value("app_id", "") != std::string_view("mrmybal.cyvideolab") ||
                record.value("install_dir", "") != ".") return location;
        } else if (!fs::equivalent(path_from_utf8(record.value("install_dir", "")), root, error)) return location;
        const auto manifest = read_json(location.engine / "cyinstaller.json");
        if (!manifest.is_object() || manifest.at("app").value("id", "") != std::string_view("mrmybal.cyvideolab"))
            return location;
        const auto& paths = record.at("paths");
        fs::path debian_profile;
#if defined(__linux__)
        if (!portable && record.value("package", Json::object()).value("type", "") == "deb") {
            if (record.value("scope", "") != "machine" ||
                record.at("package").value("name", "") != "cyvideolab") return location;
            const auto* xdg = std::getenv("XDG_CONFIG_HOME");
            const auto* home = std::getenv("HOME");
            if (xdg && fs::path(xdg).is_absolute()) debian_profile = path_from_utf8(xdg);
            else if (home && fs::path(home).is_absolute()) debian_profile = path_from_utf8(home) / ".config";
            else return location;
            // Debian receipts describe package ownership, not the current user's storage.
            debian_profile /= "CyberAlien/CyVideoLab";
        }
#endif
        const auto resolve_path = [&](const char* key) {
            if (!debian_profile.empty()) {
                if (std::string_view(key) == "data") return debian_profile / "cases";
                if (std::string_view(key) == "cache") return debian_profile / "models";
                return debian_profile;
            }
            const auto value = paths.value(key, "");
            return portable ? portable_data_path(root, value) : path_from_utf8(value);
        };
        const auto config = resolve_path("config");
        const auto cases = resolve_path("data");
        const auto models = resolve_path("cache");
        if (!config.is_absolute() || !cases.is_absolute() || !models.is_absolute()) return location;
        location.confirm_startup = manifest.value("update", Json::object()).value("confirm_startup", false);
        location.config = config;
        location.cases = cases;
        location.models = models;
        location.valid = true;
    } catch (const Json::exception&) {
        // A damaged registration leaves the portable application usable.
    } catch (const fs::filesystem_error&) {
    }
#else
    (void)executable;
#endif
    return location;
}

Installer::Installer(InstallerLocation location) : location_(std::move(location)) {}

Installer::~Installer() {
#if defined(_WIN32)
    if (window_job_) CloseHandle(window_job_);
#elif defined(__linux__)
    if (window_process_) SDL_DestroyProcess(window_process_);
#endif
}

bool Installer::window_open() const noexcept {
#if defined(_WIN32)
    return window_job_ != nullptr;
#elif defined(__linux__)
    return window_process_ != nullptr;
#else
    return false;
#endif
}

void Installer::run(Action action) {
#if defined(_WIN32) || defined(__linux__)
    if (!managed() || busy()) return;
    worker_ = std::jthread([this, action](std::stop_token stop) {
        Result result{action};
        try {
            result = command(location_.engine / engine_cli, action, stop);
        } catch (const std::exception& error) {
            result.error = error.what();
        }
        std::lock_guard lock(result_mutex_);
        result_ = std::move(result);
    });
#else
    (void)action;
#endif
}

std::optional<Installer::Result> Installer::poll() {
#ifdef _WIN32
    if (window_job_) {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
        if (QueryInformationJobObject(window_job_, JobObjectBasicAccountingInformation, &accounting, sizeof(accounting),
                nullptr) && accounting.ActiveProcesses == 0) {
            CloseHandle(window_job_);
            window_job_ = nullptr;
        }
    }
#elif defined(__linux__)
    if (window_process_ && SDL_WaitProcess(window_process_, false, nullptr)) {
        SDL_DestroyProcess(window_process_);
        window_process_ = nullptr;
    }
#endif
    std::optional<Result> result;
    {
        std::lock_guard lock(result_mutex_);
        result.swap(result_);
    }
    if (result) worker_.join();
    return result;
}

bool Installer::show_window(bool rollback, const std::string& language) {
#ifdef _WIN32
    if (!managed() || busy()) return false;
    const auto exe = location_.engine / engine_ui;
    std::wstring command_line = L"\"" + exe.wstring() + L"\" --lang " + (language == "fr" ? L"fr" : L"en");
    command_line += rollback ? L" startup" : L" update ui";
    command_line += L" --wait-pid " + std::to_wstring(GetCurrentProcessId()) + L" --relaunch";

    // On Windows CyInstaller relocates the UI to a temporary directory before replacing files.
    // Keep tracking that child after its launcher exits. Closing the job handle leaves it running.
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (!job) return false;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command_line.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr,
            location_.engine.c_str(), &startup, &process)) {
        CloseHandle(job);
        return false;
    }
    const bool started = AssignProcessToJobObject(job, process.hProcess) && ResumeThread(process.hThread) != DWORD(-1);
    if (!started) {
        TerminateProcess(process.hProcess, 1);
        CloseHandle(job);
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (started) window_job_ = job;
    return started;
#elif defined(__linux__)
    if (!managed() || busy()) return false;
    std::vector<std::string> args{"--lang", language == "fr" ? "fr" : "en"};
    if (rollback) args.emplace_back("startup");
    else args.insert(args.end(), {"update", "ui"});
    args.insert(args.end(), {"--wait-pid", std::to_string(getpid()), "--relaunch"});
    window_process_ = launch_process(location_.engine / engine_ui, args, false);
    return window_process_ != nullptr;
#else
    (void)rollback;
    (void)language;
    return false;
#endif
}

} // namespace desktop
