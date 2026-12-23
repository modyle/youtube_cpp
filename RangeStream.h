#pragma once
#include <ppltasks.h>
#include <robuffer.h>
#include <wrl/client.h>
#include <mutex>
#include <memory>

namespace Tube {
using namespace Platform;
using namespace Windows::Foundation;
using namespace Windows::Web::Http;
using namespace Windows::Storage::Streams;
using namespace concurrency;
typedef unsigned long long Offset;

// Media Foundation can request a different byte range after each seek.
// Clones have independent cursors and share the last downloaded block.
struct RemoteFile {
    Uri^ url;
    HttpClient^ http;
    Offset length,start;
    IBuffer^ cache;
    std::mutex guard;
    RemoteFile(String^ source,Offset size):url(ref new Uri(source)),http(ref new HttpClient()),length(size),start(0){}
};
inline unsigned char* bytes(IBuffer^ buffer){
    Microsoft::WRL::ComPtr<Windows::Storage::Streams::IBufferByteAccess> access;
    unsigned char* p=nullptr;
    auto inspectable=reinterpret_cast<IInspectable*>(buffer);
    if(FAILED(inspectable->QueryInterface(IID_PPV_ARGS(&access)))||FAILED(access->Buffer(&p)))
        throw ref new FailureException();
    return p;
}
ref class RangeStream sealed : IRandomAccessStream {
    std::shared_ptr<RemoteFile> file;
    Offset pos;
    std::mutex cursor;
    IBuffer^ consume(IBuffer^ output,unsigned count,Offset offset,IBuffer^ block,unsigned index){
        auto n=(std::min)(count,block->Length-index);
        memcpy(bytes(output),bytes(block)+index,n);
        output->Length=n;
        std::lock_guard<std::mutex> hold(cursor);
        if(pos==offset)pos+=n;
        return output;
    }
    task<IBuffer^> read(IBuffer^ output,unsigned count){
        Offset offset=Position;
        if(!count||offset>=file->length){
            output->Length=0;
            return task_from_result(output);
        }
        {
            std::lock_guard<std::mutex> hold(file->guard);
            if(file->cache&&offset>=file->start&&offset-file->start<file->cache->Length)
                return task_from_result(consume(output,count,offset,file->cache,unsigned(offset-file->start)));
        }
        Offset end=(std::min)(offset+262143,file->length-1);
        auto request=ref new HttpRequestMessage(HttpMethod::Get,file->url);
        request->Headers->TryAppendWithoutValidation(L"Range",L"bytes="+offset.ToString()+L"-"+end.ToString());
        return create_task(file->http->SendRequestAsync(request,HttpCompletionOption::ResponseHeadersRead))
            .then([offset,end](HttpResponseMessage^ response){
                if(response->StatusCode!=HttpStatusCode::PartialContent)throw ref new FailureException();
                auto range=response->Content->Headers->ContentRange;
                if(!range||!range->FirstBytePosition||range->FirstBytePosition->Value!=offset||
                    !range->LastBytePosition||range->LastBytePosition->Value>end)throw ref new FailureException();
                return create_task(response->Content->ReadAsBufferAsync());
            },task_continuation_context::use_arbitrary())
            .then([this,output,count,offset](IBuffer^ block){
                if(!block->Length)throw ref new FailureException();
                std::lock_guard<std::mutex> hold(file->guard);
                file->cache=block;
                file->start=offset;
                return consume(output,count,offset,block,0);
            },task_continuation_context::use_arbitrary());
    }
internal:
    RangeStream(String^ url,Offset length):file(std::make_shared<RemoteFile>(url,length)),pos(0){}
    RangeStream(std::shared_ptr<RemoteFile> shared,Offset at):file(shared),pos(at){}
public:
    virtual ~RangeStream(){}
    virtual property bool CanRead{bool get(){return true;}}
    virtual property bool CanWrite{bool get(){return false;}}
    virtual property Offset Size{
        Offset get(){return file->length;}
        void set(Offset){throw ref new NotImplementedException();}
    }
    virtual property Offset Position{Offset get(){std::lock_guard<std::mutex> hold(cursor);return pos;}}
    virtual void Seek(Offset position){std::lock_guard<std::mutex> hold(cursor);pos=position;}
    virtual IRandomAccessStream^ CloneStream(){return ref new RangeStream(file,0);}
    virtual IInputStream^ GetInputStreamAt(Offset position){return ref new RangeStream(file,position);}
    virtual IOutputStream^ GetOutputStreamAt(Offset){throw ref new NotImplementedException();}
    virtual IAsyncOperationWithProgress<IBuffer^,unsigned>^ ReadAsync(IBuffer^ buffer,unsigned count,InputStreamOptions){
        if(!buffer||count>buffer->Capacity)throw ref new InvalidArgumentException();
        return create_async([this,buffer,count](progress_reporter<unsigned>){return read(buffer,count);});
    }
    virtual IAsyncOperationWithProgress<unsigned,unsigned>^ WriteAsync(IBuffer^){throw ref new NotImplementedException();}
    virtual IAsyncOperation<bool>^ FlushAsync(){throw ref new NotImplementedException();}
};
}
