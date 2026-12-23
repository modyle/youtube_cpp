#pragma once
#include <functional>
#include "InnerTube.h"
namespace network {
using namespace Platform;
using namespace Windows::Foundation;
using namespace Windows::Web::Http;
using namespace Windows::Storage::Streams;
typedef std::function<void(String^)> Reply;
inline String^ stringOf(const yt::S& s){return ref new String(s.c_str());}

// One request object per call: player and catalog headers must not leak into each other.
inline void send(HttpClient^ client,const yt::Request& call,Reply reply){
    try{
        auto uri=ref new Uri(L"https://www.youtube.com/youtubei/v1/"+stringOf(call.method)+L"?prettyPrint=false");
        auto request=ref new HttpRequestMessage(HttpMethod::Post,uri);
        auto ua=call.method==L"player"&&!call.ios?
            L"com.google.android.youtube/20.10.38 (Linux; U; Android 15) gzip":L"Mozilla/5.0";
        request->Headers->TryAppendWithoutValidation(L"User-Agent",ref new String(ua));
        request->Headers->TryAppendWithoutValidation(L"Origin",L"https://www.youtube.com");
        request->Content=ref new HttpStringContent(stringOf(call.body()),UnicodeEncoding::Utf8,L"application/json");
        client->SendRequestAsync(request)->Completed=ref new AsyncOperationWithProgressCompletedHandler<HttpResponseMessage^,HttpProgress>(
            [client,request,reply](IAsyncOperationWithProgress<HttpResponseMessage^,HttpProgress>^ op,AsyncStatus state){
                try{
                    auto response=op->GetResults();
                    if(!response->IsSuccessStatusCode){reply(nullptr);return;}
                    response->Content->ReadAsStringAsync()->Completed=ref new AsyncOperationWithProgressCompletedHandler<String^,unsigned long long>(
                        [reply,response](IAsyncOperationWithProgress<String^,unsigned long long>^ read,AsyncStatus){
                            String^ result=nullptr;
                            try{result=read->GetResults();}catch(Exception^){}
                            reply(result&&tj_valid(result->Data())?result:nullptr);
                        });
                }catch(Exception^){reply(nullptr);}
            });
    }catch(Exception^){reply(nullptr);}
}
}
