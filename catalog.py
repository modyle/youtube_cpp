"""YouTube catalog and stream metadata for the phone bridge."""
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
import json
from urllib.request import Request
import re
import time
import streams
from urllib.parse import parse_qs, quote, urlsplit
from urllib.request import urlopen

from yt_dlp import YoutubeDL

VIDEO = re.compile(r"[\w-]{11}", re.ASCII)
CHANNEL = re.compile(r"UC[\w-]{22}", re.ASCII)
PLAYLIST = re.compile(r"(?:PL|UU|OLAK5uy_|RD|FL)[\w-]{10,90}", re.ASCII)
YT = "https://www.youtube.com/"
WATCH = YT + "watch?v="
POOL = ThreadPoolExecutor(max_workers=4)


def extract(target, flat, **options):
    config = dict(quiet=True, extract_flat=flat, noplaylist=False,
                  socket_timeout=12, retries=1, cachedir=False, playlistend=24,
                  skip_download=True, ignore_no_formats_error=True)
    config.update(options)
    with YoutubeDL(config) as ydl:
        return ydl.extract_info(target, download=False)


def clock(seconds):
    if not seconds:
        return ""
    minutes, s = divmod(int(seconds), 60)
    h, m = divmod(minutes, 60)
    return f"{h}:{m:02}:{s:02}" if h else f"{m}:{s:02}"


def cards(entries):
    seen = set()
    for e in entries:
        if not e or not VIDEO.fullmatch(e.get("id") or "") or e["id"] in seen:
            continue
        seen.add(e["id"])
        yield dict(id=e["id"], title=(e.get("title") or e["id"])[:200],
                   author=e.get("channel") or e.get("uploader") or "",
                   channel=e.get("channel_id") or "", duration=clock(e.get("duration")),
                   views=str(e.get("view_count") or ""), live="LIVE" if e.get("is_live") else "")


def web_cards(url, shorts=False):
    request = Request(url, headers={"User-Agent": "Mozilla/5.0", "Accept-Language": "ru,en;q=0.8"})
    with urlopen(request, timeout=12) as response:
        html = response.read(5000000).decode("utf-8", "replace")
    decoder = json.JSONDecoder()
    marker = '"shortsLockupViewModel":' if shorts else '"lockupViewModel":'
    rows = []
    for part in html.split(marker)[1:]:
        try:
            model, _ = decoder.raw_decode(part.lstrip())
            if shorts:
                video = model["entityId"][-11:]
                title = model["overlayMetadata"]["primaryText"]["content"]
                author = ""
            else:
                video = model["contentId"]
                data = model["metadata"]["lockupMetadataViewModel"]
                title = data["title"]["content"]
                author = data["metadata"]["contentMetadataViewModel"]["metadataRows"][0]["metadataParts"][0]["text"]["content"]
            rows.append(dict(id=video, title=title, channel=author))
        except (ValueError, KeyError, TypeError, IndexError):
            continue
    return list(cards(rows))


def related(video):
    rows = [r for r in web_cards(WATCH + video) if r["id"] != video]
    if not rows:
        info = metadata(video)
        rows = [r for r in search(info.get("title", "")[:100]) if r["id"] != video]
    return rows[:12]


@lru_cache(maxsize=32)
def channel_info(channel, bucket):
    return extract(YT + "channel/" + channel + "/videos", True, playlistend=1)


def channel_page(channel):
    info = channel_info(channel, int(time.time()/3600))
    return dict(name=info.get("channel") or info.get("title") or channel,
                followers=str(info.get("channel_follower_count") or ""),
                description=(info.get("description") or "")[:900])


def artwork(channel, kind):
    info = channel_info(channel, int(time.time()/3600))
    for image in info.get("thumbnails") or []:
        url = image.get("url", "")
        host = urlsplit(url).hostname
        if not url.startswith("https://") or host not in ("yt3.googleusercontent.com", "yt3.ggpht.com", "yt3.google.com"):
            continue
        w, h = image.get("width"), image.get("height")
        if w and h and (w > h*2) == (kind == "banner"):
            return url
    raise ValueError("No matching image")


def collections(query, sort):
    if sort == "playlists" and CHANNEL.fullmatch(query):
        target = YT + "channel/" + query + "/playlists"
    else:
        suffix = "EgIQAg%3D%3D" if sort == "channels" else "EgIQAw%3D%3D"
        target = YT + "results?search_query=" + quote(query) + "&sp=" + suffix
    rows = extract(target, True, playlistend=16).get("entries", [])
    return [dict(id=r["id"], title=r.get("title") or r.get("channel") or r["id"])
            for r in rows if r and (CHANNEL if sort == "channels" else PLAYLIST).fullmatch(r.get("id") or "")]


def normalize(query):
    parsed = urlsplit(query)
    if parsed.hostname in ("www.youtube.com", "youtube.com", "m.youtube.com", "youtu.be"):
        args = parse_qs(parsed.query)
        if "list" in args:
            return args["list"][0]
        if "v" in args:
            return args["v"][0]
        return parsed.path.rstrip("/").split("/")[-1]
    return query


def search(query, page=0, sort=""):
    query = normalize(query)
    if sort in ("channels", "playlists"):
        return collections(query, sort)
    if PLAYLIST.fullmatch(query):
        target = YT + "playlist?list=" + query
    elif CHANNEL.fullmatch(query) or re.fullmatch(r"@[\w.-]{3,30}", query):
        target = YT + ("" if query.startswith("@") else "channel/") + query
        target += "/" + (sort if sort in ("shorts", "streams") else "videos")
    elif VIDEO.fullmatch(query):
        return list(cards([metadata(query)]))
    elif sort in ("shorts", "live", "date", "views"):
        filters = {"shorts": "EgIQCQ%3D%3D", "live": "EgJAAQ%3D%3D",
                   "date": "CAI%3D", "views": "CAM%3D"}
        target = YT + "results?search_query=" + quote(query) + "&sp=" + filters[sort]
    else:
        target = f"ytsearch{12*(page+1)}:" + query
    if sort == "shorts" and "results?" in target:
        return web_cards(target, True)[12*page:12*(page+1)]
    result = extract(target, True, playliststart=12*page+1, playlistend=12*(page+1))
    entries = result.get("entries") or []
    for item in entries:
        if item and not item.get("channel_id") and CHANNEL.fullmatch(result.get("channel_id") or ""):
            item["channel_id"] = result["channel_id"]
            item["channel"] = result.get("channel")
    return list(cards(entries))


@lru_cache(maxsize=64)
def recent(channel, bucket):
    return search(channel)[:5]


def subscriptions(query):
    channels = list(dict.fromkeys(c for c in query.split(",") if CHANNEL.fullmatch(c)))[:20]
    results = [POOL.submit(recent, c, int(time.time()/600)) for c in channels]
    batches = []
    for result in results:
        try:
            batches.append(result.result())
        except Exception:
            continue
    return [batch[n] for n in range(5) for batch in batches if len(batch) > n][:36]


@lru_cache(maxsize=24)
def _metadata(video, bucket):
    return extract(WATCH + video, False)


def metadata(video):
    return _metadata(video, int(time.time()/600))


def compatible(info):
    return [f for f in info.get("formats", []) if f.get("protocol") == "https"
            and f.get("ext") == "mp4" and (f.get("vcodec") or "").startswith("avc1")
            and f.get("acodec") not in (None, "none") and f.get("url")]


def tracks(info):
    result = {}
    for kind in ("subtitles", "automatic_captions"):
        for language, formats in (info.get(kind) or {}).items():
            for fmt in formats:
                if fmt.get("ext") == "json3" and fmt.get("url"):
                    result.setdefault(language, fmt["url"])
    return result


def storyboard(info):
    return next((f for f in info.get("formats", []) if f.get("format_id") == "sb1"
                 and f.get("fragments") and f.get("columns") and f.get("rows")), {})


def details(video):
    info = metadata(video)
    row = next(cards([info]))
    langs = sorted(tracks(info), key=lambda x: (x not in ("ru", "en"), x))
    board = storyboard(info)
    row.update(seconds=str(int(info.get("duration") or 0)),
               fps=str(int((board.get("fps") or 0)*100000)),
               cols=str(board.get("columns") or 0), rows=str(board.get("rows") or 0),
               description=(info.get("description") or "")[:4500],
               likes=str(info.get("like_count") or ""), date=info.get("upload_date") or "",
               followers=str(info.get("channel_follower_count") or ""),
               comments=str(info.get("comment_count") or ""),
               chapters=[dict(title=c["title"], at=str(int(c["start_time"])))
                         for c in (info.get("chapters") or [])[:60]],
               languages=langs[:30],
               audio=sorted({f["language"] for f in streams.audio_formats(info) if f.get("language")}) if streams.FFMPEG else [],
               quality=sorted({str(f["height"]) for f in compatible(info) if f.get("height")} | set(streams.options(info)), key=int))
    return row


def captions(video, lang):
    url = tracks(metadata(video)).get(lang)
    if not url:
        return []
    with urlopen(url, timeout=12) as response:
        data = json.load(response)
    lines = []
    for e in data.get("events", []):
        text = "".join(s.get("utf8", "") for s in e.get("segs", [])).strip()
        if text:
            at = int(e["tStartMs"])
            lines.append(dict(at=str(at), end=str(at+int(e.get("dDurationMs", 3500))), text=text[:400]))
    return lines[:5000]


def comments(video):
    info = extract(WATCH + video, False, getcomments=True,
                   extractor_args={"youtube": {"max_comments": ["25,25,0,0,1"]}})
    return [dict(author=c.get("author") or "", text=(c.get("text") or "")[:1200],
                 likes=str(c.get("like_count") or 0)) for c in info.get("comments") or []]


def external(video, service):
    if service == "skip":
        url = "https://sponsor.ajay.app/api/skipSegments?videoID=" + video
        with urlopen(url, timeout=8) as response:
            return [dict(at=str(int(s["segment"][0]*1000)), end=str(int(s["segment"][1]*1000)))
                    for s in json.load(response) if s.get("category") == "sponsor"]
    with urlopen("https://returnyoutubedislikeapi.com/votes?videoId=" + video, timeout=8) as response:
        return dict(dislikes=str(json.load(response).get("dislikes", "")))

