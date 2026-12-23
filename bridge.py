"""Optional PC companion. Bind only to a trusted LAN address."""
import argparse
import json
import re
import shutil
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit
from urllib.request import Request, urlopen


import catalog
from catalog import VIDEO


def resolve(video, quality=""):
    info = catalog.metadata(video)
    formats = catalog.compatible(info)
    if quality:
        formats = [f for f in formats if str(f.get("height")) == quality]
    if not formats:
        raise ValueError("No compatible stream")
    fmt = formats[-1]
    return fmt["url"], fmt.get("http_headers") or info.get("http_headers", {})


def api(path, args):
    query = args.get("q", [""])[0].strip()
    if path == "/search" and 0 < len(query) <= 150:
        page = int(args.get("page", ["0"])[0])
        if 0 <= page <= 20:
            return catalog.search(query, page, args.get("sort", [""])[0])
    if path == "/subscriptions" and len(query) <= 500:
        return catalog.subscriptions(query)
    if path == "/home":
        return catalog.web_cards(catalog.YT)[:12] or catalog.search("популярное сегодня")
    video = args.get("id", [""])[0]
    if VIDEO.fullmatch(video):
        if path == "/details":
            return catalog.details(video)
        if path == "/comments":
            return catalog.comments(video)
        if path == "/related":
            return catalog.related(video)
        if path == "/captions":
            return catalog.captions(video, args.get("lang", [""])[0])
        if path in ("/skip", "/dislikes"):
            return catalog.external(video, path[1:])
    raise ValueError("Unknown request")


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
                quality = parse_qs(request.query).get("quality", [""])[0]
                url, headers = resolve(video, quality)
                return self.forward(url, headers, "video/mp4", head)
            data = json.dumps(api(request.path, parse_qs(request.query))).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            if not head:
                self.wfile.write(data)
        except ValueError:
            self.send_error(400)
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

