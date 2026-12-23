#pragma once
#include <wrl/wrappers/corewrappers.h>
#include <cwchar>
using namespace Windows::Storage;
using namespace Windows::Web::Http;
using namespace Windows::UI;
using namespace Microsoft::WRL::Wrappers;
typedef String^ Str;

inline bool mobile10(){
    IActivationFactory* factory=nullptr;
    HRESULT hr=RoGetActivationFactory(
        HStringReference(L"Windows.Foundation.Metadata.ApiInformation").Get(),
        __uuidof(IActivationFactory), (void**)&factory);
    if(factory)factory->Release();
    return SUCCEEDED(hr);
}

inline Str setting(Str key){
    auto values=ApplicationData::Current->LocalSettings->Values;
    return values->HasKey(key)?dynamic_cast<Str>(values->Lookup(key)):nullptr;
}
inline void save(Str key,Str value){
    ApplicationData::Current->LocalSettings->Values->Insert(key,value);
}
inline Str field(const wchar_t* item,const wchar_t* key){
    wchar_t result[4600];
    int n=tj_string(tj_field(item,key),result,4600);
    return n>0?ref new String(result,n):L"";
}
#include "TubeStrings.h"
static unsigned language=0;
static bool light=false;
inline Str tr(const wchar_t* original){
    if(language)for(unsigned n=0;n<_countof(translations[0].text);++n)
        if(!wcscmp(original,translations[0].text[n]))return ref new String(translations[language].text[n]);
    return ref new String(original);
}
inline SolidColorBrush^ color(unsigned rgb){
    if(light){
        if(rgb==0xffffff)rgb=0x141414;
        else if(rgb==0x101010)rgb=0xffffff;
        else if(rgb==0x202020||rgb==0x262626||rgb==0x272727||rgb==0x595959)rgb=0xe6e6e6;
        else if(rgb==0xcccccc||rgb==0xaaaaaa)rgb=0x535353;
    }
    return ref new SolidColorBrush(ColorHelper::FromArgb(255,byte(rgb>>16),byte(rgb>>8),byte(rgb)));
}
inline StackPanel^ row(){
    auto p=ref new StackPanel();
    p->Orientation=Orientation::Horizontal;
    return p;
}
inline TextBlock^ label(Str text,double size,unsigned rgb=0xffffff){
    auto t=ref new TextBlock();
    t->Text=text;
    t->FontSize=size;
    t->Foreground=color(rgb);
    t->Margin=Thickness(12,4,12,4);
    t->TextWrapping=TextWrapping::Wrap;
    return t;
}
template<class F> Button^ action(Panel^ parent,Str name,F run,unsigned bg=0x272727){
    auto b=ref new Button();
    b->Content=name;
    b->FontSize=15;
    b->MinWidth=0;
    b->Padding=Thickness(10,6,10,6);
    b->Margin=Thickness(3,2,3,2);
    b->BorderThickness=Thickness(0);
    b->Foreground=color(light&&(bg==0xb51830||bg==0x006fa6||bg==0xb91832||bg==0x006eab)?0xfefefe:0xffffff);
    b->Background=color(bg);
    b->Click+=ref new RoutedEventHandler([run](Object^,RoutedEventArgs^){run();});
    parent->Children->Append(b);
    return b;
}
inline void strip(Panel^ parent,Panel^ items){
    auto scroll=ref new ScrollViewer();
    scroll->HorizontalScrollMode=ScrollMode::Enabled;
    scroll->HorizontalScrollBarVisibility=ScrollBarVisibility::Hidden;
    scroll->VerticalScrollMode=ScrollMode::Disabled;
    scroll->Content=items;
    parent->Children->Append(scroll);
}


#include <vector>
#include <algorithm>
using namespace Windows::ApplicationModel::DataTransfer;
using namespace Windows::Networking::BackgroundTransfer;
namespace XInput = Windows::UI::Xaml::Input;

inline void erase(Str key){
    auto values=ApplicationData::Current->LocalSettings->Values;
    if(values->HasKey(key))values->Remove(key);
}
inline bool on(Str key){return setting(key)==L"1";}
inline Str value(const wchar_t* item){
    wchar_t result[512];
    return tj_string(item,result,512)>0?ref new String(result):L"";
}
inline bool validId(Str id){
    return id&&id->Length()==11&&wcsspn(id->Data(),L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==11;
}
inline Image^ icon(Str name,double size){
    auto image=ref new Image();
    image->Source=ref new Imaging::BitmapImage(ref new Uri(L"ms-appx:///Assets/"+(light?ref new String(L"light-"):ref new String(L""))+name+L".png"));
    image->Height=size;
    image->Stretch=Stretch::Uniform;
    return image;
}
template<class F> Button^ tool(Panel^ parent,Str image,Str text,F run,bool tab=false){
    auto b=action(parent,L"",run,0x101010);
    auto panel=ref new StackPanel();
    panel->Orientation=tab?Orientation::Vertical:Orientation::Horizontal;
    panel->Children->Append(icon(image,tab?24:21));
    if(text&&!text->IsEmpty()){
        auto t=label(text,tab?11:14);
        t->Margin=tab?Thickness(0,1,0,0):Thickness(6,0,0,0);
        panel->Children->Append(t);
    }
    b->Content=panel;
    b->Padding=Thickness(5,2,5,2);
    b->MinWidth=0;
    b->Margin=Thickness(0);
    return b;
}
inline void right(Control^ b){
    b->HorizontalAlignment=HorizontalAlignment::Right;
}
inline void stretch(Button^ b){
    b->HorizontalAlignment=HorizontalAlignment::Stretch;
    b->HorizontalContentAlignment=HorizontalAlignment::Stretch;
}
inline void note(Panel^ p,Str text,double size=15,unsigned rgb=0xcccccc){
    p->Children->Append(label(text,size,rgb));
}
inline void toggleSetting(Panel^ panel,Str name,Str key){
    auto t=ref new ToggleSwitch();
    t->Header=name;
    t->Margin=Thickness(12,5,0,0);
    t->IsOn=on(key);
    t->Toggled+=ref new RoutedEventHandler([key](Object^ sender,RoutedEventArgs^){
        save(key,safe_cast<ToggleSwitch^>(sender)->IsOn?L"1":L"0");
    });
    panel->Children->Append(t);
}

struct Video {
    Str id,title,author,channel,duration,views;
    Video(){}
    Video(Str key,Str name):id(key),title(name),author(L""),channel(L""),duration(L""),views(L""){}
    Video(const wchar_t* p):id(field(p,L"id")),title(field(p,L"title")),author(field(p,L"author")),
        channel(field(p,L"channel")),duration(field(p,L"duration")),views(field(p,L"views")){
        if(!field(p,L"live")->IsEmpty())duration=L"LIVE";
    }
};
typedef std::vector<Video> Videos;
inline Videos parseVideos(Str json){
    Videos videos;
    if(json&&tj_valid(json->Data())){
        for(auto p=tj_first(json->Data());p&&videos.size()<40;p=tj_next(p)){
            Video v(p);
            if(validId(v.id))videos.push_back(v);
        }
    }
    return videos;
}
enum Screen {Home,SearchPage,Shorts,Subscriptions,Library,History,Favorites,Later,Downloads,
             Liked,Channel,Alerts,Settings,Watch,LocalList,Playlists};
struct Route {
    Screen screen;
    Str query,sort,cache,token,nextToken;
    int page;
    double offset;
    Route(Screen view=Home,Str term=L"",Str filter=L"",int index=0):
        screen(view),query(term),sort(filter),page(index),offset(0){}
};
struct Cue {
    int start,end;
    Str text;
    Cue(const wchar_t* p):start(_wtoi(field(p,L"at")->Data())),end(_wtoi(field(p,L"end")->Data())),text(field(p,L"text")){}
};

