import io
import json
import threading
import unittest
from unittest.mock import patch
from urllib.error import HTTPError
from urllib.request import Request, urlopen

import bridge


class ServerTests(unittest.TestCase):
    def setUp(self):
        server = bridge.ThreadingHTTPServer(("127.0.0.1", 0), bridge.Handler)
        self.base = "http://127.0.0.1:%s" % server.server_port
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)

    @patch("catalog.extract")
    def test_search(self, extract):
        extract.return_value = {"entries": [None, {"id": "../"}, {"id": "abcdefghijk", "title": "Кино"}]}
        with urlopen(self.base + "/search?q=a%26b") as response:
            rows = json.load(response)
            self.assertEqual([(r["id"], r["title"]) for r in rows], [("abcdefghijk", "Кино")])
        extract.assert_called_once_with("ytsearch12:a&b", True, playliststart=1, playlistend=12)

    def test_invalid_video(self):
        with self.assertRaises(HTTPError) as error:
            urlopen(self.base + "/media/invalid")
        self.assertEqual(error.exception.code, 400)

    @patch("bridge.resolve", return_value=("https://example.org/video", {}))
    @patch("bridge.urlopen")
    def test_range(self, upstream, resolve):
        data = io.BytesIO(b"mp42")
        data.status = 206
        data.headers = {"Content-Length": "4", "Content-Range": "bytes 8-11/123"}
        upstream.return_value = data
        request = Request(self.base + "/media/abcdefghijk", headers={"Range": "bytes=8-11"})
        with urlopen(request) as response:
            self.assertEqual(response.status, 206)
            self.assertEqual(response.headers["Content-Range"], "bytes 8-11/123")
            self.assertEqual(response.read(), b"mp42")
        self.assertEqual(upstream.call_args.args[0].get_header("Range"), "bytes=8-11")

