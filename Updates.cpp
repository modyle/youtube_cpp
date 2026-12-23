#include <windows.h>
#include "TinyJson.h"
using namespace Platform;
using namespace Windows::Foundation;
using namespace Windows::Storage;
using namespace Windows::ApplicationModel::Background;
using namespace Windows::Web::Http;
using namespace Windows::UI::Notifications;

namespace {
void notify(String^ data){
    if(!data||!tj_valid(data->Data()))return;
    auto values=ApplicationData::Current->LocalSettings->Values;
    String^ title=nullptr;
    String^ video=nullptr;
    String^ batch=L"";
    auto previous=values->HasKey(L"batch")?safe_cast<String^>(values->Lookup(L"batch")):nullptr;
    for(auto p=tj_first(data->Data());p&&batch->Length()<500;p=tj_next(p)){
        wchar_t id[12],text[260];
        if(tj_string(tj_field(p,L"id"),id,12)!=11||tj_string(tj_field(p,L"title"),text,260)<=0)continue;
        if(wcsspn(id,L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=11)continue;
        String^ key=ref new String(id);
        batch=batch+key+L",";
        if(!title&&(!previous||!wcsstr(previous->Data(),id))&&!values->HasKey(L"seen"+key)){
            title=ref new String(text);
            video=key;
        }
    }
    if(batch->IsEmpty())return;
    values->Insert(L"batch",batch);
    if(!title)return;
    auto xml=TileUpdateManager::GetTemplateContent(TileTemplateType::TileSquare150x150Text04);
    xml->GetElementsByTagName(L"text")->Item(0)->InnerText=title;
    TileUpdateManager::CreateTileUpdaterForApplication()->Update(ref new TileNotification(xml));
    if(!previous)return;
    auto toast=ToastNotificationManager::GetTemplateContent(ToastTemplateType::ToastText02);
    toast->DocumentElement->SetAttribute(L"launch",video);
    auto labels=toast->GetElementsByTagName(L"text");
    labels->Item(0)->InnerText=L"YouTube";
    labels->Item(1)->InnerText=title;
    ToastNotificationManager::CreateToastNotifier()->Show(ref new ToastNotification(toast));
}
}

namespace TubeUpdates {
[Windows::Foundation::Metadata::WebHostHidden]
public ref class Poll sealed : IBackgroundTask {
public:
    Poll(){}
    virtual void Run(IBackgroundTaskInstance^ taskInstance){
        auto values=ApplicationData::Current->LocalSettings->Values;
        if(!values->HasKey(L"server"))return;
        auto base=safe_cast<String^>(values->Lookup(L"server"));
        String^ ids=L"";
        for(auto it=values->First();it->HasCurrent&&ids->Length()<500;it->MoveNext()){
            auto key=it->Current->Key;
            if(key->Length()==25&&key->Data()[0]=='@')ids=ids+ref new String(key->Data()+1)+L",";
        }
        if(ids->IsEmpty())return;
        auto hold=taskInstance->GetDeferral();
        try{
            auto client=ref new HttpClient();
            auto url=ref new Uri(base+L"/subscriptions?q="+ids);
            client->GetStringAsync(url)->Completed=ref new AsyncOperationWithProgressCompletedHandler<String^,HttpProgress>(
                [hold,client](IAsyncOperationWithProgress<String^,HttpProgress>^ request,AsyncStatus state){
                    try{if(state==AsyncStatus::Completed)notify(request->GetResults());}
                    catch(Exception^){}
                    hold->Complete();
                });
        }catch(Exception^){hold->Complete();}
    }
};
}

