from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

REPOSITORY_ROOT = Path(__file__).resolve().parent
PROJECT_ROOT = REPOSITORY_ROOT / "projects" / "GraveyardShift"

class Handler(SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()

ThreadingHTTPServer(("localhost", 8000), partial(Handler, directory=PROJECT_ROOT)).serve_forever()
