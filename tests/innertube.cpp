#include "InnerTube.h"
#include <cassert>

int main(){
    using namespace yt;
    S id=L"abcdefghijk";
    assert(normalize(L"https://youtu.be/abcdefghijk?t=30")==id);
    assert(normalize(L"https://youtube.com/shorts/abcdefghijk")==id);
    auto player=feed(id,L"");
    assert(player.method==L"player"&&tj_valid(player.body().c_str()));
    auto search=feed(L"one \"two\"\n",L"shorts");
    assert(search.method==L"search"&&tj_valid(search.body().c_str()));
    assert(str(search.body().c_str(),L"query")==L"one \"two\"\n");
    assert(feed(L"UCabcdefghijklmnopqrstuv",L"").method==L"browse");
    assert(feed(L"PLabcdefghijk",L"").method==L"browse");
    P feedData=LR"({"contents":[{"videoRenderer":{"videoId":"abcdefghijk","title":{"runs":[{"text":"Some "},{"text":"video"}]}}},{"continuationItemRenderer":{"continuationEndpoint":{"continuationCommand":{"token":"more"}}}}]})";
    auto items=list(feedData);
    assert(tj_valid(items.c_str()));
    assert(str(tj_first(items.c_str()),L"title")==L"Some video");
    assert(continuation(feedData)==L"more");
    assert(list(L"[broken")==L"[]");
    auto vertical=list(LR"({"shortsLockupViewModel":{"entityId":"shorts-shelf-item-abcdefghijk","overlayMetadata":{"primaryText":{"content":"Short clip"}}}})",L"shorts");
    assert(str(tj_first(vertical.c_str()),L"id")==id);
    auto rows=comments(LR"({"commentEntityPayload":{"author":{"displayName":"Author"},"properties":{"content":{"content":"Hello"}}}})");
    assert(str(tj_first(rows.c_str()),L"text")==L"Hello");
    Sources media;
    media.parse(LR"({"videoDetails":{"videoId":"abcdefghijk","title":"Test","lengthSeconds":"12"},"streamingData":{"adaptiveFormats":[{"url":"https://v.googlevideo.com/video","mimeType":"video/mp4; avc1","height":360,"contentLength":"300000"},{"url":"https://a.googlevideo.com/sound","mimeType":"audio/mp4; mp4a","itag":140},{"url":"https://example.com/other","mimeType":"video/mp4; avc1","height":720}]}})");
    S picture,audio;
    assert(media.select(720,L"",picture,audio));
    assert(picture==L"https://v.googlevideo.com/video"&&audio==L"https://a.googlevideo.com/sound");
    assert(media.lengths.at(picture)==300000);
    assert(tj_valid(media.details.c_str()));
    assert(!googleVideo(L"https://x.googlevideo.com.evil.example/v"));
    assert(!googleVideo(L"https://x.googlevideo.com@evil.example/v"));
    media.parse(LR"({"playabilityStatus":{"reason":"Unavailable"}})");
    assert(!media.select(360,L"",picture,audio)&&media.error==L"Unavailable");
}
