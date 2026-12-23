#pragma once
// No WinRT dependencies. The same translation code is exercised in desktop CI.
#include "TinyJson.h"
#include <string>
#include <vector>
#include <set>
#include <map>
#include <algorithm>
#include <cwchar>
#include <cstdlib>

namespace yt {
typedef const wchar_t* P;
typedef std::wstring S;
inline S quote(const S& text){
    S result=L"\"";
    for(auto c:text){
        if(c==L'"'||c==L'\\'){result+=L'\\';result+=c;}
        else if(c==L'\n')result+=L"\\n";
        else if(c==L'\r')result+=L"\\r";
        else if(c==L'\t')result+=L"\\t";
        else if(c>=32)result+=c;
    }
    return result+L"\"";
}
inline S read(P item){
    if(!item||*item!='"')return S();
    wchar_t scratch[512];
    int n=tj_string(item,scratch,512);
    if(n>=0)return S(scratch,n);
    std::vector<wchar_t> text(16384);
    n=tj_string(item,&text[0],16384);
    return n<0?S():S(&text[0],n);
}
inline S str(P obj,P name){return read(tj_field(obj,name));}
inline int number(P obj,P name){
    P p=tj_field(obj,name);
    return p?_wtoi(*p=='"'?p+1:p):0;
}
inline S text(P obj){
    S result=str(obj,L"simpleText");
    if(result.empty())result=str(obj,L"content");
    for(P r=tj_first(tj_field(obj,L"runs"));r;r=tj_next(r))result+=str(r,L"text");
    return result;
}
// Locate named renderer values in validated JSON without materializing the tree.
inline P find(P json,P key){
    if(!json)return nullptr;
    S needle=L"\""+S(key)+L"\"";
    while((json=wcsstr(json,needle.c_str()))!=nullptr){
        json+=needle.size();
        while(*json&&*json<=32)++json;
        if(*json!=':')continue;
        do{++json;}while(*json&&*json<=32);
        return json;
    }
    return nullptr;
}
inline void add(S& array,const S& value){
    if(!array.empty())array+=L",";
    array+=value;
}
inline S context(bool player=false,bool ios=false){
    if(ios)return L"{\"clientName\":\"IOS\",\"clientVersion\":\"20.10.4\",\"deviceModel\":\"iPhone16,2\",\"osName\":\"iPhone\",\"osVersion\":\"18.3.2.22D82\",\"hl\":\"ru\",\"gl\":\"US\"}";
    if(player)return L"{\"clientName\":\"ANDROID\",\"clientVersion\":\"20.10.38\",\"androidSdkVersion\":35,\"hl\":\"ru\",\"gl\":\"US\"}";
    return L"{\"clientName\":\"WEB\",\"clientVersion\":\"2.20260430.08.00\",\"hl\":\"ru\",\"gl\":\"US\"}";
}
struct Request {
    S method,fields;
    bool ios;
    Request(S name=S(),S body=S(),bool apple=false):method(name),fields(body),ios(apple){}
    S body()const{
        return L"{\"context\":{\"client\":"+context(method==L"player",ios)+L"},"+fields+L"}";
    }
};
inline Request video(P method,const S& id,bool apple=false){
    return Request(method,L"\"videoId\":"+quote(id),apple);
}
inline S normalize(S query){
    if(query.find(L"https://")!=0&&query.find(L"http://")!=0)return query;
    size_t start=query.find(L"://")+3,end=query.find('/',start);
    S host=query.substr(start,end-start);
    if(end==S::npos||(host!=L"youtu.be"&&host!=L"www.youtube.com"&&host!=L"youtube.com"&&host!=L"m.youtube.com"))return query;
    size_t list=query.find(L"list="),v=query.find(L"v=");
    start=list!=S::npos?list+5:v!=S::npos?v+2:query.rfind('/')+1;
    return query.substr(start,query.find_first_of(L"?&#",start)-start);
}
inline bool identifier(const S& value){
    return !value.empty()&&wcsspn(value.c_str(),L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==value.size();
}
inline Request feed(S query,S sort,S continuation=S()){
    query=normalize(query);
    bool channel=query.size()==24&&query.substr(0,2)==L"UC"&&identifier(query);
    bool playlist=identifier(query)&&query.size()>11&&(query.substr(0,2)==L"PL"||query.substr(0,2)==L"UU"||query.substr(0,7)==L"OLAK5uy");
    if(!continuation.empty())return Request(channel||playlist?L"browse":L"search",L"\"continuation\":"+quote(continuation));
    if(channel||playlist){
        S fields=L"\"browseId\":"+quote(playlist?L"VL"+query:query);
        if(channel){
            S params=sort==L"shorts"?L"EgZzaG9ydHPyBgUKA5oBAA%3D%3D":sort==L"streams"?L"EgdzdHJlYW1z8gYECgJ6AA%3D%3D":
                sort==L"playlists"?L"EglwbGF5bGlzdHPyBgQKAkIA":L"EgZ2aWRlb3PyBgQKAjoA";
            fields+=L",\"params\":"+quote(params);
        }
        return Request(L"browse",fields);
    }
    if(query.size()==11&&identifier(query)&&sort.empty())return video(L"player",query);
    S params=sort==L"shorts"?L"EgIQCQ%3D%3D":sort==L"date"?L"CAI%3D":sort==L"views"?L"CAM%3D":
        sort==L"live"?L"EgJAAQ%3D%3D":sort==L"channels"?L"EgIQAg%3D%3D":sort==L"playlists"?L"EgIQAw%3D%3D":L"";
    return Request(L"search",L"\"query\":"+quote(query)+(params.empty()?S():L",\"params\":"+quote(params)));
}
inline S card(S id,S title,S author,S channel,S duration,S views){
    return L"{\"id\":"+quote(id)+L",\"title\":"+quote(title.substr(0,240))+L",\"author\":"+quote(author)+
        L",\"channel\":"+quote(channel)+L",\"duration\":"+quote(duration)+L",\"views\":"+quote(views)+L"}";
}
inline S list(P json,const S& sort=S(),unsigned limit=24){
    if(!tj_valid(json))return L"[]";
    S rows;
    std::set<S> seen;
    bool channels=sort==L"channels",playlists=sort==L"playlists",shorts=sort==L"shorts";
    P renderers[]={L"videoRenderer",L"playlistVideoRenderer",L"compactVideoRenderer",L"lockupViewModel",
                   L"shortsLockupViewModel",L"channelRenderer",L"playlistRenderer"};
    for(auto key:renderers){
        S type(key);
        if(channels!=(type==L"channelRenderer")||shorts!=(type==L"shortsLockupViewModel"))continue;
        if(playlists&&type!=L"lockupViewModel"&&type!=L"playlistRenderer")continue;
        for(P r=find(json,key);r&&seen.size()<limit;r=find(r+1,key)){
            if(*r!='{')continue;
            S id=str(r,channels?L"channelId":type==L"playlistRenderer"?L"playlistId":L"videoId");
            S title,author,channel,duration,views;
            if(type==L"lockupViewModel"){
                id=str(r,L"contentId");
                P metadata=tj_field(tj_field(r,L"metadata"),L"lockupMetadataViewModel");
                title=text(tj_field(metadata,L"title"));
                P model=tj_field(tj_field(metadata,L"metadata"),L"contentMetadataViewModel");
                P first=tj_first(tj_field(model,L"metadataRows"));
                author=text(tj_field(tj_first(tj_field(first,L"metadataParts")),L"text"));
                P overlay=tj_field(tj_field(r,L"contentImage"),L"thumbnailViewModel");
                P badges=tj_field(tj_first(tj_field(overlay,L"overlays")),L"thumbnailBottomOverlayViewModel");
                duration=str(tj_field(tj_first(tj_field(badges,L"badges")),L"thumbnailBadgeViewModel"),L"text");
            }else if(shorts){
                S entity=str(r,L"entityId");
                if(entity.size()>=11)id=entity.substr(entity.size()-11);
                title=text(tj_field(tj_field(r,L"overlayMetadata"),L"primaryText"));
            }else{
                title=text(tj_field(r,L"title"));
                P by=tj_field(r,L"ownerText");
                if(!by)by=tj_field(r,L"shortBylineText");
                author=text(by);
                P nav=tj_field(tj_first(tj_field(by,L"runs")),L"navigationEndpoint");
                channel=str(tj_field(nav,L"browseEndpoint"),L"browseId");
                duration=text(tj_field(r,L"lengthText"));
                views=text(tj_field(r,L"shortViewCountText"));
            }
            if(!identifier(id)||title.empty()||(!channels&&!playlists&&id.size()!=11)||(playlists&&id.size()<=11))continue;
            if(seen.insert(id).second)add(rows,card(id,title,author,channel,duration,views));
        }
    }
    return L"["+rows+L"]";
}
inline S continuation(P json){
    S token;
    for(P p=find(json,L"continuationItemRenderer");p;p=find(p+1,L"continuationItemRenderer")){
        P endpoint=tj_field(p,L"continuationEndpoint");
        S next=str(tj_field(endpoint,L"continuationCommand"),L"token");
        if(!next.empty())token=next;
    }
    return token;
}
inline S comments(P json){
    S result;
    for(P p=find(json,L"commentEntityPayload");p;p=find(p+1,L"commentEntityPayload")){
        S body=text(tj_field(tj_field(p,L"properties"),L"content"));
        if(body.empty())continue;
        add(result,L"{\"author\":"+quote(str(tj_field(p,L"author"),L"displayName"))+
            L",\"text\":"+quote(body.substr(0,1200))+L",\"likes\":"+quote(str(tj_field(p,L"toolbar"),L"likeCountNotliked"))+L"}");
    }
    return L"["+result+L"]";
}
inline bool googleVideo(const S& url){
    if(url.substr(0,8)!=L"https://")return false;
    size_t end=url.find(L'/',8);
    S host=url.substr(8,end-8);
    return host.size()>16&&host.substr(host.size()-16)==L".googlevideo.com"&&
        host.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")==S::npos;
}
inline std::vector<S> split(const S& input,wchar_t delimiter){
    std::vector<S> fields;
    size_t start=0,end;
    do{
        end=input.find(delimiter,start);
        fields.push_back(input.substr(start,end-start));
        start=end+1;
    }while(end!=S::npos);
    return fields;
}
inline void replace(S& value,P marker,const S& part){
    size_t at=value.find(marker);
    if(at!=S::npos)value.replace(at,wcslen(marker),part);
}

struct Sources {
    S details,error,defaultAudio,live;
    std::vector<S> boards;
    std::map<S,unsigned long long> lengths;
    void storyboard(P json){
        P renderer=tj_field(tj_field(json,L"storyboards"),L"playerStoryboardSpecRenderer");
        auto levels=split(str(renderer,L"spec"),'|');
        if(levels[0].find(L"https://i.ytimg.com/")!=0)return;
        for(unsigned n=1;n<levels.size();n++){
            auto f=split(levels[n],'#');
            if(f.size()<8||f[0]!=L"160"||f[1]!=L"90")continue;
            int frames=_wtoi(f[2].c_str()),cols=_wtoi(f[3].c_str()),rows=_wtoi(f[4].c_str());
            int interval=_wtoi(f[5].c_str());
            if(cols<=0||rows<=0||cols>20||rows>20||interval<=0)return;
            for(int i=0;i<frames&&boards.size()<512;i+=cols*rows){
                S url=levels[0],name=f[6];
                replace(name,L"$M",std::to_wstring(boards.size()));
                replace(url,L"$L",std::to_wstring(n-1));
                replace(url,L"$N",name);
                url+=(url.find('?')==S::npos?L"?sigh=":L"&sigh=")+f[7];
                boards.push_back(url);
            }
            details+=L",\"cols\":"+quote(f[3])+L",\"rows\":"+quote(f[4])+L",\"fps\":"+quote(std::to_wstring(100000000/interval));
            break;
        }
    }
    std::map<int,S> video,mixed;
    std::map<S,S> audio,captions;
    void parse(P json){
        *this=Sources();
        if(!tj_valid(json))return;
        error=str(tj_field(json,L"playabilityStatus"),L"reason");
        P data=tj_field(json,L"videoDetails");
        P streams=tj_field(json,L"streamingData");
        live=str(streams,L"hlsManifestUrl");
        if(!googleVideo(live))live.clear();
        std::set<int> heights;
        for(int mode=0;mode<2;mode++){
            P formats=tj_field(streams,mode?L"adaptiveFormats":L"formats");
            for(P f=tj_first(formats);f;f=tj_next(f)){
                S url=str(f,L"url"),mime=str(f,L"mimeType");
                if(!googleVideo(url))continue;
                S length=str(f,L"contentLength");
                if(!length.empty())lengths[url]=_wcstoui64(length.c_str(),nullptr,10);
                int height=number(f,L"height");
                if(mime.find(L"avc1")!=S::npos&&height>0&&height<=1080){
                    (mode?video:mixed)[height]=url;
                    heights.insert(height);
                }else if(mime.find(L"audio/mp4")==0){
                    P track=tj_field(f,L"audioTrack");
                    S name=str(track,L"displayName");
                    if(name.empty())name=L"Original";
                    if(!audio.count(name)||number(f,L"itag")==140)audio[name]=url;
                    P primary=tj_field(track,L"audioIsDefault");
                    if(defaultAudio.empty()||(primary&&*primary=='t'))defaultAudio=name;
                }
            }
        }
        P tracks=tj_field(tj_field(tj_field(json,L"captions"),L"playerCaptionsTracklistRenderer"),L"captionTracks");
        for(P c=tj_first(tracks);c;c=tj_next(c)){
            S url=str(c,L"baseUrl");
            if(url.find(L"https://www.youtube.com/api/timedtext?")==0)captions[str(c,L"languageCode")]=url;
        }
        S qualities,names,langs;
        for(auto h:heights)add(qualities,quote(std::to_wstring(h)));
        for(auto& a:audio)add(names,quote(a.first));
        for(auto& c:captions)add(langs,quote(c.first));
        details=card(str(data,L"videoId"),str(data,L"title"),str(data,L"author"),str(data,L"channelId"),L"",str(data,L"viewCount"));
        details.pop_back();
        storyboard(json);
        S chapters;
        for(auto& line:split(str(data,L"shortDescription"),'\n')){
            size_t end=line.find_first_of(L" -");
            if(end==S::npos||end<4||end>8)continue;
            auto time=split(line.substr(0,end),':');
            if(time.size()<2||time.size()>3)continue;
            int seconds=0;
            bool valid=true;
            for(auto& part:time){
                if(part.empty()||part.size()>2||wcsspn(part.c_str(),L"0123456789")!=part.size()){valid=false;break;}
                seconds=60*seconds+_wtoi(part.c_str());
            }
            if(valid&&seconds<number(data,L"lengthSeconds"))
                add(chapters,L"{\"title\":"+quote(line.substr(0,200))+L",\"at\":"+quote(std::to_wstring(seconds))+L"}");
        }
        details+=L",\"chapters\":["+chapters+L"]";
        details+=L",\"seconds\":"+quote(str(data,L"lengthSeconds"))+L",\"description\":"+quote(str(data,L"shortDescription").substr(0,4300))+
            L",\"quality\":["+qualities+L"],\"audio\":["+names+L"],\"languages\":["+langs+L"]}";
    }
    bool select(int height,S track,S& picture,S& sound)const{
        picture.clear();sound.clear();
        if(!height)height=360;
        if(track.empty()&&mixed.count(height)){picture=mixed.at(height);return true;}
        if(!video.empty()&&!audio.empty()){
            int best=video.begin()->first;
            for(auto& entry:video)if(abs(entry.first-height)<abs(best-height))best=entry.first;
            picture=video.at(best);
            sound=audio.at(audio.count(track)?track:defaultAudio);
            return true;
        }
        if(!mixed.empty())picture=mixed.begin()->second;
        else picture=live;
        return !picture.empty();
    }
};
}
