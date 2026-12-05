import argparse
import json
import os
import subprocess
import threading
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path


class OllamaFixture(BaseHTTPRequestHandler):
    stage = 0
    failure = None
    source_sha = None
    code_mode = False

    def send_json(self, body, status=200, content_type="application/json"):
        wire = json.dumps(body).encode() + b"\n"
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(wire)))
        self.end_headers()
        self.wfile.write(wire)

    def do_GET(self):
        if self.path == "/api/tags":
            self.send_json({"models": [{"model": "forensics-fixture"}]})
        else:
            self.send_json({"error": "Unexpected catalogue request"}, 404)

    def do_POST(self):
        fixture = type(self)
        try:
            assert self.path == "/api/chat"
            payload = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            assert payload["model"] == "forensics-fixture"
            names = {tool["function"]["name"] for tool in payload["tools"]}
            expected = {"cy_tools_search", "cy_tools_describe", "cy_tools_call", "cy_resources_read", "cy_resources_grep"}
            if fixture.code_mode:
                expected.add("cy_tools_execute")
            assert names == expected
            messages = payload["messages"]
            assert all("images" not in item for item in messages)
            message = {"role": "assistant", "content": ""}

            tool = None
            if fixture.stage == 0:
                tool = {"name": "cy_tools_search", "arguments": {"view": "categories"}}
            elif fixture.stage == 1:
                groups = json.loads(messages[-1]["content"])
                assert groups["total_categories"] == 3 and groups["total_functions"] == 3
                tool = {"name": "cy_tools_search", "arguments": {"category": "forensics"}}
            elif fixture.stage == 2:
                found = json.loads(messages[-1]["content"])
                assert found["tools"][0]["name"] == "forensics.analyze_open_video"
                assert "inputSchema" not in found["tools"][0]
                tool = {"name": "cy_tools_describe", "arguments": {"name": "forensics.analyze_open_video"}}
            elif fixture.stage in (3, 6):
                described = json.loads(messages[-1]["content"])
                assert "inputSchema" in described
                operation = "forensics.analyze_open_video" if fixture.stage == 3 else "reports.get_open_report"
                arguments = {} if fixture.stage == 3 else {"detector": "org.cyvideolab.source_duration", "limit": 1}
                tool = {"name": "cy_tools_call", "arguments": {"name": operation, "arguments": arguments}}
                if fixture.code_mode:
                    code = (
                        "await tools.call('media.open_video_context', {}); "
                        "return await tools.call('forensics.analyze_open_video', {});"
                        if fixture.stage == 3 else
                        "return await tools.call('reports.get_open_report', input);"
                    )
                    tool = {"name": "cy_tools_execute", "arguments": {"code": code, "input": arguments}}
            elif fixture.stage == 5:
                assert messages[-1]["role"] == "user"
                tool = {"name": "cy_tools_describe", "arguments": {"name": "reports.get_open_report"}}
            elif fixture.stage in (4, 7):
                assert messages[-1]["role"] == "tool"
                report = json.loads(messages[-1]["content"])
                if fixture.code_mode:
                    assert report["calls"] == (2 if fixture.stage == 4 else 1)
                    report = report["result"]
                assert report["source"]["file_name"] == "cut.mp4"
                plugin = next(item for item in report["detectors"] if item["id"] == "org.cyvideolab.source_duration")
                assert plugin["status"] == "completed"
                assert abs(plugin["summary"][0]["value"] - 2.4) < 0.01
                if fixture.stage == 4:
                    assert len(report["detectors"]) == 5
                    fixture.source_sha = report["source"]["sha256"]
                    message["content"] = "Verified analysis. The container duration is 2.4 s."
                else:
                    assert len(report["detectors"]) == 1
                    assert report["source"]["sha256"] == fixture.source_sha
                    assert plugin["observations"][0]["start"]["seconds_from_start"] == 0
                    assert plugin["observations"][0]["start"]["timecode_from_start"] == "00:00.000"
                    message["content"] = "Verified explanation. The sample starts at 0 s."
            else:
                raise AssertionError("Unexpected additional turn")
            if tool:
                message["tool_calls"] = [{"type": "function", "function": tool}]

            fixture.stage += 1
            self.send_json({"message": message, "done": True, "done_reason": "stop"},
                           content_type="application/x-ndjson")
        except (AssertionError, ValueError, KeyError, StopIteration, IndexError) as error:
            fixture.failure = f"Stage {fixture.stage}: {error!r}"
            self.send_json({"error": "Chat fixture rejected the request"}, 400)

    def log_message(self, *_args):
        pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("app", type=Path)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("video", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--code-mode", action="store_true")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    OllamaFixture.code_mode = args.code_mode
    config = args.output.resolve() / "ai.json"
    config.write_text(json.dumps({"code_mode": args.code_mode}), encoding="utf-8")
    capture = args.output / "chat.bmp"
    capture.unlink(missing_ok=True)
    with HTTPServer(("127.0.0.1", 0), OllamaFixture) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            status = subprocess.run(
                [str(args.app.resolve()), str(args.video.resolve()), "--fr", "--all-observations",
                 "--no-plugin-folder", "--profile", str(args.output / "profile"),
                 "--plugin", str(args.plugin.resolve()), "--model-cache", str(args.output / "models"),
                 "--exercise-chat-output", str(args.output / "chat-result.json"),
                 "--exercise-chat", f"http://127.0.0.1:{server.server_port}", "--capture", str(capture)],
                env={**os.environ, "SDL_VIDEO_DRIVER": "dummy", "SDL_RENDER_DRIVER": "software",
                     "CYVIDEOLAB_AI_CONFIG": str(config)},
                timeout=37,
                check=False,
            ).returncode
        finally:
            server.shutdown()
            thread.join()
    if OllamaFixture.failure or status or OllamaFixture.stage != 8 or not capture.is_file():
        result = args.output / "chat-result.json"
        details = json.loads(result.read_text(encoding="utf-8"))["error"] if result.is_file() else "No app result"
        raise RuntimeError(
            f"Chat smoke test failed (exit {status}, stage {OllamaFixture.stage}): {OllamaFixture.failure}; {details}"
        )


if __name__ == "__main__":
    main()
