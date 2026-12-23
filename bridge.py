"""Optional PC companion. Bind only to a trusted LAN address."""
import argparse
import json
import re
import shutil
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit
from urllib.request import Request, urlopen

from yt_dlp import YoutubeDL

VIDEO = re.compile(r"[\w-]{11}", re.ASCII)
lock = threading.Lock()
streams = {}


def extract(target, flat):
    with YoutubeDL(dict(quiet=True, extract_flat=flat, noplaylist=True,
                        socket_timeout=12, retries=1, cachedir=False,
                        format="b[ext=mp4][protocol=https][vcodec^=avc1]")) as ydl:
        return ydl.extract_info(target, download=False)


def search(query):
    if VIDEO.fullmatch(query):
        entries = [extract("https://www.youtube.com/watch?v=" + query, False)]
    else:
        entries = extract("ytsearch12:" + query, True)["entries"]
    return [dict(id=e["id"], title=e.get("title") or e["id"],
                 author=e.get("channel") or e.get("uploader") or "")
            for e in entries if e and VIDEO.fullmatch(e.get("id", ""))]


def resolve(video):
    with lock:
        now = time.monotonic()
        if video in streams and streams[video][0] > now:
            return streams[video][1:]
        info = extract("https://www.youtube.com/watch?v=" + video, False)
        if len(streams) >= 64:
            del streams[next(iter(streams))]
        streams[video] = now + 900, info["url"], info["http_headers"]
        return streams[video][1:]


class Handler(BaseHTTPRequestHandler):
    def forward(self, url, headers, mime, head):
        headers = dict(headers)
        requested = self.headers.get("Range")
        if requested:
            if not re.fullmatch(r"bytes=\d*-\d*", requested):
                return self.send_error(416)
            headers["Range"] = requested
        with urlopen(Request(url, headers=headers), timeout=25) as source:
            self.send_response(source.status)
            self.send_header("Content-Type", mime)
            for key in ("Content-Range", "Content-Length", "Accept-Ranges"):
                if key in source.headers:
                    self.send_header(key, source.headers[key])
            self.end_headers()
            if not head:
                shutil.copyfileobj(source, self.wfile, 65536)

    def serve(self, head=False):
        request = urlsplit(self.path)
        match = re.fullmatch(r"/(thumb|media)/([\w-]{11})", request.path, re.ASCII)
        try:
            if match:
                kind, video = match.groups()
                if kind == "thumb":
                    return self.forward("https://i.ytimg.com/vi/" + video + "/mqdefault.jpg",
                                        {}, "image/jpeg", head)
                url, headers = resolve(video)
                return self.forward(url, headers, "video/mp4", head)
            query = parse_qs(request.query).get("q", [""])[0].strip()
            if request.path != "/search" or not 0 < len(query) <= 150:
                return self.send_error(400)
            data = json.dumps(search(query)).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            if not head:
                self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass
        except Exception as exc:
            self.log_error("%s", type(exc).__name__)
            self.send_error(502)

    def do_GET(self):
        self.serve()

    def do_HEAD(self):
        self.serve(True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    ThreadingHTTPServer((args.bind, args.port), Handler).serve_forever()
