#include "app.hpp"

#include <picosha2.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

namespace desktop {

namespace fs = std::filesystem;

namespace {

std::string escape(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char ch : text) {
        switch (ch) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&#39;"; break;
        case '\n': out += "<br>"; break;
        default: out += ch;
        }
    }
    return out;
}

std::string base64(const std::vector<unsigned char>& bytes) {
    static constexpr char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const std::uint32_t chunk = (bytes[i] << 16) | (i + 1 < bytes.size() ? bytes[i + 1] << 8 : 0) |
            (i + 2 < bytes.size() ? bytes[i + 2] : 0);
        out += table[(chunk >> 18) & 63];
        out += table[(chunk >> 12) & 63];
        out += i + 1 < bytes.size() ? table[(chunk >> 6) & 63] : '=';
        out += i + 2 < bytes.size() ? table[chunk & 63] : '=';
    }
    return out;
}

std::string image_data(const fs::path& file) {
    std::ifstream input(file, std::ios::binary);
    if (!input) return {};
    const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    return bytes.empty() ? std::string{} : "data:image/png;base64," + base64(bytes);
}

double moment_seconds(const lab::ReportMoment& moment) {
    if (moment.seconds) return *moment.seconds;
    return moment.pts ? moment.pts->seconds() : std::nan("");
}

const char* kind_name(lab::StreamKind kind) {
    switch (kind) {
    case lab::StreamKind::video: return "Video";
    case lab::StreamKind::audio: return "Audio";
    case lab::StreamKind::subtitle: return "Subtitles";
    case lab::StreamKind::data: return "Data";
    case lab::StreamKind::attachment: return "Attachment";
    case lab::StreamKind::other: break;
    }
    return "Other";
}

const char* event_name(lab::TimelineEventKind kind) {
    switch (kind) {
    case lab::TimelineEventKind::scene_change: return "Scene change";
    case lab::TimelineEventKind::exact_duplicate: return "Exact duplicate";
    case lab::TimelineEventKind::freeze: return "Frozen picture";
    case lab::TimelineEventKind::presentation_gap: return "Timestamp gap";
    }
    return "Event";
}

constexpr const char* style = R"css(
:root { --ink:#1d2129; --dim:#5b6270; --line:#d9dde4; --soft:#f4f6f9; --warn:#a15c00; --warnbg:#fff4e2; --ok:#1f7a45; --okbg:#e8f6ee; --bad:#a32020; }
* { box-sizing: border-box; }
body { font: 13px/1.5 "Segoe UI", system-ui, sans-serif; color: var(--ink); margin: 0; background: #fff; }
main { max-width: 980px; margin: 0 auto; padding: 32px 40px 60px; }
h1 { font-size: 24px; margin: 0 0 4px; } h2 { font-size: 17px; margin: 30px 0 10px; padding-bottom: 4px; border-bottom: 2px solid var(--ink); }
h3 { font-size: 14px; margin: 18px 0 6px; } p { margin: 4px 0 8px; } .dim { color: var(--dim); }
table { width: 100%; border-collapse: collapse; margin: 6px 0 12px; } th, td { text-align: left; vertical-align: top; padding: 5px 8px; border-bottom: 1px solid var(--line); }
th { background: var(--soft); font-weight: 600; } td.k { width: 30%; color: var(--dim); }
code, .mono { font-family: "JetBrains Mono", Consolas, monospace; font-size: 12px; word-break: break-all; }
.badge { display: inline-block; padding: 1px 8px; border-radius: 10px; font-size: 11px; font-weight: 600; background: var(--soft); }
.warn { background: var(--warnbg); color: var(--warn); } .ok { background: var(--okbg); color: var(--ok); } .bad { color: var(--bad); }
.note { border-left: 4px solid var(--warn); background: var(--warnbg); padding: 8px 12px; margin: 10px 0; }
.card { border: 1px solid var(--line); border-radius: 6px; padding: 10px 14px; margin: 10px 0; page-break-inside: avoid; }
.bookmark img { max-width: 100%; border: 1px solid var(--line); margin-top: 6px; }
.summary { display: flex; gap: 12px; } .summary .card { flex: 1; } .big { font-size: 28px; font-weight: 700; }
footer { margin-top: 40px; color: var(--dim); font-size: 11px; border-top: 1px solid var(--line); padding-top: 8px; }
@media print { main { padding: 0; } h2 { page-break-after: avoid; } a { color: inherit; } }
)css";

} // namespace

std::string App::expert_report_html() const {
    const auto* media = player_.media_info();
    const auto origin = player_.origin();
    const auto& data = case_.data;
    const auto file = fs::absolute(player_.file());
    std::error_code size_error;
    const auto size = fs::file_size(file, size_error);
    const auto sha = source_sha256();
    const auto views = detectors();
    std::size_t alerts = 0, completed = 0;
    for (const auto& entry : views) {
        alerts += entry.alerts;
        completed += entry.status == lab::AnalysisStatus::completed ? 1 : 0;
    }
    const auto row = [](const std::string& key, const std::string& value) {
        return "<tr><td class=\"k\">" + escape(key) + "</td><td>" + value + "</td></tr>";
    };
    const auto t = [](const char* text) { return escape(tr(text)); };
    const auto time = [&](double seconds) { return std::isfinite(seconds) ? lab::format_timecode(seconds - origin) : std::string("—"); };

    std::ostringstream html;
    html << "<!doctype html><html lang=\"" << (cyui::locale() == "fr" ? "fr" : "en") << "\"><head><meta charset=\"utf-8\">"
         << "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><title>" << t("Expert report") << " — "
         << escape(utf8(file.filename())) << "</title><style>" << style << "</style></head><body><main>";

    // Title block.
    html << "<p class=\"dim\">" << t("FORENSIC VIDEO EXAMINATION") << "</p><h1>" << t("Expert report") << "</h1>"
         << "<p class=\"dim\">" << escape(utf8(file.filename())) << " · " << t("generated on") << " "
         << escape(local_time_text(utc_now())) << " · CyVideoLab " CYVIDEOLAB_VERSION "</p><table>";
    html << row(tr("Case number"), escape(data.case_number.empty() ? "—" : data.case_number));
    html << row(tr("Examiner"), escape(data.examiner.empty() ? "—" : data.examiner));
    html << row(tr("Organisation"), escape(data.organisation.empty() ? "—" : data.organisation));
    html << "</table>";
    html << "<div class=\"note\">" << t("This report lists technical indications produced by automated analysis. An alert is "
        "compatible with a manipulation but never proves one on its own; every finding must be examined in context by a qualified "
        "examiner.") << "</div>";

    // 1. Exhibit.
    html << "<h2>1. " << t("Examined file") << "</h2><table>";
    html << row(tr("File name"), escape(utf8(file.filename())));
    html << row(tr("Location"), "<span class=\"mono\">" + escape(utf8(file)) + "</span>");
    html << row(tr("Size"), escape(std::to_string(size) + " " + tr("bytes") + " (" + format_bytes(size) + ")"));
    html << row("SHA-256", "<span class=\"mono\">" + escape(sha.empty() ? "—" : sha) + "</span>");
    if (media) {
        html << row(tr("Container"), escape(media->format + " — " + media->format_description));
        html << row(tr("Duration"), escape(media->duration_seconds ? format_seconds(*media->duration_seconds) : "—"));
        html << row(tr("Decoder"), "<span class=\"mono\">FFmpeg " + escape(media->backend_version) + "</span>");
    }
    html << "</table>";
    if (media) {
        html << "<table><tr><th>#</th><th>" << t("Type") << "</th><th>" << t("Codec") << "</th><th>" << t("Format") << "</th><th>"
             << t("Frame rate") << "</th></tr>";
        for (const auto& stream : media->streams) {
            std::string format = stream.kind == lab::StreamKind::video ? std::to_string(stream.width) + " × " + std::to_string(stream.height)
                : stream.kind == lab::StreamKind::audio ? std::to_string(stream.sample_rate) + " Hz · " + std::to_string(stream.channels) + " ch" : "—";
            char fps[32]{};
            if (stream.average_frame_rate.value() > 0) std::snprintf(fps, sizeof(fps), "%.3f", stream.average_frame_rate.value());
            html << "<tr><td>" << stream.index << "</td><td>" << t(kind_name(stream.kind)) << "</td><td class=\"mono\">"
                 << escape(stream.codec) << "</td><td>" << escape(format) << "</td><td>" << (fps[0] ? fps : "—") << "</td></tr>";
        }
        html << "</table>";
    }

    // 2. Summary.
    html << "<h2>2. " << t("Summary") << "</h2>";
    if (!document_) {
        html << "<p>" << t("No detector analysis was run for this report.") << "</p>";
    } else {
        html << "<div class=\"summary\"><div class=\"card\"><div class=\"big\">" << alerts << "</div>" << t("alerts to examine")
             << "</div><div class=\"card\"><div class=\"big\">" << completed << " / " << views.size() << "</div>"
             << t("detectors completed") << "</div></div>";
        html << "<table><tr><th>" << t("Detector") << "</th><th>" << t("Status") << "</th><th>" << t("Observations") << "</th><th>"
             << t("Alerts") << "</th><th>" << t("Measured reliability") << "</th></tr>";
        for (const auto& entry : views) {
            const auto reliability = reliability_text(entry.id);
            html << "<tr><td>" << escape(entry.title) << "</td><td>" << escape(view::status_caption(entry.status)) << "</td><td>"
                 << entry.observations.size() << "</td><td>" << (entry.alerts ? "<span class=\"badge warn\">" : "<span class=\"badge\">")
                 << entry.alerts << "</span></td><td class=\"dim\">" << escape(reliability.empty() ? "—" : reliability) << "</td></tr>";
        }
        html << "</table>";
    }

    // 3. Detector results.
    if (document_) {
        html << "<h2>3. " << t("Detector results") << "</h2>";
        for (const auto& entry : views) {
            html << "<div class=\"card\"><h3>" << escape(entry.title) << " <span class=\"badge\">"
                 << escape(view::status_caption(entry.status)) << "</span></h3>";
            if (const auto description = view::detector_description(entry.id); !description.empty())
                html << "<p>" << escape(description) << "</p>";
            if (!entry.detail.empty()) html << "<p class=\"dim\">" << escape(view::report_text(entry.detail)) << "</p>";
            if (!entry.method.empty())
                html << "<p class=\"dim\">" << t("Method") << ": <code>" << escape(entry.method) << " v" << escape(entry.method_version) << "</code></p>";
            std::size_t shown = 0;
            for (std::size_t i = 0; i < entry.observations.size(); ++i) {
                const auto& hit = entry.observations[i];
                if (!hit.alert) continue;
                if (!shown++) html << "<table><tr><th>" << t("Start") << "</th><th>" << t("End") << "</th><th>" << t("Kind") << "</th><th>"
                                   << t("Measurements") << "</th></tr>";
                if (shown > 60) continue;
                std::string metrics;
                for (const auto& metric : hit.metrics) metrics += view::metric_name(metric.name) + " " + view::metric_value(metric) + "; ";
                html << "<tr><td class=\"mono\">" << time(moment_seconds(hit.start)) << "</td><td class=\"mono\">" << time(moment_seconds(hit.end))
                     << "</td><td>" << escape(view::observation_kind(hit.kind)) << "</td><td>" << escape(metrics) << "</td></tr>";
            }
            if (shown) html << "</table>";
            if (shown > 60) html << "<p class=\"dim\">" << (shown - 60) << " " << t("more alerts in the JSON report.") << "</p>";
            if (!entry.limitations.empty()) {
                html << "<p><strong>" << t("Limitations") << "</strong></p><ul>";
                for (const auto& item : entry.limitations) html << "<li>" << escape(view::report_text(item)) << "</li>";
                html << "</ul>";
            }
            html << "</div>";
        }
    }

    // 4. Technical inspection.
    html << "<h2>" << (document_ ? "4. " : "3. ") << t("Technical inspection") << "</h2>";
    html << "<h3>" << t("Provenance") << "</h3><ul>";
    for (const auto& hint : provenance_hints())
        html << "<li><strong>" << escape(hint.title) << "</strong> — " << escape(hint.detail) << "</li>";
    html << "</ul>";
    if (const auto& scan = inspection_.container.result(); scan && !scan->traces.empty()) {
        html << "<h3>" << t("Software traces") << "</h3><table>";
        for (const auto& trace : scan->traces) html << row(trace.location, "<span class=\"mono\">" + escape(trace.value) + "</span>");
        html << "</table>";
    } else {
        html << "<p>" << t("No encoder or muxer name is recorded in the file.") << "</p>";
    }
    if (const auto& packets = inspection_.packets.result()) {
        html << "<h3>" << t("Stream integrity") << "</h3><table><tr><th>#</th><th>" << t("Packets") << "</th><th>" << t("Key frames")
             << "</th><th>" << t("Corrupt packets") << "</th><th>" << t("DTS regressions") << "</th><th>" << t("Packets without PTS") << "</th></tr>";
        for (const auto& stream : packets->streams) {
            html << "<tr><td>" << stream.stream << "</td><td>" << stream.count << "</td><td>" << stream.key_frames << "</td><td"
                 << (stream.corrupt ? " class=\"bad\"" : "") << ">" << stream.corrupt << "</td><td" << (stream.dts_regressions ? " class=\"bad\"" : "")
                 << ">" << stream.dts_regressions << "</td><td>" << stream.missing_pts << "</td></tr>";
        }
        html << "</table>";
    }
    if (const auto& events = inspection_.events.result()) {
        std::map<lab::TimelineEventKind, std::size_t> counts;
        for (const auto& event : events->events) ++counts[event.kind];
        html << "<h3>" << t("Temporal events") << "</h3><p>" << events->summary.frames_analyzed << " " << t("frames analyzed");
        for (const auto& [kind, count] : counts) html << " · " << t(event_name(kind)) << ": " << count;
        html << "</p>";
        if (!events->events.empty()) {
            html << "<table><tr><th>" << t("Type") << "</th><th>" << t("Start") << "</th><th>" << t("End") << "</th></tr>";
            for (std::size_t i = 0; i < std::min<std::size_t>(events->events.size(), 40); ++i) {
                const auto& event = events->events[i];
                html << "<tr><td>" << t(event_name(event.kind)) << "</td><td class=\"mono\">"
                     << time(event.start ? event.start->seconds() : std::nan("")) << "</td><td class=\"mono\">"
                     << time(event.end ? event.end->seconds() : std::nan("")) << "</td></tr>";
            }
            html << "</table>";
        }
    }

    // 5. Findings.
    int section = document_ ? 5 : 4;
    html << "<h2>" << section++ << ". " << t("Bookmarks and findings") << "</h2>";
    if (data.bookmarks.empty()) html << "<p>" << t("No bookmark was recorded.") << "</p>";
    for (const auto& bookmark : data.bookmarks) {
        html << "<div class=\"card bookmark\"><h3><span class=\"mono\">" << time(bookmark.presentation) << "</span> — "
             << escape(bookmark.title) << "</h3>";
        if (!bookmark.note.empty()) html << "<p>" << escape(bookmark.note) << "</p>";
        html << "<p class=\"dim\">" << t("Recorded") << " " << escape(local_time_text(bookmark.created)) << "</p>";
        if (!bookmark.snapshot.empty() && case_.bound()) {
            const auto image = image_data(case_.folder() / bookmark.snapshot);
            if (!image.empty()) html << "<img alt=\"" << escape(bookmark.title) << "\" src=\"" << image << "\">";
        }
        html << "</div>";
    }
    html << "<h2>" << section++ << ". " << t("Examiner notes") << "</h2><p>"
         << (data.notes.empty() ? t("No notes.") : escape(data.notes)) << "</p>";

    // Reproducibility.
    html << "<h2>" << section++ << ". " << t("Reproducibility") << "</h2><table>";
    html << row(tr("Software"), "CyVideoLab " + escape(document_ ? document_->report->base.library_version : std::string(CYVIDEOLAB_VERSION)));
    if (document_) {
        const auto digest = picosha2::hash256_hex_string(document_->json);
        html << row(tr("SHA-256 of the JSON report"), "<span class=\"mono\">" + digest + "</span>");
        std::string models;
        for (const auto& entry : views)
            for (const auto& model : entry.models) models += escape(model.id + " " + model.version) + " <span class=\"mono\">" + escape(model.sha256) + "</span><br>";
        if (!models.empty()) html << row(tr("Model weights"), models);
    }
    if (!reliability_corpus_.empty())
        html << row(tr("Reliability corpus"), escape(reliability_corpus_ + " · " + std::to_string(reliability_videos_) + " " + tr("videos") + " · " + reliability_date_));
    html << "</table><p class=\"dim\">" << t("The JSON report saved with this file records every setting and observation, so another "
        "examiner can repeat the analysis on the same file, identified by its SHA-256.") << "</p>";

    // Journal.
    html << "<h2>" << section << ". " << t("Journal") << "</h2><table><tr><th>" << t("Time") << "</th><th>" << t("Event") << "</th></tr>";
    for (const auto& entry : data.journal)
        html << "<tr><td class=\"mono\">" << escape(local_time_text(entry.time)) << "</td><td>" << escape(entry.event) << "</td></tr>";
    html << "</table><footer>" << t("Generated by CyVideoLab. Times in the journal are local; the case file stores them in UTC.")
         << "</footer></main></body></html>\n";
    return html.str();
}

void App::write_expert_report(const fs::path& target, bool open) {
    log(tr("Expert report exported") + ": " + utf8(target));
    const auto html = expert_report_html();
    std::ofstream output(target, std::ios::binary | std::ios::trunc);
    output << html;
    output.close();
    if (!output) throw lab::Error(lab::ErrorCode::io, "Cannot write the expert report");
    cyui::notify(tr("Expert report exported").c_str(), cyui::Tone::success);
    if (open) SDL_OpenURL(local_file_url(target).c_str());
}

} // namespace desktop
