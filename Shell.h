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
    wchar_t result[512];
    int n=tj_string(tj_field(item,key),result,512);
    return n>0?ref new String(result,n):L"";
}
inline SolidColorBrush^ color(unsigned rgb){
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
    b->Padding=Thickness(10,6,10,6);
    b->Margin=Thickness(3,2,3,2);
    b->BorderThickness=Thickness(0);
    b->Foreground=color(0xffffff);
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

class Shell {
    Grid^ root;
    StackPanel^ header;
    StackPanel^ body;
    StackPanel^ footer;
    ScrollViewer^ scroll;
    TextBlock^ status;
    Button^ favorite;
    PhonePlayer player;
    HttpClient^ http;
    Str base,query,last;
    bool modern,classic,watching,options,saved;
    unsigned serial;
    unsigned accent;

    void clear(){
        ++serial;
        if(watching)player.close();
        watching=false;
        options=false;
        favorite=nullptr;
        header->Children->Clear();
        body->Children->Clear();
        footer->Children->Clear();
        scroll->ChangeView(nullptr,0.0,nullptr,true);
        status=label(L"",15,0xcccccc);
    }

    void preferences(){
        clear();
        options=true;
        body->Children->Append(label(L"TUBE",16,0xff4961));
        body->Children->Append(label(L"Интерфейс",37));
        body->Children->Append(label(L"Введите адрес bridge.py на ПК в вашей сети и выберите оформление.",17));
        auto address=ref new TextBox();
        address->Margin=Thickness(12);
        address->PlaceholderText=L"http://192.168.1.5:8765";
        address->Text=base?base:L"";
        body->Children->Append(address);
        auto choose=[this,address](bool common){
            try{
                auto uri=ref new Uri(address->Text);
                if((uri->SchemeName!=L"http"&&uri->SchemeName!=L"https")||uri->Host->IsEmpty())
                    throw ref new InvalidArgumentException();
                base=uri->SchemeName+L"://"+uri->Host+L":"+uri->Port.ToString();
                save(L"server",base);
                save(L"style",common?L"common":L"system");
                classic=common;
                home();
            }catch(Exception^){status->Text=L"Проверьте адрес, включая http:// и порт.";}
        };
        action(body,L"YouTube UWP",[choose](){choose(true);},0xb91832);
        body->Children->Append(label(L"Тёмная лента • крупные обложки",15,0xaaaaaa));
        action(body,modern?L"Системный • Windows 10 Mobile":L"Системный • Windows Phone 8.1",
            [choose](){choose(false);},0x006eab);
        body->Children->Append(label(L"Стиль автоматически следует версии ОС",15,0xaaaaaa));
        body->Children->Append(status);
        if(base)action(body,L"Отмена",[this](){home();});
    }

    void card(Str id,Str title,Str author){
        if(id->Length()!=11||wcsspn(id->Data(),L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=11)return;
        auto button=action(body,L"",[this,id,title,author](){watch(id,title,author);},classic?0x101010:0x181818);
        button->HorizontalAlignment=HorizontalAlignment::Stretch;
        button->HorizontalContentAlignment=HorizontalAlignment::Stretch;
        button->Padding=Thickness(0);
        button->Margin=Thickness(0,4,0,8);
        auto layout=ref new Grid();
        auto cover=ref new Image();
        cover->Stretch=Stretch::UniformToFill;
        cover->Source=ref new Imaging::BitmapImage(ref new Uri(base+L"/thumb/"+id));
        auto description=ref new StackPanel();
        description->Children->Append(label(title,classic?17:16));
        description->Children->Append(label(author,14,0xbcbcbc));
        if(classic){
            cover->Height=Window::Current->Bounds.Width*9/16;
            cover->VerticalAlignment=VerticalAlignment::Top;
            description->Margin=Thickness(0,cover->Height+4,0,8);
        }else{
            cover->Width=112;
            cover->Height=72;
            cover->HorizontalAlignment=HorizontalAlignment::Left;
            description->Margin=Thickness(112,0,0,0);
        }
        layout->Children->Append(cover);
        layout->Children->Append(description);
        button->Content=layout;
    }

    void render(Str json){
        unsigned count=0;
        if(tj_valid(json->Data())){
            for(auto item=tj_first(json->Data());item&&count<24;item=tj_next(item)){
                card(field(item,L"id"),field(item,L"title"),field(item,L"author"));
                ++count;
            }
        }
        status->Visibility=count?Visibility::Collapsed:Visibility::Visible;
        status->Text=L"Нет результатов. Попробуйте другой запрос.";
    }

    void search(Str term){
        if(!term||term->IsEmpty())return;
        query=term;
        saved=false;
        last=nullptr;
        home();
    }

    void home(){
        clear();
        accent=classic?0xc71931:0x006fa6;
        auto bars=row();
        if(classic){
            bars->Children->Append(label(L"▶",23,0xff233e));
            bars->Children->Append(label(L"YouTube",24));
        }else if(modern){
            action(bars,L"☰",[this](){preferences();},accent);
            bars->Children->Append(label(saved?L"Избранное":L"YouTube",22));
            bars->Background=color(0x202020);
        }else{
            header->Children->Append(label(L"YOUTUBE",15));
            bars->Children->Append(label(saved?L"избранное":L"видео",42));
        }
        header->Children->Append(bars);
        auto nav=row();
        action(nav,L"Главная",[this](){search(L"Windows Phone");},saved?0x242424:accent);
        action(nav,L"Избранное",[this](){saved=true;home();},saved?accent:0x242424);
        action(nav,L"Настройки",[this](){preferences();});
        strip(!classic&&modern?header:footer,nav);
        if(!saved){
            auto box=ref new TextBox();
            box->PlaceholderText=L"Запрос или ID видео";
            box->MaxLength=150;
            box->Text=query;
            box->Margin=Thickness(8,0,85,0);
            auto panel=ref new Grid();
            panel->Children->Append(box);
            auto go=action(panel,L"Найти",[this,box](){search(box->Text);},accent);
            go->HorizontalAlignment=HorizontalAlignment::Right;
            box->KeyDown+=ref new Windows::UI::Xaml::Input::KeyEventHandler([this](Object^ sender,Windows::UI::Xaml::Input::KeyRoutedEventArgs^ e){
                if(e->Key==Windows::System::VirtualKey::Enter)search(safe_cast<TextBox^>(sender)->Text);
            });
            header->Children->Append(panel);
            auto tabs=row();
            for(auto topic:{L"Музыка",L"Игры",L"Технологии",L"Кино",L"Спорт"}){
                Str term=ref new String(topic);
                action(tabs,term,[this,term](){search(term);},term==query?accent:0x292929);
            }
            strip(body,tabs);
        }
        body->Children->Append(status);
        if(saved){
            status->Text=L"Здесь появятся сохранённые видео.";
            for(auto it=ApplicationData::Current->LocalSettings->Values->First();it->HasCurrent;it->MoveNext()){
                auto pair=it->Current;
                auto key=pair->Key;
                if(key->Length()==12&&key->Data()[0]=='#'){
                    status->Visibility=Visibility::Collapsed;
                    card(ref new String(key->Data()+1),safe_cast<Str>(pair->Value),L"Избранное");
                }
            }
        }else if(last)render(last);
        else{
            status->Text=L"Ищем видео…";
            unsigned current=serial;
            auto url=ref new Uri(base+L"/search?q="+Uri::EscapeComponent(query));
            auto dispatcher=root->Dispatcher;
            http->GetStringAsync(url)->Completed=ref new AsyncOperationWithProgressCompletedHandler<Str,HttpProgress>(
                [this,current,dispatcher](IAsyncOperationWithProgress<Str,HttpProgress>^ op,AsyncStatus state){
                    Str json=nullptr;
                    try{
                        if(state==AsyncStatus::Completed)json=op->GetResults();
                    }catch(Exception^){}
                    dispatcher->RunAsync(Core::CoreDispatcherPriority::Normal,ref new Core::DispatchedHandler(
                        [this,current,json](){
                            if(current!=serial)return;
                            if(json){
                                last=json;
                                render(json);
                            }else status->Text=L"Ошибка поиска. Проверьте адрес сервера и подключение к сети.";
                        }));
                });
        }
    }

    void watch(Str id,Str title,Str author){
        clear();
        watching=true;
        auto media=player.view();
        media->Height=Window::Current->Bounds.Width*9/16;
        header->Children->Append(media);
        auto controls=row();
        action(controls,L"−10 с",[this](){player.seek(-10);});
        action(controls,L"▶ / Ⅱ",[this](){player.toggle();},accent);
        action(controls,L"+10 с",[this](){player.seek(10);});
        strip(body,controls);
        body->Children->Append(label(title,21));
        body->Children->Append(label(author,16,0xbbbbbb));
        body->Children->Append(status);
        Str key=L"#"+id;
        favorite=action(body,setting(key)?L"Удалить из избранного":L"В избранное",[this,key,title](){
            if(setting(key))ApplicationData::Current->LocalSettings->Values->Remove(key);
            else save(key,title);
            favorite->Content=setting(key)?L"Удалить из избранного":L"В избранное";
            status->Text=setting(key)?L"Сохранено":L"Удалено";
        });
        action(footer,L"← Назад",[this](){home();});
        try{player.open(base+L"/media/"+id);}
        catch(Exception^){status->Text=L"Ошибка запуска плеера.";}
    }

public:
    Shell():modern(mobile10()),watching(false),options(false),saved(false),serial(0){
        http=ref new HttpClient();
        root=ref new Grid();
        root->RequestedTheme=ElementTheme::Dark;
        root->Background=color(0x101010);
        header=ref new StackPanel();
        footer=ref new StackPanel();
        body=ref new StackPanel();
        scroll=ref new ScrollViewer();
        scroll->Content=body;
        for(int i=0;i<3;++i){
            auto r=ref new RowDefinition();
            r->Height=i==1?GridLengthHelper::FromValueAndType(1,GridUnitType::Star):GridLengthHelper::Auto;
            root->RowDefinitions->Append(r);
        }
        Grid::SetRow(scroll,1);
        Grid::SetRow(footer,2);
        root->Children->Append(header);
        root->Children->Append(scroll);
        root->Children->Append(footer);
        Window::Current->Content=root;
        HardwareButtons::BackPressed+=ref new EventHandler<BackPressedEventArgs^>([this](Object^,BackPressedEventArgs^ e){
            if(player.view()->IsFullWindow){player.view()->IsFullWindow=false;e->Handled=true;}
            else if(watching||(options&&base)){home();e->Handled=true;}
            else if(saved&&!options){saved=false;home();e->Handled=true;}
        });
        player.view()->MediaFailed+=ref new ExceptionRoutedEventHandler([this](Object^,ExceptionRoutedEventArgs^){
            if(watching)status->Text=L"Не удалось открыть MP4. Проверьте журнал bridge.py.";
        });
        base=setting(L"server");
        query=L"Windows Phone";
        classic=setting(L"style")==L"common";
        if(!base||!setting(L"style"))preferences();
        else home();
    }
};

