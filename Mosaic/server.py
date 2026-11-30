"""Serve Mosaic and one project directory, with PUT for project level files."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import os
import re
import tempfile
from urllib.parse import unquote, urlsplit


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *args, project_root, **kwargs):
        self.project_root = Path(project_root).resolve()
        super().__init__(*args, **kwargs)

    def translate_path(self, path):
        name = unquote(urlsplit(path).path)
        if name == "/project" or name.startswith("/project/"):
            target = (self.project_root / name.removeprefix("/project").lstrip("/")).resolve()
            if target.is_relative_to(self.project_root):
                return str(target)
            return str(self.project_root / ".invalid-path")
        return super().translate_path(path)

    def send_head(self):
        # Mosaic needs listings even when a project's game build includes index.html.
        path = unquote(urlsplit(self.path).path)
        if path.startswith("/project/") and path.endswith("/"):
            directory = self.translate_path(self.path)
            if Path(directory).is_dir():
                return self.list_directory(directory)
        return super().send_head()

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def do_PUT(self):
        parts = unquote(urlsplit(self.path).path).split("/")
        target = (self.project_root / "/".join(parts[2:])).resolve()
        if (len(parts) != 3 or parts[1] != "project"
                or not re.fullmatch(r"level[0-9]*\.json", parts[2]) or not target.is_relative_to(self.project_root)
                or not target.parent.is_dir()
                or target != self.project_root / parts[2]):
            self.send_error(403, "Only project level.json or numbered level files may be written")
            return
        try:
            length = int(self.headers.get("Content-Length", "-1"))
        except ValueError:
            length = -1
        if length < 0:
            self.send_error(400, "Expected nonnegative Content-Length")
            return
        temporary = None
        try:
            with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as output:
                temporary = output.name
                remaining = length
                while remaining:
                    chunk = self.rfile.read(min(remaining, 65536))
                    if not chunk:
                        raise OSError("Incomplete request body")
                    output.write(chunk)
                    remaining -= len(chunk)
            os.replace(temporary, target)
            self.send_response(204)
            self.end_headers()
        except OSError as error:
            self.send_error(500, str(error))
        finally:
            if temporary and os.path.exists(temporary):
                os.unlink(temporary)


def main():
    root = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project-root", type=Path, default=root.parent / "projects/GraveyardShift")
    parser.add_argument("--port", type=int, default=8001)
    args = parser.parse_args()
    if not args.project_root.is_dir():
        parser.error(f"Project directory does not exist: {args.project_root}")
    handler = partial(Handler, directory=str(root / "build/dist"), project_root=args.project_root)
    print(f"Mosaic: http://localhost:{args.port}/", flush=True)
    ThreadingHTTPServer(("localhost", args.port), handler).serve_forever()


if __name__ == "__main__":
    main()
