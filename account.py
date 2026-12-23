"""Optional desktop OAuth session. Credentials live on the PC only."""
import secrets
import threading
from urllib.parse import parse_qs

from catalog import CHANNEL, VIDEO, cards


class Account:
    def __init__(self, client_file):
        from google_auth_oauthlib.flow import InstalledAppFlow
        from google.auth.transport.requests import AuthorizedSession
        flow = InstalledAppFlow.from_client_secrets_file(
            client_file, ["https://www.googleapis.com/auth/youtube.force-ssl"])
        self.session = AuthorizedSession(flow.run_local_server(host="127.0.0.1", port=0))
        self.lock = threading.Lock()
        self.token = secrets.token_hex(12)

    def call(self, endpoint, method="GET", body=None, **params):
        response = self.session.request(method, "https://www.googleapis.com/youtube/v3/" + endpoint,
                                        params=params, json=body, timeout=20)
        response.raise_for_status()
        return response.json() if response.content else {}

    def handle(self, payload):
        args = parse_qs(payload)
        field = lambda key: args.get(key, [""])[0]
        if not secrets.compare_digest(field("token").encode(), self.token.encode()):
            raise PermissionError()
        with self.lock:
            return self.execute(field("op"), field("id"), field("value"))

    def execute(self, op, key, value):
        if op == "profile":
            me = self.call("channels", part="snippet", mine="true")["items"][0]
            return dict(name=me["snippet"]["title"], id=me["id"])
        if op in ("subscriptions", "playlists"):
            result = self.call(op, part="snippet", mine="true", maxResults=50)
            return [dict(name=r["snippet"]["title"],
                         id=r["snippet"]["resourceId"]["channelId"] if op == "subscriptions" else r["id"])
                    for r in result["items"]]
        if op == "liked":
            result = self.call("videos", part="snippet", myRating="like", maxResults=24)
            return list(cards(dict(id=r["id"], title=r["snippet"]["title"],
                                   channel=r["snippet"]["channelTitle"]) for r in result["items"]))
        if op == "playlist" and value.strip():
            result = self.call("playlists", "POST", {"snippet": {"title": value[:100]},
                                                    "status": {"privacyStatus": "private"}},
                               part="snippet,status")
            return dict(id=result["id"])
        if op == "follow" and CHANNEL.fullmatch(key):
            resource = dict(kind="youtube#channel", channelId=key)
            self.call("subscriptions", "POST", dict(snippet=dict(resourceId=resource)), part="snippet")
            return {}
        if op == "unfollow" and CHANNEL.fullmatch(key):
            entries = self.call("subscriptions", part="id", mine="true", forChannelId=key)["items"]
            for entry in entries:
                self.call("subscriptions", "DELETE", id=entry["id"])
            return {}
        if not VIDEO.fullmatch(key):
            raise ValueError()
        if op == "rate" and value in ("like", "dislike", "none"):
            self.call("videos/rate", "POST", id=key, rating=value)
        elif op == "comment" and value.strip():
            text = dict(snippet=dict(textOriginal=value[:1000]))
            self.call("commentThreads", "POST", dict(snippet=dict(videoId=key, topLevelComment=text)),
                      part="snippet")
        elif op == "add" and value:
            item = dict(kind="youtube#video", videoId=key)
            self.call("playlistItems", "POST", dict(snippet=dict(playlistId=value, resourceId=item)),
                      part="snippet")
        elif op in ("chat", "send"):
            info = self.call("videos", part="liveStreamingDetails", id=key)["items"][0]
            chat = info["liveStreamingDetails"]["activeLiveChatId"]
            if op == "chat":
                rows = self.call("liveChat/messages", part="authorDetails,snippet", liveChatId=chat)
                return [dict(author=m["authorDetails"]["displayName"], text=m["snippet"].get("displayMessage", ""))
                        for m in rows["items"][-30:]]
            if not value.strip():
                raise ValueError()
            message = dict(liveChatId=chat, type="textMessageEvent",
                           textMessageDetails=dict(messageText=value[:200]))
            self.call("liveChat/messages", "POST", dict(snippet=message), part="snippet")
        else:
            raise ValueError()
        return {}

