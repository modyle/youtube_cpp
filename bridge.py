"""Optional PC companion. Bind only to a trusted LAN address."""
import argparse
import json
import re
import shutil
import ssl
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit
from urllib.request import Request, urlopen


import catalog
import streams
from catalog import VIDEO


def resolve(video, quality="", audio=""):
    info = catalog.metadata(video)
    if audio and not re.fullmatch(r"[a-zA-Z0-9_-]{1,32}", audio):
        raise ValueError("Invalid language")
    formats = [] if audio else catalog.compatible(info)
    if quality and quality.isdigit():
        available = {str(f.get("height")) for f in formats} | set(streams.options(info, audio))
        if available and quality not in available:
            quality = min(available, key=lambda x: abs(int(x)-int(quality)))
    if quality:
        formats = [f for f in formats if str(f.get("height")) == quality]
    if not formats:
        choices = streams.options(info, audio)
        if not choices:
            raise ValueError("No compatible stream")
        if not quality:
            quality = min(choices, key=lambda x: abs(int(x)-360))
        if quality not in choices:
            raise ValueError("Unavailable quality")
        return None, (quality, choices[quality])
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
    if path == "/channel" and catalog.CHANNEL.fullmatch(query):
        return catalog.channel_page(query)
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
            sheet = re.fullmatch(r"/story/([\w-]{11})/(\d{1,4})", request.path, re.ASCII)
            if sheet:
                fragments = catalog.storyboard(catalog.metadata(sheet[1])).get("fragments", [])
                index = int(sheet[2])
                if index >= len(fragments):
                    return self.send_error(404)
                return self.forward(fragments[index]["url"], {}, "image/jpeg", head)
            artwork = re.fullmatch(r"/(avatar|banner)/(UC[\w-]{22})", request.path, re.ASCII)
            if artwork:
                image = catalog.artwork(artwork[2], artwork[1])
                return self.forward(image, {}, "image/jpeg", head)
            if match:
                kind, video = match.groups()
                if kind == "thumb":
                    return self.forward("https://i.ytimg.com/vi/" + video + "/mqdefault.jpg",
                                        {}, "image/jpeg", head)
                quality = parse_qs(request.query).get("quality", [""])[0]
                audio = parse_qs(request.query).get("audio", [""])[0]
                url, headers = resolve(video, quality, audio)
                if url:
                    return self.forward(url, headers, "video/mp4", head)
                quality, inputs = headers
                if len(inputs) == 1:
                    if "download" in parse_qs(request.query):
                        return self.send_error(409)
                    return streams.live(self, inputs, head)
                try:
                    with streams.cached(video, quality + "-" + audio, inputs) as source:
                        return streams.send_file(self, source, head)
                except (OSError, ValueError, streams.subprocess.SubprocessError) as error:
                    if isinstance(error, (BrokenPipeError, ConnectionResetError)):
                        raise
                    fallback = catalog.compatible(catalog.metadata(video))
                    if not fallback or audio:
                        raise
                    self.log_error("Remux unavailable, using progressive MP4")
                    return self.forward(fallback[-1]["url"], fallback[-1].get("http_headers", {}), "video/mp4", head)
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

    def do_POST(self):
        account = getattr(self.server, "account", None)
        if self.path != "/account" or not account or not isinstance(self.connection, ssl.SSLSocket):
            return self.send_error(403)
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= 16384:
                return self.send_error(400)
            data = json.dumps(account.handle(self.rfile.read(size).decode())).encode()
        except PermissionError:
            return self.send_error(403)
        except ValueError:
            return self.send_error(400)
        except Exception:
            return self.send_error(502)
        self.send_response(200)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self.serve()

    def do_HEAD(self):
        self.serve(True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--cert")
    parser.add_argument("--key")
    parser.add_argument("--oauth")
    args = parser.parse_args()
    if args.oauth and not (args.cert and args.key):
        parser.error("--oauth requires --cert and --key")
    server = ThreadingHTTPServer((args.bind, args.port), Handler)
    if args.cert:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(args.cert, args.key)
        server.socket = context.wrap_socket(server.socket, server_side=True)
    if args.oauth:
        from account import Account
        server.account = Account(args.oauth)
        print("Phone pairing code:", server.account.token)
    server.serve_forever()

