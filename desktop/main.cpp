#include "player.hpp"
#include "report_view.hpp"
#if CYVIDEOLAB_DESKTOP_CHAT
#include "assistant_chat.hpp"
#endif
#if CYVIDEOLAB_DESKTOP_MCP
#include "mcp_server.hpp"
#endif

#include <cyui/Core.h>
#if CYVIDEOLAB_DESKTOP_TESTS
#include "forensic_view_probe.hpp"
#endif
#include <SDL3/SDL_main.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <memory>
#include <utility>

namespace desktop {
namespace {

namespace fs = std::filesystem;
namespace lab = cyvideolab;
namespace view = cyvideolab::ui;
using namespace std::chrono_literals;

auto tr(const char* text) { return cyui::tr(text); }
auto label(const char* text) { return cyui::trLabel(text); }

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

void register_locale() {
    cyui::registerTranslations("fr", {
        {"Open video", "Ouvrir une vidéo"}, {"Open report", "Ouvrir un rapport"},
        {"Save report", "Enregistrer le rapport"}, {"Analyze", "Analyser"},
        {"Cancel", "Annuler"}, {"Models", "Modèles"},
        {"Opening video", "Ouverture de la vidéo"}, {"Checking report SHA-256", "Vérification du SHA-256 du rapport"},
        {"Analyzing video", "Analyse de la vidéo"}, {"Downloading or verifying models", "Téléchargement ou vérification des modèles"},
        {"Report saved", "Rapport enregistré"}, {"Report matched to video", "Rapport associé à la vidéo"},
        {"Model verified", "Modèle vérifié"}, {"File dialog failed", "Le sélecteur de fichiers a échoué"},
        {"Open a video before loading a report", "Ouvrez une vidéo avant de charger un rapport"}, {"Model cache", "Cache des modèles"},
        {"Change folder", "Changer de dossier"}, {"Select CA bundle", "Choisir un fichier de certificats"},
        {"Download and verify", "Télécharger et vérifier"}, {"Verified separately using SHA-256.", "Poids séparés et vérifiés par SHA-256."},
        {"Model downloads require HTTPS in this build.", "Cette compilation doit inclure HTTPS pour télécharger les poids."},
        {"Open a video to start", "Ouvrez une vidéo pour commencer"},
        {"Open video (Ctrl+O)", "Ouvrir une vidéo (Ctrl+O)"}, {"Open report (Ctrl+I)", "Ouvrir un rapport (Ctrl+I)"},
        {"Save report (Ctrl+S)", "Enregistrer le rapport (Ctrl+S)"}, {"Source SHA-256", "SHA-256 de la source"},
        {"Media folder", "Dossier des médias"},
        {"Your MCP client starts this application in stdio mode.", "Votre client MCP lance cette application en mode stdio."},
        {"Copy configuration", "Copier la configuration"},
        {"MCP configuration copied", "Configuration MCP copiée"},
        {"Help", "Aide"}, {"Open the user manual (F1)", "Ouvrir le manuel (F1)"},
        {"The user manual could not be opened", "Impossible d’ouvrir le manuel"},
    });
}

enum class Dialog { video, import_report, export_report, cache, certificates, mcp_root };
struct DialogResult { Dialog type; fs::path path; std::string error; };
struct DialogInbox {
    std::mutex mutex;
    std::optional<DialogResult> result;
};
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

enum class Job { none, opening, importing, analyzing, downloading };

struct WorkResult {
    fs::path video;
    std::optional<lab::MediaInfo> media;
    std::optional<ReportDocument> report;
    std::string error;
    bool cancelled{};
};

class App {
public:
    App(SDL_Window* window, SDL_Renderer* renderer, bool audio, fs::path preferences, fs::path cache, fs::path certificates,
        fs::path executable, std::vector<fs::path> plugin_paths)
        : window_(window), player_(renderer, audio), preferences_(std::move(preferences)), cache_(std::move(cache)),
          certificates_(std::move(certificates)), executable_(std::move(executable)), plugin_paths_(std::move(plugin_paths)) {
        for (const auto& path : plugin_paths_) {
            auto plugin = lab::AnalysisPlugin::load(path);
            if (std::ranges::any_of(plugins_, [&](const lab::AnalysisPlugin& previous) {
                return previous.info().id == plugin.info().id;
            })) throw std::runtime_error("Duplicate plugin ID: " + plugin.info().id);
            plugins_.push_back(plugin);
        }
        if (!preferences_.empty()) {
            std::ifstream setting(preferences_ / "language.txt");
            std::string language;
            if (setting >> language && (language == "fr" || language == "en")) {
                cyui::setLocale(language.c_str());
            }
        }
    }

    ~App() {
        worker_.request_stop();
        if (worker_.joinable()) worker_.join();
    }

    void open_video(const fs::path& file, fs::path report = {}) {
        if (busy() || file.empty()) return;
        pending_report_ = std::move(report);
        start(Job::opening, [file](std::stop_token stop) {
            WorkResult result;
            result.video = file;
            result.media = lab::inspect_media(file, stop);
            return result;
        });
    }

    void dropped(const fs::path& file) {
        auto extension = utf8(file.extension());
        std::ranges::transform(extension, extension.begin(), [](char ch) {
            return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + 'a' - 'A') : ch;
        });
        if (extension == ".json") open_report(file);
        else open_video(file);
    }

    void set_initial_seek(double seconds) { initial_seek_ = seconds; }
    void show_all_observations() { forensic_.set_alerts_only(false); }
    bool ready() const { return !busy() && !dialog_open_ && (player_.file().empty() || player_.frame_presentation()); }
    bool failed() const { return !problem_.empty() || !player_.snapshot().error.empty(); }

#if CYVIDEOLAB_DESKTOP_TESTS
    void exercise_timeline(std::string tool) { view::ForensicViewProbe::start(forensic_, std::move(tool)); }
    std::optional<ImVec2> test_target() const { return view::ForensicViewProbe::target(forensic_); }
    bool test_seek_complete() const {
        const auto expected = view::ForensicViewProbe::selected_time(forensic_);
        const auto frame = player_.frame_presentation();
        return expected && frame && std::abs(player_.snapshot().position + player_.origin() - *expected) < 1e-7 &&
            std::abs(*frame - *expected) < .1;
    }
#if CYVIDEOLAB_DESKTOP_CHAT
    void exercise_chat(std::string url, std::string follow_up) {
        show_chat_ = true;
        chat_.exercise(std::move(url), std::move(follow_up));
    }
    bool chat_exercise_finished() const { return document_ && chat_.exercise_finished(); }
    bool chat_exercise_failed() const { return chat_.exercise_failed(); }
    void save_chat_exercise(const fs::path& output) const { chat_.save_exercise(output); }
#endif
#endif

    void tick(double delta) {
#if CYVIDEOLAB_DESKTOP_CHAT
        chat_.poll();
        if (chat_request_ && chat_request_->cancelled()) worker_.request_stop();
#endif
        poll_work();
        poll_dialog();
        player_.tick(delta);
#if CYVIDEOLAB_DESKTOP_CHAT
        if (!busy() && !dialog_open_) {
            if (auto requested = chat_.take_analysis()) {
                if (player_.file().empty()) requested->fail("NoVideo", "Open a video in CyVideoLab.");
                else {
                    chat_request_ = std::move(requested);
                    analyze();
                }
            }
        }
#endif
    }

    void draw() {
        shortcuts();
        const auto* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        const auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        ImGui::Begin("CyVideoLab###workspace", nullptr, flags);
        toolbar();
        cyui::divider(6);
        if (!problem_.empty()) {
            cyui::callout(cyui::Tone::error, problem_.c_str());
        }
        const auto size = ImGui::GetContentRegionAvail();
        const auto height = std::max(cyui::dp(80), size.y - cyui::dp(28));
#if CYVIDEOLAB_DESKTOP_CHAT
        if (show_chat_) {
            const auto chat_width = std::clamp(size.x * .34f, cyui::dp(320), cyui::dp(520));
            const auto gap = cyui::dp(8);
            forensic_.draw("video-evidence", player_, {size.x - chat_width - gap, height});
            ImGui::SameLine(0, gap);
            chat_.draw(chat_width, height);
        } else
#endif
            forensic_.draw("video-evidence", player_, {size.x, height});
        cyui::divider(4);
        draw_status();
        model_popup();
#if CYVIDEOLAB_DESKTOP_MCP
        mcp_popup();
#endif
        ImGui::End();
    }

private:
    bool busy() const noexcept { return job_ != Job::none; }

    template<class Action>
    void start(Job job, Action action) {
        if (busy()) return;
        problem_.clear();
        job_ = job;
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

    void poll_work() {
        std::optional<WorkResult> result;
        {
            std::lock_guard lock(work_mutex_);
            result.swap(work_result_);
        }
        if (!result) return;
        if (worker_.joinable()) worker_.join();
        const auto completed = std::exchange(job_, Job::none);
#if CYVIDEOLAB_DESKTOP_CHAT
        auto request = completed == Job::analyzing ? std::exchange(chat_request_, {}) : nullptr;
        if (request && request->cancelled()) result->cancelled = true;
#endif
        if (result->cancelled) {
#if CYVIDEOLAB_DESKTOP_CHAT
            if (request) request->fail("AnalysisCancelled", "The video analysis was cancelled.");
#endif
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
#if CYVIDEOLAB_DESKTOP_CHAT
                chat_.open_video(player_.file(), *player_.media_info());
#endif
                set_report({});
                auto pending = std::exchange(pending_report_, {});
                if (initial_seek_ > 0) player_.seek(std::exchange(initial_seek_, 0.0));
                if (!pending.empty()) open_report(pending);
            }
            if (result->report) {
                set_report(std::move(result->report));
                cyui::notify(tr("Report matched to video").c_str(), cyui::Tone::success);
            }
#if CYVIDEOLAB_DESKTOP_CHAT
            if (request && document_) request->complete(document_->report);
#endif
            if (completed == Job::downloading)
                cyui::notify(tr("Model verified").c_str(), cyui::Tone::success);
        } catch (const std::exception& error) {
#if CYVIDEOLAB_DESKTOP_CHAT
            if (request) request->fail("AnalysisError", error.what());
#endif
            problem_ = error.what();
        }
    }

    void open_report(const fs::path& file) {
        if (busy()) return;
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

    void analyze() {
        if (player_.file().empty()) return;
        start(Job::analyzing, [file = player_.file(), cache = cache_, track = player_.video_index(),
            plugins = plugins_](std::stop_token stop) {
            const lab::ModelCache model_cache(cache);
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

#if CYVIDEOLAB_HAS_HTTPS
    void download_model(lab::ModelSpec model) {
        start(Job::downloading, [folder = cache_, certificates = certificates_, model = std::move(model)](std::stop_token stop) {
            const lab::ModelCache cache(folder);
            (void)cache.download(model, lab::https_transport({certificates}), stop);
            return WorkResult{};
        });
    }
#endif

    void dialog(Dialog action) {
        if (busy() || dialog_open_) return;
        static constexpr SDL_DialogFileFilter videos[]{{"MP4 / MOV / MKV / WebM", "mp4;mov;mkv;webm"}};
        static constexpr SDL_DialogFileFilter json[]{{"JSON", "json"}};
        static constexpr SDL_DialogFileFilter certificates[]{{"PEM / CRT", "pem;crt"}};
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
        case Dialog::cache:
        case Dialog::mcp_root:
            SDL_ShowOpenFolderDialog(dialog_callback, request, window_, nullptr, false);
            break;
        case Dialog::certificates:
            SDL_ShowOpenFileDialog(dialog_callback, request, window_, certificates, 1, nullptr, false);
            break;
        }
    }

    void poll_dialog() {
        std::optional<DialogResult> result;
        {
            std::lock_guard lock(inbox_->mutex);
            result.swap(inbox_->result);
        }
        if (!result) return;
        dialog_open_ = false;
        if (!result->error.empty()) {
            problem_ = tr("File dialog failed") + " — " + result->error;
        } else if (!result->path.empty()) {
            try {
                switch (result->type) {
                case Dialog::video: open_video(result->path); break;
                case Dialog::import_report: open_report(result->path); break;
                case Dialog::export_report:
                    if (document_) export_report(result->path, player_.file(), *document_);
                    cyui::notify(tr("Report saved").c_str(), cyui::Tone::success);
                    break;
                case Dialog::cache: cache_ = result->path; break;
                case Dialog::certificates: certificates_ = result->path; break;
                case Dialog::mcp_root: mcp_root_ = result->path; break;
                }
            } catch (const std::exception& error) {
                problem_ = error.what();
            }
        }
    }

    void set_report(std::optional<ReportDocument> report) {
        document_ = std::move(report);
        forensic_.set_report(document_ ? document_->report : nullptr);
#if CYVIDEOLAB_DESKTOP_CHAT
        chat_.set_report(document_ ? document_->report : nullptr);
#endif
    }

    void shortcuts() {
        if (!dialog_open_ && ImGui::IsKeyPressed(ImGuiKey_F1, false)) open_help();
        const auto& io = ImGui::GetIO();
        if (io.WantTextInput || dialog_open_ || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;
#if CYVIDEOLAB_DESKTOP_CHAT
        if (show_chat_ && chat_.focused()) return;
#endif
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O, false)) dialog(Dialog::video);
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_I, false) && !player_.file().empty()) dialog(Dialog::import_report);
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false) && document_) dialog(Dialog::export_report);
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) player_.play(!player_.snapshot().playing);
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) player_.step(-1);
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) player_.step(1);
    }

    void toolbar() {
        cyui::heading("CyVideoLab", 2);
        ImGui::SameLine(0, cyui::dp(18));
        {
            cyui::ScopedDisabled disabled(busy() || dialog_open_);
            if (cyui::iconTextButton(cyui::icon::openFile, label("Open video").c_str())) dialog(Dialog::video);
            cyui::tooltip(tr("Open video (Ctrl+O)").c_str());
            ImGui::SameLine();
            {
                cyui::ScopedDisabled missing(player_.file().empty());
                if (cyui::iconTextButton(cyui::icon::importFile, label("Open report").c_str())) dialog(Dialog::import_report);
                cyui::tooltip(tr("Open report (Ctrl+I)").c_str());
            }
            ImGui::SameLine();
            {
                cyui::ScopedDisabled missing(!document_);
                if (cyui::iconTextButton(cyui::icon::save, label("Save report").c_str())) dialog(Dialog::export_report);
                cyui::tooltip(tr("Save report (Ctrl+S)").c_str());
            }
        }
        ImGui::SameLine();
        if (busy()) {
            if (cyui::button(label("Cancel").c_str())) worker_.request_stop();
        } else {
            cyui::ScopedDisabled missing(player_.file().empty() || dialog_open_);
            if (cyui::primaryButton(label("Analyze").c_str())) analyze();
        }
        ImGui::SameLine();
        const auto model_label = label("Models");
        const auto help_label = label("Help");
        auto trailing_width = cyui::buttonWidth(model_label.c_str()) + cyui::buttonWidth(help_label.c_str()) +
            ImGui::GetStyle().ItemSpacing.x + cyui::dp(80);
#if CYVIDEOLAB_DESKTOP_MCP
        trailing_width += cyui::buttonWidth("MCP") + ImGui::GetStyle().ItemSpacing.x;
#endif
#if CYVIDEOLAB_DESKTOP_CHAT
        const auto chat_label = label("AI chat");
        trailing_width += cyui::buttonWidth(chat_label.c_str()) + ImGui::GetStyle().ItemSpacing.x;
#endif
        cyui::alignRight(trailing_width);
#if CYVIDEOLAB_DESKTOP_CHAT
        if (cyui::button(chat_label.c_str(), show_chat_ ? cyui::Variant::outline : cyui::Variant::secondary))
            show_chat_ = !show_chat_;
        ImGui::SameLine();
#endif
#if CYVIDEOLAB_DESKTOP_MCP
        if (cyui::button("MCP")) ImGui::OpenPopup("mcp-config");
        ImGui::SameLine();
#endif
        if (cyui::button(model_label.c_str())) ImGui::OpenPopup("models-popup");
        ImGui::SameLine();
        if (cyui::button(help_label.c_str())) open_help();
        cyui::tooltip(tr("Open the user manual (F1)").c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(cyui::dp(62));
        const bool french = cyui::locale() == "fr";
        if (ImGui::BeginCombo("##locale", french ? "FR" : "EN", ImGuiComboFlags_HeightSmall)) {
            if (ImGui::Selectable("EN", !french)) set_language("en");
            if (ImGui::Selectable("FR", french)) set_language("fr");
            ImGui::EndCombo();
        }
    }

    void open_help() {
        try {
            const auto bin = executable_.parent_path();
            auto manual = bin / "Documentation" / "Documentation.html";
            if (!fs::is_regular_file(manual)) {
                manual = bin / CYVIDEOLAB_DESKTOP_MANUAL_DIR / "Documentation.html";
            }
            if (fs::is_regular_file(manual)) {
                auto url = local_file_url(manual);
                url += cyui::locale() == "fr" ? "#/fr/" : "#/en/";
#if CYVIDEOLAB_DESKTOP_CHAT
                if (show_chat_) url += "assistant/ollama";
                else
#endif
                    url += player_.file().empty() ? "overview" : "reports/timeline";
                if (SDL_OpenURL(url.c_str())) return;
            }
        } catch (const fs::filesystem_error&) {
            // Report a missing or inaccessible manual using the same UI message.
        }
        problem_ = tr("The user manual could not be opened");
    }

    void set_language(const char* language) {
        cyui::setLocale(language);
        if (!preferences_.empty()) {
            std::ofstream setting(preferences_ / "language.txt");
            setting << language << '\n';
        }
    }

    void draw_status() {
        const auto info = player_.snapshot();
        if (busy()) {
            const char* status = job_ == Job::opening ? "Opening video" : job_ == Job::importing ? "Checking report SHA-256" :
                job_ == Job::analyzing ? "Analyzing video" : "Downloading or verifying models";
            cyui::spinner("work-spinner", 5);
            ImGui::SameLine();
            cyui::textDim("%s", tr(status).c_str());
        } else if (!info.error.empty() || !player_.audio_error().empty()) {
            cyui::textDim("%s", !info.error.empty() ? info.error.c_str() : player_.audio_error().c_str());
        } else if (player_.file().empty()) {
            cyui::textDim("%s", tr("Open a video to start").c_str());
        } else {
            const auto file = utf8(player_.file().filename());
            cyui::textDim("%s", file.c_str());
            if (document_) {
                ImGui::SameLine(0, cyui::dp(16));
                cyui::textFaint("%s %s", tr("Source SHA-256").c_str(), document_->report->base.sha256.substr(0, 12).c_str());
                cyui::tooltip(document_->report->base.sha256.c_str());
            }
        }
    }

    void model_popup() {
        ImGui::SetNextWindowSize({cyui::dp(430), 0}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopup("models-popup")) return;
        cyui::sectionTitle(tr("Model cache").c_str());
        ImGui::TextWrapped("%s", utf8(cache_).c_str());
        cyui::textDim("%s", tr("Verified separately using SHA-256.").c_str());
        {
            cyui::ScopedDisabled disabled(busy() || dialog_open_);
            if (cyui::ghostButton(label("Change folder").c_str())) dialog(Dialog::cache);
#if CYVIDEOLAB_HAS_HTTPS
            ImGui::SameLine();
            if (cyui::ghostButton(label("Select CA bundle").c_str())) dialog(Dialog::certificates);
            if (!certificates_.empty()) cyui::textFaint("%s", utf8(certificates_.filename()).c_str());
            const auto row = [&](const char* name, lab::ModelSpec model) {
                cyui::divider(4);
                ImGui::PushID(model.id.c_str());
                ImGui::TextUnformatted(name);
                ImGui::SameLine();
                cyui::alignRight(cyui::buttonWidth(label("Download and verify").c_str()));
                if (cyui::button(label("Download and verify").c_str())) {
                    download_model(model);
                    ImGui::CloseCurrentPopup();
                }
                cyui::textFaint("%.2f MB · %s", static_cast<double>(model.byte_size) / 1e6, model.license_spdx.c_str());
                ImGui::PopID();
            };
#if CYVIDEOLAB_HAS_FACE_SWAP || CYVIDEOLAB_HAS_LIP_SYNC
            row("YuNet", lab::yunet_model());
#endif
#if CYVIDEOLAB_HAS_LIP_SYNC
            row("Face Mesh · Lip-sync", lab::face_landmark_model());
#endif
#if CYVIDEOLAB_HAS_FACE_SWAP
            row("CLIP · Face-swap", lab::face_swap_model());
#endif
            for (const auto& plugin : plugins_) {
                ImGui::PushID(plugin.info().id.c_str());
                for (const auto& model : plugin.info().models) {
                    const auto name = plugin.info().name + " · " + model.id;
                    ImGui::PushID(model.version.c_str());
                    row(name.c_str(), model);
                    ImGui::PopID();
                }
                ImGui::PopID();
            }
#else
            ImGui::TextWrapped("%s", tr("Model downloads require HTTPS in this build.").c_str());
#endif
        }
        ImGui::EndPopup();
    }

#if CYVIDEOLAB_DESKTOP_MCP
    void mcp_popup() {
        ImGui::SetNextWindowSize({cyui::dp(470), 0}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopup("mcp-config")) return;
        const auto root = mcp_root_.empty()
            ? (player_.file().empty() ? fs::current_path() : fs::absolute(player_.file()).parent_path()) : mcp_root_;
        ImGui::TextWrapped("%s", tr("Your MCP client starts this application in stdio mode.").c_str());
        cyui::divider(4);
        cyui::sectionTitle(tr("Media folder").c_str());
        ImGui::TextWrapped("%s", utf8(root).c_str());
        {
            cyui::ScopedDisabled unavailable(busy() || dialog_open_);
            if (cyui::ghostButton(label("Change folder").c_str())) dialog(Dialog::mcp_root);
        }
        ImGui::SameLine();
        if (cyui::primaryButton(label("Copy configuration").c_str())) {
            const auto config = mcp_configuration(executable_, root, cache_, plugin_paths_);
            if (SDL_SetClipboardText(config.c_str()))
                cyui::notify(tr("MCP configuration copied").c_str(), cyui::Tone::success);
            else
                problem_ = SDL_GetError();
        }
        ImGui::EndPopup();
    }
#endif

    SDL_Window* window_;
    Player player_;
    fs::path preferences_, cache_, certificates_, executable_, mcp_root_;
    std::vector<fs::path> plugin_paths_;
    std::vector<lab::AnalysisPlugin> plugins_;
    std::shared_ptr<DialogInbox> inbox_{std::make_shared<DialogInbox>()};
    bool dialog_open_{};
    Job job_{Job::none};
    std::mutex work_mutex_;
    std::optional<WorkResult> work_result_;
    std::jthread worker_;
    fs::path pending_report_;
    std::string problem_;
    std::optional<ReportDocument> document_;
    view::ForensicView forensic_;
#if CYVIDEOLAB_DESKTOP_CHAT
    AssistantChat chat_;
    std::shared_ptr<ChatAnalysisRequest> chat_request_;
    bool show_chat_{};
#endif
    double initial_seek_{};

};

struct Arguments {
    fs::path video, report, cache, certificates, capture;
    std::vector<fs::path> plugins;
    double position{};
    bool french{}, all_observations{};
#if CYVIDEOLAB_DESKTOP_TESTS
    bool exercise{};
    std::string exercise_tool;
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
        else if (arg == "--report" && i + 1 < argc) result.report = path_from_utf8(argv[++i]);
        else if (arg == "--model-cache" && i + 1 < argc) result.cache = path_from_utf8(argv[++i]);
        else if (arg == "--ca-bundle" && i + 1 < argc) result.certificates = path_from_utf8(argv[++i]);
        else if (arg == "--plugin" && i + 1 < argc) result.plugins.push_back(path_from_utf8(argv[++i]));
        else if (arg == "--capture" && i + 1 < argc) result.capture = path_from_utf8(argv[++i]);
        else if (arg == "--at" && i + 1 < argc) result.position = std::stod(argv[++i]);
#if CYVIDEOLAB_DESKTOP_TESTS
        else if (arg == "--exercise-timeline") result.exercise = true;
        else if (arg == "--exercise-tool" && i + 1 < argc) { result.exercise = true; result.exercise_tool = argv[++i]; }
#if CYVIDEOLAB_DESKTOP_CHAT
        else if (arg == "--exercise-chat" && i + 1 < argc) result.test_chat_url = argv[++i];
        else if (arg == "--exercise-chat-follow-up" && i + 1 < argc) result.test_chat_follow_up = argv[++i];
        else if (arg == "--exercise-chat-output" && i + 1 < argc) result.test_chat_output = path_from_utf8(argv[++i]);
#endif
#endif
        else if (!arg.starts_with("--") && result.video.empty()) result.video = path_from_utf8(arg);
        else throw std::runtime_error("Expected: [video] [--report file.json] [--model-cache directory] [--fr]");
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

int run(const Arguments& args, fs::path executable) {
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
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    cyui::Config theme;
    theme.themeKey = "amber-night";
    theme.density = cyui::Density::compact;
    theme.dpiScale = std::max(1.0f, SDL_GetWindowDisplayScale(window.get()));
    cyui::apply(theme);
    cyui::loadFonts();
    register_locale();
    view::register_translations();
    imgui.ui = ImGui_ImplSDL3_InitForSDLRenderer(window.get(), renderer.get());
    if (imgui.ui) imgui.render = ImGui_ImplSDLRenderer3_Init(renderer.get());
    if (!imgui.render) throw std::runtime_error("Unable to initialize ImGui SDL rendering");
    const auto folder = preferences_folder();
    const auto cache = args.cache.empty() ? default_model_cache(folder) : args.cache;
    if (const auto* base = SDL_GetBasePath()) executable = path_from_utf8(base) / executable.filename();
    App app(window.get(), renderer.get(), audio, folder, cache, args.certificates, std::move(executable), args.plugins);
    if (args.french) cyui::setLocale("fr");
    if (args.all_observations) app.show_all_observations();
#if CYVIDEOLAB_DESKTOP_TESTS
    if (args.exercise) app.exercise_timeline(args.exercise_tool);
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
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) running = false;
            if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) app.dropped(path_from_utf8(event.drop.data));
            if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
                cyui::applyDpi(std::max(1.0f, SDL_GetWindowDisplayScale(window.get())));
        }
        if (!running) break;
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
        bool ready_to_capture = app.ready();
        bool failed = app.failed();
#if CYVIDEOLAB_DESKTOP_TESTS
        if (args.exercise) ready_to_capture = app.test_seek_complete();
#if CYVIDEOLAB_DESKTOP_CHAT
        if (!args.test_chat_url.empty()) {
            ready_to_capture = app.chat_exercise_finished();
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
        if (!args.capture.empty()) SDL_Delay(8);
    }
    return 0;
}

} // namespace
} // namespace desktop

int main(int argc, char** argv) try {
#if CYVIDEOLAB_DESKTOP_MCP
    if (argc > 1 && std::string_view(argv[1]) == "--mcp-stdio")
        return desktop::run_mcp(argc, argv, desktop::default_model_cache(desktop::preferences_folder()));
#endif
    return desktop::run(desktop::parse_arguments(argc, argv), desktop::path_from_utf8(argv[0]));
} catch (const std::exception& error) {
    SDL_Log("%s", error.what());
    return 1;
}
