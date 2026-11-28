"""Exercise the actual desktop adapter against an isolated local CyModelHub service."""

from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import threading
import time


class ModelSource(BaseHTTPRequestHandler):
    downloads = 0

    def do_GET(self):
        if self.path != "/install-test.bin":
            self.send_error(404)
            return
        payload = b"local-download-fixture"
        if self.headers.get("Range") == "bytes=0-0":
            self.send_response(206)
            self.send_header("Content-Range", f"bytes 0-0/{len(payload)}")
            payload = payload[:1]
        else:
            type(self).downloads += 1
            time.sleep(1.5)
            self.send_response(200)
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def log_message(self, *args):
        pass


def main():
    adapter, desktop, service = sys.argv[1:]
    with tempfile.TemporaryDirectory(prefix="cyvideolab-modelhub-") as scratch:
        root = Path(scratch)
        data = root / "data"
        env = dict(os.environ, CYMODELHUB_DATA=str(data), CYMODELHUB_SERVICE=service,
                   SDL_VIDEO_DRIVER="dummy", SDL_RENDER_DRIVER="software")
        flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
        with ThreadingHTTPServer(("127.0.0.1", 0), ModelSource) as source:
            thread = threading.Thread(target=source.serve_forever, daemon=True)
            thread.start()
            server = subprocess.Popen([service, "--data", str(data), "--port", "0", "--no-scan"],
                                      env=env, creationflags=flags)
            try:
                deadline = time.monotonic() + 12
                while not (data / "service.json").is_file():
                    if server.poll() is not None or time.monotonic() > deadline:
                        raise RuntimeError("Isolated CyModelHub did not start")
                    time.sleep(0.05)
                url = f"http://127.0.0.1:{source.server_port}"
                outcome = subprocess.run([adapter, str(root), url], env=env, timeout=55, creationflags=flags,
                                         capture_output=True, text=True)
                if outcome.returncode != 0:
                    raise RuntimeError(outcome.stdout + outcome.stderr)
                print(outcome.stdout, end="")
                if ModelSource.downloads != 1:
                    raise RuntimeError(f"Expected one full download, got {ModelSource.downloads}")
                for tag, app_env in (
                    ("connected", env),
                    ("unavailable", dict(env, CYMODELHUB_DATA=str(root / "offline"),
                                         CYMODELHUB_SERVICE=str(root / "missing-service"))),
                ):
                    capture = root / f"{tag}.bmp"
                    subprocess.run([desktop, "--profile", str(root / tag), "--page", "models", "--fr",
                                    "--no-plugin-folder", "--capture", str(capture)],
                                   env=app_env, check=True, timeout=35, creationflags=flags)
                    if not capture.is_file() or server.poll() is not None:
                        raise RuntimeError("Desktop did not render or stopped the isolated service")
            finally:
                if server.poll() is None:
                    server.terminate()
                    server.wait(timeout=10)
                source.shutdown()
                thread.join()


if __name__ == "__main__":
    main()
