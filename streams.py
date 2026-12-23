"""MP4 remuxing for adaptive and live formats. No re-encoding."""
from contextlib import contextmanager
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import threading
from urllib.request import Request, urlopen
from concurrent.futures import ThreadPoolExecutor

FFMPEG = shutil.which("ffmpeg")
CACHE = tempfile.TemporaryDirectory(prefix="tube-mux-")
LOCK = threading.Lock()
LIVE = threading.BoundedSemaphore(2)


def audio_formats(info):
    return [f for f in info.get("formats", []) if f.get("protocol") == "https"
             and f.get("ext") == "m4a" and f.get("vcodec") == "none"]


def options(info, language=""):
    audio = [f for f in audio_formats(info) if not language or f.get("language") == language]
    result = {}
    if not FFMPEG:
        return result
    for fmt in info.get("formats", []):
        height = fmt.get("height")
        if not height or height > 1080 or not (fmt.get("vcodec") or "").startswith("avc1"):
            continue
        if info.get("is_live") and fmt.get("protocol") in ("m3u8", "m3u8_native"):
            result[str(height)] = [fmt]
        elif audio and fmt.get("acodec") == "none" and fmt.get("protocol") == "https":
            if 0 < (info.get("duration") or 0) <= 3600:
                result[str(height)] = [fmt, audio[-1]]
    return result


def command(inputs):
    args = [FFMPEG, "-hide_banner", "-nostdin", "-loglevel", "error", "-y"]
    for fmt in inputs:
        if not fmt["url"].startswith("https://"):
            raise ValueError("Invalid input URL")
        ua = fmt.get("http_headers", {}).get("User-Agent", "Mozilla/5.0")
        args += ["-protocol_whitelist", "https,tls,tcp,crypto", "-rw_timeout", "15000000",
                 "-user_agent", ua, "-i", fmt["url"]]
    return args + ["-map", "0:v:0", "-map", f"{len(inputs)-1}:a:0", "-c", "copy"]


def fetch(fmt, target):
    size = fmt.get("filesize") or 0
    limit = 768 * 1024 * 1024
    if size > limit:
        raise ValueError("Track is too large")
    with target.open("wb") as file:
        while not size or file.tell() < size:
            offset = file.tell()
            headers = dict(fmt.get("http_headers") or {})
            headers["Range"] = f"bytes={offset}-{min(offset+4194303,(size or limit)-1)}"
            with urlopen(Request(fmt["url"], headers=headers), timeout=30) as response:
                if response.status == 206:
                    actual, total = response.headers["Content-Range"].split("/")
                    if not actual.startswith(f"bytes {offset}-"):
                        raise ValueError("Unexpected range")
                    size = int(total)
                elif offset == 0:
                    size = int(response.headers["Content-Length"])
                else:
                    raise ValueError("Server ignored range")
                if not 0 < size <= limit:
                    raise ValueError("Track is too large")
                while chunk := response.read(65536):
                    file.write(chunk)
                    if file.tell() > size:
                        raise ValueError("Track exceeds advertised size")
            if file.tell() == offset:
                raise IOError("Truncated track")


@contextmanager
def cached(video, quality, inputs):
    # The caller validates both the video ID and the selected height.
    with LOCK:
        directory = Path(CACHE.name)
        path = directory / f"{video}-{quality}.mp4"
        if not path.exists():
            files = sorted(directory.glob("*.mp4"), key=os.path.getmtime)
            for stale in files[:-2]:
                try:
                    stale.unlink()
                except OSError:
                    pass
            temp = path.with_suffix(".part")
            try:
                with tempfile.TemporaryDirectory(dir=directory) as work:
                    tracks = [Path(work) / name for name in ("video.mp4", "audio.m4a")]
                    with ThreadPoolExecutor(max_workers=2) as pool:
                        list(pool.map(fetch, inputs, tracks))
                    args = [FFMPEG, "-nostdin", "-loglevel", "error", "-y",
                            "-i", str(tracks[0]), "-i", str(tracks[1]),
                            "-map", "0:v:0", "-map", "1:a:0", "-c", "copy",
                            "-movflags", "+faststart", "-f", "mp4", str(temp)]
                    subprocess.run(args, timeout=180, check=True, stderr=subprocess.DEVNULL)
                temp.replace(path)
            finally:
                temp.unlink(missing_ok=True)
        source = path.open("rb")
    with source:
        yield source


def send_file(handler, source, head):
    size = os.fstat(source.fileno()).st_size
    start, end = 0, size - 1
    requested = handler.headers.get("Range")
    if requested:
        match = re.fullmatch(r"bytes=(\d*)-(\d*)", requested)
        if not match or not any(match.groups()):
            return handler.send_error(416)
        first, last = match.groups()
        if first:
            start = int(first)
            if last:
                end = min(end, int(last))
        else:
            start = max(0, size - int(last))
        if start > end:
            return handler.send_error(416)
    handler.send_response(206 if requested else 200)
    if requested:
        handler.send_header("Content-Range", f"bytes {start}-{end}/{size}")
    handler.send_header("Accept-Ranges", "bytes")
    handler.send_header("Content-Type", "video/mp4")
    handler.send_header("Content-Length", str(end-start+1))
    handler.end_headers()
    if not head:
        source.seek(start)
        while source.tell() <= end:
            chunk = source.read(min(65536, end-source.tell()+1))
            if not chunk:
                break
            handler.wfile.write(chunk)


def live(handler, inputs, head):
    if not LIVE.acquire(blocking=False):
        return handler.send_error(503)
    try:
        args = command(inputs) + ["-bsf:a", "aac_adtstoasc", "-movflags",
                                  "+frag_keyframe+empty_moov+default_base_moof", "-f", "mp4", "pipe:1"]
        handler.send_response(200)
        handler.send_header("Content-Type", "video/mp4")
        handler.send_header("Connection", "close")
        handler.end_headers()
        if head:
            return
        with subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as process:
            try:
                shutil.copyfileobj(process.stdout, handler.wfile, 32768)
            finally:
                process.kill()
    finally:
        LIVE.release()

