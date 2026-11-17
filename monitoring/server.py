"""Loopback-only monitor; Python standard library, no packages required."""

import argparse
import json
import os
from pathlib import Path
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import webbrowser
from urllib.request import urlopen


def open_browser(url):
    if os.name == "nt":
        try:
            # Use Windows' HTTP association instead of relying on Python browser discovery.
            os.startfile(url)
            return
        except OSError:
            pass
    if not webbrowser.open_new(url):
        print(f"브라우저 주소를 직접 열어 주세요: {url}", flush=True)


ROOT = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description="산그늘 로컬 모니터")
    parser.add_argument("--port", type=int, default=8899)
    parser.add_argument("--no-browser", action="store_true")
    parser.add_argument("--state", type=Path, default=Path(os.environ.get("LOCALAPPDATA", "")) / "SimpleGame" / "Monitoring" / "state.json")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("포트는 1~65535 범위로 지정하세요.")

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_args):
            pass

        def respond(self, status, content_type, body):
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.end_headers()
            try:
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):
                pass

        def do_GET(self):
            route = self.path.split("?", 1)[0]
            if route == "/api/health":
                self.respond(200, "application/json; charset=utf-8", b'{"service":"sangeuneul_monitor","version":1}')
                return
            if route == "/api/state":
                try:
                    # Close immediately: the game atomically replaces this file each second.
                    raw = args.state.read_bytes()
                    snapshot = json.loads(raw)
                    if not isinstance(snapshot, dict) or snapshot.get("schema_version") != 1 or snapshot.get("message_type") != "world_snapshot":
                        raise ValueError("지원하지 않는 게임 상태 형식")
                    self.respond(200, "application/json; charset=utf-8", raw)
                except (OSError, ValueError) as error:
                    body = json.dumps({"error": "게임 상태 대기 중", "detail": str(error)}, ensure_ascii=False).encode("utf-8")
                    self.respond(503, "application/json; charset=utf-8", body)
                return

            files = {"/": "index.html", "/index.html": "index.html", "/dashboard.js": "dashboard.js", "/style.css": "style.css"}
            types = {"index.html": "text/html", "dashboard.js": "text/javascript", "style.css": "text/css"}
            filename = files.get(route)
            if filename is None:
                self.respond(404, "text/plain; charset=utf-8", b"Not found")
                return
            try:
                self.respond(200, types[filename] + "; charset=utf-8", (ROOT / filename).read_bytes())
            except OSError:
                self.respond(500, "text/plain; charset=utf-8", b"Dashboard file missing")

    try:
        server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    except OSError as error:
        url = f"http://127.0.0.1:{args.port}/"
        try:
            with urlopen(url + "api/health", timeout=2) as response:
                health = json.load(response)
            if isinstance(health, dict) and health.get("service") == "sangeuneul_monitor":
                if not args.no_browser:
                    open_browser(url)
                print(f"기존 모니터 서버 연결: {url}")
                return
        except (OSError, ValueError):
            pass
        print(f"서버를 시작할 수 없습니다: {error}\n다른 포트는 --port 8900으로 지정하세요.")
        return
    server.daemon_threads = True
    url = f"http://127.0.0.1:{server.server_port}/"
    print(f"산그늘 모니터: {url}\n상태 파일: {args.state}\n종료: Ctrl+C")
    if not args.no_browser:
        open_browser(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
