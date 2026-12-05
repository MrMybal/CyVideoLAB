#include "app.hpp"
#include "icons_data.hpp"
#if CYVIDEOLAB_DESKTOP_MCP || CYVIDEOLAB_DESKTOP_CHAT
#include "agent_tools.hpp"
#include "insight_session.hpp"
#endif
#if CYVIDEOLAB_DESKTOP_MCP
#include "mcp_server.hpp"
#endif

#include <SDL3/SDL_main.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#if defined(__linux__)
#include <fstream>
#endif

namespace desktop {
namespace {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

struct Arguments {
    fs::path video, report, cache, certificates, capture, profile;
    std::vector<fs::path> plugins;
    double position{};
    std::string page, updated_from;
    bool french{}, all_observations{}, detect_events{}, plugin_folder{true};
#if CYVIDEOLAB_DESKTOP_TESTS
    bool exercise{};
    std::string exercise_tool;
    fs::path exercise_case;
#if CYVIDEOLAB_DESKTOP_CHAT
    std::string test_chat_url, test_chat_follow_up;
    fs::path test_chat_output;
#endif
#endif
};

Arguments parse_arguments(int argc, char** argv) {
    Arguments result;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--fr") result.french = true;
        else if (arg == "--all-observations") result.all_observations = true;
        else if (arg == "--detect-events") result.detect_events = true;
        else if (arg == "--no-plugin-folder") result.plugin_folder = false;
        else if (arg == "--cy-updated-from" && i + 1 < argc && !std::string_view(argv[i + 1]).starts_with("--"))
            result.updated_from = argv[++i];
        else if (arg == "--profile" && i + 1 < argc) result.profile = path_from_utf8(argv[++i]);
        else if (arg == "--page" && i + 1 < argc) result.page = argv[++i];
        else if (arg == "--report" && i + 1 < argc) result.report = path_from_utf8(argv[++i]);
        else if (arg == "--model-cache" && i + 1 < argc) result.cache = path_from_utf8(argv[++i]);
        else if (arg == "--ca-bundle" && i + 1 < argc) result.certificates = path_from_utf8(argv[++i]);
        else if (arg == "--plugin" && i + 1 < argc) result.plugins.push_back(path_from_utf8(argv[++i]));
        else if (arg == "--capture" && i + 1 < argc) result.capture = path_from_utf8(argv[++i]);
        else if (arg == "--at" && i + 1 < argc) result.position = std::stod(argv[++i]);
#if CYVIDEOLAB_DESKTOP_TESTS
        else if (arg == "--exercise-timeline") result.exercise = true;
        else if (arg == "--exercise-case" && i + 1 < argc) result.exercise_case = path_from_utf8(argv[++i]);
        else if (arg == "--exercise-tool" && i + 1 < argc) { result.exercise = true; result.exercise_tool = argv[++i]; }
#if CYVIDEOLAB_DESKTOP_CHAT
        else if (arg == "--exercise-chat" && i + 1 < argc) result.test_chat_url = argv[++i];
        else if (arg == "--exercise-chat-follow-up" && i + 1 < argc) result.test_chat_follow_up = argv[++i];
        else if (arg == "--exercise-chat-output" && i + 1 < argc) result.test_chat_output = path_from_utf8(argv[++i]);
#endif
#endif
        else if (!arg.starts_with("--") && result.video.empty()) result.video = path_from_utf8(arg);
        else throw std::runtime_error("Expected: [video] [--report file.json] [--model-cache directory] [--ca-bundle file] [--plugin module] [--at seconds] [--fr]");
    }
    return result;
}

fs::path preferences_folder() {
    const std::unique_ptr<char, decltype(&SDL_free)> pref(SDL_GetPrefPath("CyberAlien", "CyVideoLab"), SDL_free);
    return pref ? path_from_utf8(pref.get()) : fs::path{};
}

fs::path default_model_cache(const fs::path& folder) {
    return folder.empty() ? fs::path("model-cache") : folder / "models";
}

int run(const Arguments& args, fs::path executable, InstallerLocation installer) {
#if defined(__linux__)
    // Keep SDL's software window surface from implicitly creating a GPU renderer.
    SDL_SetHintWithPriority(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0", SDL_HINT_DEFAULT);
    // Mesa's virtual display can fail during OpenGL context creation.
    std::string machine;
    if (std::ifstream product{"/sys/class/dmi/id/product_name"};
        std::getline(product, machine) && machine == "VirtualBox")
        SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, SDL_SOFTWARE_RENDERER, SDL_HINT_DEFAULT);
#endif
    if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
    struct SdlLifetime { ~SdlLifetime() { SDL_Quit(); } } sdl;
    const bool audio = args.capture.empty() && SDL_InitSubSystem(SDL_INIT_AUDIO);
    const SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
        (args.capture.empty() ? SDL_WindowFlags{} : SDL_WINDOW_HIDDEN);
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("CyVideoLab", 1440, 900, flags), SDL_DestroyWindow);
    if (!window) throw std::runtime_error(SDL_GetError());
    SDL_SetWindowMinimumSize(window.get(), 960, 700);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateRenderer(window.get(), nullptr), SDL_DestroyRenderer);
    if (!renderer) throw std::runtime_error(SDL_GetError());
    SDL_SetRenderVSync(renderer.get(), args.capture.empty() ? 1 : 0);
    ImGui::CreateContext();
    struct ImGuiLifetime {
        bool ui{}, render{};
        ~ImGuiLifetime() {
            if (render) ImGui_ImplSDLRenderer3_Shutdown();
            if (ui) ImGui_ImplSDL3_Shutdown();
            ImGui::DestroyContext();
        }
    } imgui;
    ImGui::GetIO().IniFilename = nullptr;
    // Space and the arrow keys drive playback, so keyboard navigation stays off.
    ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    cyui::Config theme;
    theme.themeKey = "amber-night";
    theme.density = cyui::Density::compact;
    theme.dpiScale = std::max(1.0f, SDL_GetWindowDisplayScale(window.get()));
    cyui::apply(theme);
    cyui::loadFonts();
    if (!cyui::iconsAvailable()) {
        for (auto* font : {cyui::uiFont(), cyui::boldFont()}) {
            ImFontConfig symbols;
            symbols.MergeMode = true;
            symbols.DstFont = font;
            symbols.FontDataOwnedByAtlas = false;
            symbols.PixelSnapH = true;
            symbols.GlyphMinAdvanceX = cyui::metrics().fontSize;
            symbols.GlyphMaxAdvanceX = cyui::metrics().fontSize;
            ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(desktop_icons),
                static_cast<int>(sizeof(desktop_icons)), cyui::metrics().fontSize, &symbols);
        }
    }
    register_locale();
    view::register_translations();
    imgui.ui = ImGui_ImplSDL3_InitForSDLRenderer(window.get(), renderer.get());
    if (imgui.ui) imgui.render = ImGui_ImplSDLRenderer3_Init(renderer.get());
    if (!imgui.render) throw std::runtime_error("Unable to initialize ImGui SDL rendering");
    // --profile keeps preferences, recent files and cases apart, for tests and separate investigations.
    const bool managed_profile = args.profile.empty() && installer.valid;
    const auto folder = managed_profile ? installer.config :
        args.profile.empty() ? preferences_folder() : fs::absolute(args.profile);
    if (!folder.empty()) fs::create_directories(folder);
    const auto cases = managed_profile ? installer.cases : folder.empty() ? fs::path{} : folder / "cases";
    const auto cache = !args.cache.empty() ? args.cache :
        managed_profile ? installer.models : default_model_cache(folder);
    if (!args.certificates.empty()) SDL_Log("Configure HTTPS certificates for the CyModelHub service.");
    App app(window.get(), renderer.get(), audio, folder, cases, cache, std::move(executable),
        std::move(installer), args.plugins, args.plugin_folder);
    if (args.french) cyui::setLocale("fr");
    if (!args.updated_from.empty()) {
        const auto message = tr("CyVideoLab was updated from version") + " " + args.updated_from;
        cyui::notify(message.c_str(), cyui::Tone::success);
    }
    if (args.all_observations) app.show_all_observations();
    if (!app.set_initial_page(args.page, args.detect_events)) throw std::runtime_error("Unknown page: " + args.page);
#if CYVIDEOLAB_DESKTOP_TESTS
    if (args.exercise) app.exercise_timeline(args.exercise_tool);
    if (!args.exercise_case.empty()) app.exercise_case(args.exercise_case);
#if CYVIDEOLAB_DESKTOP_CHAT
    if (!args.test_chat_url.empty()) app.exercise_chat(args.test_chat_url, args.test_chat_follow_up);
#endif
    unsigned test_phase = 0;
#endif
    app.set_initial_seek(args.position);
    if (!args.video.empty()) app.open_video(args.video, args.report);
    auto previous = std::chrono::steady_clock::now();
    auto capture_timeout = 30s;
#if CYVIDEOLAB_DESKTOP_TESTS && CYVIDEOLAB_DESKTOP_CHAT
    if (!args.test_chat_output.empty()) capture_timeout = 180s;
#endif
    const auto capture_deadline = previous + capture_timeout;
    unsigned frames = 0;
    while (!app.quit_requested()) {
        bool close_requested = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) close_requested = true;
            if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) app.dropped(path_from_utf8(event.drop.data));
            if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
                cyui::applyDpi(std::max(1.0f, SDL_GetWindowDisplayScale(window.get())));
        }
        if (close_requested) app.request_close();
        if (app.quit_requested()) break;
        const auto now = std::chrono::steady_clock::now();
        app.tick(std::chrono::duration<double>(now - previous).count());
        previous = now;
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
#if CYVIDEOLAB_DESKTOP_TESTS
        if (args.exercise && app.test_target() && test_phase < 3) {
            auto& io = ImGui::GetIO();
            io.AddFocusEvent(true);
            io.AddMousePosEvent(app.test_target()->x, app.test_target()->y);
            if (test_phase == 1) io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            if (test_phase == 2) io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            ++test_phase;
        }
#endif
        ImGui::NewFrame();
        app.draw();
        cyui::renderNotifications();
        ImGui::Render();
        const auto color = cyui::vec(cyui::palette().bg0);
        SDL_SetRenderDrawColorFloat(renderer.get(), color.x, color.y, color.z, 1.0f);
        SDL_RenderClear(renderer.get());
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer.get());
        // Auto-sized cards and bars settle over the first frames; never capture before they have.
        ++frames;
        bool ready_to_capture = app.ready() && frames > 12;
        bool failed = app.failed();
#if CYVIDEOLAB_DESKTOP_TESTS
        if (args.exercise) ready_to_capture = app.test_seek_complete() && frames > 12;
        if (!args.exercise_case.empty()) ready_to_capture = ready_to_capture && app.case_exercise_finished();
#if CYVIDEOLAB_DESKTOP_CHAT
        if (!args.test_chat_url.empty()) {
            ready_to_capture = app.chat_exercise_finished() && frames > 12;
            failed = failed || app.chat_exercise_failed();
        }
#endif
#endif
        if (!args.capture.empty() && (ready_to_capture || failed || now >= capture_deadline)) {
            const bool ok = ready_to_capture && !failed;
            const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
                SDL_RenderReadPixels(renderer.get(), nullptr), SDL_DestroySurface);
            if (!surface || !SDL_SaveBMP(surface.get(), utf8(args.capture).c_str()))
                throw std::runtime_error(SDL_GetError());
#if CYVIDEOLAB_DESKTOP_TESTS && CYVIDEOLAB_DESKTOP_CHAT
            if (!args.test_chat_output.empty()) app.save_chat_exercise(args.test_chat_output);
#endif
            return ok ? 0 : 1;
        }
        SDL_RenderPresent(renderer.get());
        app.poll_installer();
        if (!args.capture.empty()) SDL_Delay(8);
    }
    return 0;
}

} // namespace
} // namespace desktop

int main(int argc, char** argv) try {
#if CYVIDEOLAB_DESKTOP_MCP || CYVIDEOLAB_DESKTOP_CHAT
    desktop::InsightSession insight;
    CYMCP_INSIGHT_THREAD_NAME("CyVideoLab/Main");
    CYMCP_INSIGHT_SCOPE("CyVideoLab/Application");
#endif
    auto executable = desktop::path_from_utf8(argv[0]);
    if (const auto* base = SDL_GetBasePath()) executable = desktop::path_from_utf8(base) / executable.filename();
    auto installer = desktop::installer_location(executable);
#if CYVIDEOLAB_DESKTOP_MCP
    if (argc > 1 && std::string_view(argv[1]) == "--mcp-stdio")
        return desktop::run_mcp(argc, argv, installer.valid ? installer.models :
            desktop::default_model_cache(desktop::preferences_folder()),
            desktop::agent_documentation_directory(executable.parent_path()));
#endif
    return desktop::run(desktop::parse_arguments(argc, argv), std::move(executable), std::move(installer));
} catch (const std::exception& error) {
    SDL_Log("%s", error.what());
    return 1;
}
