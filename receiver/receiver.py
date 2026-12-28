from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import os

PORT = 8080
UPLOAD_PATH = "/api/telemetry/upload"
OUT_DIR = Path(__file__).resolve().parent / "logs"


class Handler(BaseHTTPRequestHandler):
    def do_POST(self):
        if self.path != UPLOAD_PATH:
            self.send_response(404)
            self.end_headers()
            return

        length = int(self.headers.get("Content-Length", 0))
        if length <= 0:
            self.send_response(400)
            self.end_headers()
            return

        raw_name = self.headers.get("X-Filename") or "log.csv"
        name = os.path.basename(raw_name.replace("\\", "/")) or "log.csv"
        if not name.lower().endswith(".csv"):
            name += ".csv"

        OUT_DIR.mkdir(parents=True, exist_ok=True)
        dest = OUT_DIR / name
        stem = dest.stem
        i = 1
        while dest.exists():
            dest = OUT_DIR / f"{stem}_{i}.csv"
            i += 1

        remaining = length
        with open(dest, "wb") as f:
            while remaining > 0:
                chunk = self.rfile.read(min(65536, remaining))
                if not chunk:
                    break
                f.write(chunk)
                remaining -= len(chunk)

        if remaining > 0:
            dest.unlink(missing_ok=True)
            self.send_response(400)
            self.end_headers()
            return

        print(f"Salvato {dest.name} ({length} byte)", flush=True)
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b"OK")


if __name__ == "__main__":
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    print(f"In ascolto su http://0.0.0.0:{PORT}{UPLOAD_PATH} -> {OUT_DIR}", flush=True)
    HTTPServer(("0.0.0.0", PORT), Handler).serve_forever()
