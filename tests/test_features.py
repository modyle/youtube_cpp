import io
import json
import tempfile
import threading
import unittest
from unittest.mock import Mock, patch

import account
import bridge
import catalog
import streams

VIDEO = "abcdefghijk"
CHANNEL = "UC" + "a" * 22


class CatalogTests(unittest.TestCase):
    def test_links(self):
        for url in ("https://youtu.be/" + VIDEO + "?t=30", "https://youtube.com/shorts/" + VIDEO,
                    "https://www.youtube.com/watch?v=" + VIDEO):
            self.assertEqual(catalog.normalize(url), VIDEO)
        self.assertEqual(catalog.normalize("https://youtube.com/playlist?list=PLabcdefghij"), "PLabcdefghij")
        self.assertEqual(catalog.normalize("https://example.com/a"), "https://example.com/a")

    @patch("catalog.extract")
    def test_channel(self, extract):
        extract.return_value = {"entries": [{"id": VIDEO}, {"id": VIDEO}], "channel_id": CHANNEL,
                                "channel": "Test"}
        result = catalog.search(CHANNEL, 1)
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]["channel"], CHANNEL)
        self.assertEqual(extract.call_args.kwargs["playliststart"], 13)
        self.assertTrue(extract.call_args.args[0].endswith(CHANNEL + "/videos"))

    @patch("catalog.urlopen")
    def test_short(self, upstream):
        lockup = dict(entityId="shorts-shelf-item-" + VIDEO, overlayMetadata={"primaryText": {"content": "Test"}})
        upstream.return_value = io.BytesIO(json.dumps({"shortsLockupViewModel": lockup}).encode())
        self.assertEqual(catalog.search("Кино", 0, "shorts")[0]["id"], VIDEO)

    @patch("catalog.metadata")
    @patch("catalog.urlopen")
    def test_captions(self, upstream, metadata):
        metadata.return_value = {"subtitles": {"en": [{"ext": "json3", "url": "https://example.org/cc"}]}}
        upstream.return_value = io.BytesIO(b'{"events":[{"tStartMs":250,"dDurationMs":500,"segs":[{"utf8":"Hi"}]}]}')
        self.assertEqual(catalog.captions(VIDEO, "en"), [{"at": "250", "end": "750", "text": "Hi"}])

    @patch("catalog.metadata")
    def test_thumbnail_and_chapters(self, metadata):
        metadata.return_value = dict(id=VIDEO, chapters=[dict(title="Intro", start_time=15)],
                                     formats=[dict(format_id="sb1", rows=5, columns=5, fps=0.25, fragments=[{}])])
        data = catalog.details(VIDEO)
        self.assertEqual(data["fps"], "25000")
        self.assertEqual(data["chapters"][0]["at"], "15")

    def test_input_validation(self):
        for path, args in [("/search", {"q": ["music"], "page": ["-1"]}),
                           ("/details", {"id": ["../../x"]}), ("/channel", {"q": [VIDEO]})]:
            with self.assertRaises(ValueError):
                bridge.api(path, args)


class MediaTests(unittest.TestCase):
    @patch("streams.FFMPEG", "ffmpeg")
    @patch("catalog.metadata")
    def test_quality_and_audio(self, metadata):
        metadata.return_value = dict(duration=30, formats=[
            dict(height=360, ext="mp4", protocol="https", vcodec="avc1", acodec="aac", url="progressive"),
            dict(height=720, ext="mp4", protocol="https", vcodec="avc1", acodec="none", url="video"),
            dict(ext="m4a", protocol="https", vcodec="none", language="ru", url="audio")])
        self.assertEqual(bridge.resolve(VIDEO)[0], "progressive")
        self.assertEqual(bridge.resolve(VIDEO, "720", "ru")[1][1][1]["url"], "audio")
        with self.assertRaises(ValueError):
            bridge.resolve(VIDEO, "720", "../")

    def test_cached_ranges(self):
        with tempfile.TemporaryFile() as f:
            f.write(b"abcdefghij")
            f.flush()
            for request, expected in (("bytes=2-4", b"cde"), ("bytes=-3", b"hij"), ("bytes=6-", b"ghij")):
                h = Mock(headers={"Range": request}, wfile=io.BytesIO())
                streams.send_file(h, f, False)
                h.send_response.assert_called_once_with(206)
                self.assertEqual(h.wfile.getvalue(), expected)
            h = Mock(headers={"Range": "bytes=510-"})
            streams.send_file(h, f, False)
            h.send_error.assert_called_once_with(416)


class AccountTests(unittest.TestCase):
    def setUp(self):
        self.client = account.Account.__new__(account.Account)
        self.client.lock = threading.Lock()
        self.client.token = "code"
        self.client.call = Mock(return_value={})

    def test_reject_unknown_device(self):
        with self.assertRaises(PermissionError):
            self.client.handle("op=rate&id=abcdefghijk&value=like")
        self.client.call.assert_not_called()

    def test_rating(self):
        self.client.handle("op=rate&id=abcdefghijk&value=like&token=code")
        self.client.call.assert_called_once_with("videos/rate", "POST", id=VIDEO, rating="like")

    def test_comment(self):
        self.client.handle("op=comment&id=abcdefghijk&value=hello%26world&token=code")
        item = self.client.call.call_args.args[2]["snippet"]
        self.assertEqual(item["topLevelComment"]["snippet"]["textOriginal"], "hello&world")

    def test_invalid_operation(self):
        with self.assertRaises(ValueError):
            self.client.execute("delete", VIDEO, "")
        self.client.call.assert_not_called()

