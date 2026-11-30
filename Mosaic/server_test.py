import http.client
from functools import partial
from http.server import ThreadingHTTPServer
from pathlib import Path
import tempfile
import threading
import unittest

from server import Handler


class ServerTest(unittest.TestCase):
    def test_directory_get_and_restricted_put(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            projects = root / "projects"
            (projects / "one").mkdir(parents=True)
            (projects / "two").mkdir()
            (projects / "one/index.html").write_text("Game page")
            (root / "dist").mkdir()
            (root / "dist/index.html").write_text("Mosaic")
            server = ThreadingHTTPServer(("localhost", 0), partial(
                Handler, directory=str(root / "dist"), project_root=projects / "one"))
            thread = threading.Thread(target=server.serve_forever)
            thread.start()
            connection = http.client.HTTPConnection("localhost", server.server_port)
            try:
                def request(method, path, body=None):
                    connection.request(method, path, body)
                    response = connection.getresponse()
                    return response.status, response.read()
                self.assertEqual(request("GET", "/"), (200, b"Mosaic"))
                self.assertEqual(request("GET", "/projects/")[0], 404)
                self.assertEqual(request("GET", "/projects/two/level.json")[0], 404)
                self.assertEqual(request("PUT", "/projects/two/level.json", b"bad")[0], 403)
                self.assertEqual(request("GET", "/project/level.json")[0], 404)
                self.assertEqual(request("PUT", "/project/level.json", b'{"one":1}')[0], 204)
                listing_status, listing = request("GET", "/project/")
                self.assertEqual(listing_status, 200)
                self.assertIn(b'href="level.json"', listing)
                self.assertEqual(request("GET", "/project/index.html"), (200, b"Game page"))
                self.assertEqual(request("GET", "/project/level.json"), (200, b'{"one":1}'))
                for name in ["level1.json", "level2.json", "level10.json"]:
                    body = name.encode()
                    self.assertEqual(request("PUT", "/project/" + name, body)[0], 204)
                    self.assertEqual(request("GET", "/project/" + name), (200, body))
                self.assertEqual(request("GET", "/project/level.json"), (200, b'{"one":1}'))
                (projects / "one/level3.json").symlink_to(projects / "one/level2.json")
                self.assertEqual(request("PUT", "/project/level3.json", b"bad")[0], 403)
                self.assertEqual((projects / "one/level2.json").read_bytes(), b"level2.json")
                large_level = b" " * (16 * 1024 * 1024) + b'{"one":1}'
                self.assertEqual(request("PUT", "/project/level.json", large_level)[0], 204)
                self.assertEqual((projects / "one/level.json").read_bytes(), large_level)
                for path in ["/index.html", "/project/a.png", "/project/notes.json",
                             "/project/levelx.json", "/project/nested/level1.json", "/project/../level.json",
                             "/project/%2e%2e/level.json", "/projects/missing/level.json"]:
                    self.assertEqual(request("PUT", path, b"bad")[0], 403)
                (projects / "one/escape").symlink_to(root, target_is_directory=True)
                self.assertEqual(request("PUT", "/project/escape/level.json", b"bad")[0], 403)
                self.assertEqual(request("GET", "/project/escape/index.html")[0], 404)
                self.assertEqual(request("GET", "/project/%2e%2e/two/level.json")[0], 404)
                self.assertFalse((root / "level.json").exists())
                self.assertFalse((projects / "two/level.json").exists())
            finally:
                connection.close()
                server.shutdown()
                server.server_close()
                thread.join()


if __name__ == "__main__":
    unittest.main()
