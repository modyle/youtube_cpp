#pragma once
#include "Ui.h"

class Shell {
    Grid^ root;
    Grid^ surface;
    StackPanel^ header;
    StackPanel^ body;
    StackPanel^ footer;
    ScrollViewer^ scroll;
    TextBlock^ status;
    TextBlock^ caption;
    PhonePlayer player;
    HttpClient^ http;
    Str base;
    bool modern,classic;
    unsigned serial;
    unsigned accent;
    Route route;
    std::vector<Route> trail;
    Video playing;
    Videos queue;
    unsigned cursor;
    bool mini,vertical;
    DispatcherTimer^ timer;
    std::vector<Cue> lines,segments;
    Str shareUrl;
    double resume;
    int lastSaved;

    template<class F> void get(Str path,F done){
        unsigned current=serial;
        auto dispatcher=root->Dispatcher;
        auto request=http->GetStringAsync(ref new Uri(base+path));
        request->Completed=ref new AsyncOperationWithProgressCompletedHandler<Str,HttpProgress>(
            [this,current,dispatcher,done](IAsyncOperationWithProgress<Str,HttpProgress>^ op,AsyncStatus state){
                Str json=nullptr;
                try{
                    if(state==AsyncStatus::Completed)json=op->GetResults();
                    if(json&&!tj_valid(json->Data()))json=nullptr;
                }catch(Exception^){}
                dispatcher->RunAsync(Core::CoreDispatcherPriority::Normal,ref new Core::DispatchedHandler(
                    [this,current,json,done](){if(current==serial)done(json);}));
            });
    }
    void clear(){
        ++serial;
        header->Children->Clear();
        body->Children->Clear();
        footer->Children->Clear();
        surface->Visibility=Visibility::Collapsed;
        surface->Height=0;
        surface->Width=Window::Current->Bounds.Width;
        surface->HorizontalAlignment=HorizontalAlignment::Center;
        status=label(L"",15,0xcccccc);
        accent=classic?0xb51830:0x006fa6;
        scroll->ChangeView(nullptr,0.0,nullptr,true);
    }
    void go(Route target,bool replace=false){
        if(!replace){
            route.offset=scroll->VerticalOffset;
            if(trail.size()>=16)trail.erase(trail.begin());
            trail.push_back(route);
        }
        route=target;
        show();
    }
    bool back(){
        if(player.view()->IsFullWindow){player.view()->IsFullWindow=false;return true;}
        if(route.screen==Watch&&!mini)stop();
        if(trail.empty()){
            if(mini){stop();show();return true;}
            return false;
        }
        route=trail.back();
        trail.pop_back();
        show();
        return true;
    }
    void tab(Screen screen){
        trail.clear();
        if(screen!=Home)trail.push_back(Route());
        go(Route(screen),true);
    }
    void preferences(){
        note(body,L"TUBE",16,0xff4961);
        note(body,L"Интерфейс",34,0xffffff);
        note(body,L"Адрес bridge.py в локальной сети");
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
                auto server=uri->SchemeName+L"://"+uri->Host+L":"+uri->Port.ToString();
                if(server!=base)stop();
                base=server;
                save(L"server",base);
                save(L"style",common?L"common":L"system");
                classic=common;
                tab(Home);
            }catch(Exception^){status->Text=L"Проверьте адрес, включая http:// и порт.";}
        };
        action(body,L"YouTube UWP",[choose](){choose(true);},0xb91832);
        action(body,modern?L"Системный • Windows 10 Mobile":L"Системный • Windows Phone 8.1",
            [choose](){choose(false);},0x006eab);
        body->Children->Append(status);
        if(base)action(body,L"Назад",[this](){back();});
        note(body,L"Воспроизведение",22,0xffffff);
        toggleSetting(body,L"Следующее видео автоматически",L"auto");
        toggleSetting(body,L"Продолжать с места остановки",L"resume");
        toggleSetting(body,L"Не сохранять историю",L"incognito");
        toggleSetting(body,L"Зациклить Shorts",L"loop");
        note(body,L"Внешние сервисы получают ID открытого видео.");
        toggleSetting(body,L"SponsorBlock • пропуск рекламы",L"sponsor");
        toggleSetting(body,L"Return YouTube Dislike",L"dislikes");
    }

    void top(Str title){
        auto bar=ref new Grid();
        bar->Height=classic?56:modern?48:72;
        bar->Background=color(classic?0x101010:modern?0x202020:0x101010);
        auto left=row();
        if(!trail.empty())tool(left,L"back",L"",[this](){back();});
        if(classic&&route.screen==Home){
            auto logo=icon(L"ytlogo",32);
            logo->Margin=Thickness(12,0,0,0);
            left->Children->Append(logo);
        }else{
            if(!classic&&modern)action(left,L"☰",[this](){go(Settings);},accent);
            auto text=label(title,classic?21:modern?19:31);
            text->MaxWidth=Window::Current->Bounds.Width-152;
            text->VerticalAlignment=VerticalAlignment::Center;
            text->TextWrapping=TextWrapping::NoWrap;
            text->TextTrimming=TextTrimming::CharacterEllipsis;
            left->Children->Append(text);
        }
        bar->Children->Append(left);
        auto commands=row();
        commands->HorizontalAlignment=HorizontalAlignment::Right;
        if(route.screen==Library)tool(commands,L"settings",L"",[this](){go(Settings);});
        else tool(commands,L"notifications",L"",[this](){go(Alerts);});
        tool(commands,L"search",L"",[this](){go(SearchPage);});
        bar->Children->Append(commands);
        header->Children->Append(bar);
    }
    void navigation(){
        auto bar=ref new Grid();
        Screen screens[]={Home,Shorts,Subscriptions,Library};
        const wchar_t* images[]={L"home",L"shorts",L"sub",L"user"};
        const wchar_t* names[]={L"Главная",L"Shorts",L"Подписки",L"Вы"};
        for(int i=0;i<4;i++){
            auto view=screens[i];
            bar->ColumnDefinitions->Append(ref new ColumnDefinition());
            Str image=ref new String(images[i]);
            auto button=tool(bar,image+(route.screen==view?L"-icon-active":L"-icon"),ref new String(names[i]),
                             [this,view](){tab(view);},true);
            button->Height=50;
            stretch(button);
            button->HorizontalContentAlignment=HorizontalAlignment::Center;
            Grid::SetColumn(button,i);
        }
        (!classic&&modern?header:footer)->Children->Append(bar);
    }

    void card(Panel^ destination,Video video,bool compact=false){
        auto b=action(destination,L"",[this,video](){play(video);},0x101010);
        stretch(b);
        b->Padding=Thickness(0);
        b->Margin=Thickness(0,4,0,8);
        auto grid=ref new Grid();
        auto cover=ref new Grid();
        auto image=ref new Image();
        image->Stretch=Stretch::UniformToFill;
        image->Source=ref new Imaging::BitmapImage(ref new Uri(base+L"/thumb/"+video.id));
        cover->Children->Append(image);
        if(!video.duration->IsEmpty()){
            auto badge=ref new Border();
            badge->Background=color(video.duration==L"LIVE"?0xc90000:0x111111);
            badge->HorizontalAlignment=HorizontalAlignment::Right;
            badge->VerticalAlignment=VerticalAlignment::Bottom;
            badge->Margin=Thickness(6);
            auto t=label(video.duration,12);
            t->Margin=Thickness(4,1,4,1);
            badge->Child=t;
            cover->Children->Append(badge);
        }
        auto description=ref new StackPanel();
        note(description,video.title,16,0xffffff);
        Str sub=video.author;
        if(!video.views->IsEmpty())sub=sub+L"  ·  "+video.views+L" просмотров";
        if(!sub->IsEmpty())note(description,sub,13,0xaaaaaa);
        if(classic&&!compact){
            cover->Height=Window::Current->Bounds.Width*9/16;
            cover->VerticalAlignment=VerticalAlignment::Top;
            description->Margin=Thickness(0,cover->Height+4,0,6);
        }else{
            cover->Width=116;
            cover->Height=72;
            cover->HorizontalAlignment=HorizontalAlignment::Left;
            description->Margin=Thickness(116,0,0,0);
        }
        grid->Children->Append(cover);
        grid->Children->Append(description);
        b->Content=grid;
    }
    void searchBox(){
        auto box=ref new TextBox();
        box->PlaceholderText=L"Запрос, канал, ссылка или ID";
        box->MaxLength=150;
        box->Text=route.query;
        box->Margin=Thickness(8,0,80,0);
        auto panel=ref new Grid();
        panel->Children->Append(box);
        right(action(panel,L"Найти",[this,box](){search(box->Text);},accent));
        box->KeyDown+=ref new XInput::KeyEventHandler([this](Object^ sender,XInput::KeyRoutedEventArgs^ e){
            if(e->Key==Windows::System::VirtualKey::Enter)search(safe_cast<TextBox^>(sender)->Text);
        });
        header->Children->Append(panel);
    }
    void search(Str term){
        if(!term||term->IsEmpty())return;
        if(!on(L"incognito")){
            for(int i=7;i>0;i--){
                int prev=i-1;
                auto old=setting(L"query"+prev.ToString());
                if(old)save(L"query"+i.ToString(),old);
            }
            save(L"query0",term);
        }
        go(Route(SearchPage,term));
    }
    void filter(Panel^ panel,Str name,Str sort){
        action(panel,name,[this,sort](){go(Route(route.screen,route.query,sort));},route.sort==sort?accent:0x262626);
    }
    void render(Str json){
        status->Visibility=Visibility::Visible;
        if(!json){
            status->Text=L"Не удалось загрузить ленту. Проверьте подключение и сервер.";
            action(body,L"Повторить",[this](){show();});
            return;
        }
        route.cache=json;
        auto videos=parseVideos(json);
        if(videos.empty()){status->Text=L"Нет результатов.";return;}
        status->Visibility=Visibility::Collapsed;
        if(route.screen==Shorts){
            queue=videos;
            cursor=0;
            vertical=true;
            playing=videos[0];
            go(Watch,true);
            return;
        }
        for(auto v:videos){
            if(route.screen==Alerts&&setting(L"seen"+v.id))continue;
            card(body,v);
            if(route.screen==Alerts)save(L"seen"+v.id,L"1");
        }
        if(route.screen==Alerts&&body->Children->Size==1)status->Visibility=Visibility::Visible;
        if((route.screen==SearchPage||route.screen==Channel)&&videos.size()>=12&&route.page<20)
            action(body,L"Далее →",[this](){go(Route(route.screen,route.query,route.sort,route.page+1));});
        restoreOffset();
    }
    void restoreOffset(){
        if(route.offset<=0)return;
        unsigned current=serial;
        root->Dispatcher->RunAsync(Core::CoreDispatcherPriority::Low,ref new Core::DispatchedHandler([this,current](){
            if(current==serial)scroll->ChangeView(nullptr,route.offset,nullptr,true);
        }));
    }
    void feed(){
        Str path=L"/home";
        if(route.screen==Home){
            top(L"YouTube");
            auto tabs=row();
            action(tabs,L"Все",[this](){tab(Home);},0x595959);
            for(auto name:{L"Музыка",L"Игры",L"Технологии",L"Кино",L"Спорт",L"Новости"}){
                Str term=ref new String(name);
                action(tabs,term,[this,term](){search(term);});
            }
            strip(header,tabs);
        }else if(route.screen==Subscriptions||route.screen==Alerts){
            top(route.screen==Alerts?L"Уведомления":L"Подписки");
            auto channels=row();
            Str ids=L"";
            for(auto it=ApplicationData::Current->LocalSettings->Values->First();it->HasCurrent;it->MoveNext()){
                auto entry=it->Current;
                auto key=entry->Key;
                if(key->Length()!=25||key->Data()[0]!='@')continue;
                Str id=ref new String(key->Data()+1);
                ids=ids+id+L",";
                action(channels,safe_cast<Str>(entry->Value),[this,id](){go(Route(Channel,id));});
            }
            if(ids->IsEmpty()){note(body,L"Подпишитесь на канал под видео.");return;}
            strip(body,channels);
            path=L"/subscriptions?q="+ids;
        }else if(route.screen==Shorts){
            path=L"/search?q="+Uri::EscapeComponent(route.query->IsEmpty()?L"shorts":route.query)+L"&sort=shorts";
        }else{
            bool channel=route.screen==Channel;
            top(channel?L"Канал":L"Поиск");
            if(!channel)searchBox();
            if(route.query->IsEmpty()){
                note(body,L"Недавние запросы",18,0xffffff);
                for(int i=0;i<8;i++){
                    auto q=setting(L"query"+i.ToString());
                    if(q)action(body,q,[this,q](){search(q);});
                }
                action(body,L"Очистить",[this](){
                    for(int i=0;i<8;i++)erase(L"query"+i.ToString());
                    show();
                });
                return;
            }
            auto tabs=row();
            filter(tabs,L"Видео",L"");
            action(tabs,L"Shorts",[this,channel](){
                if(channel)go(Route(Channel,route.query,L"shorts"));
                else go(Route(Shorts,route.query));
            });
            filter(tabs,L"Эфиры",channel?L"streams":L"live");
            if(!channel){filter(tabs,L"Сначала новые",L"date");filter(tabs,L"Просмотры",L"views");}
            strip(header,tabs);
            path=L"/search?q="+Uri::EscapeComponent(route.query)+L"&sort="+route.sort+L"&page="+route.page.ToString();
        }
        status->Text=L"Загрузка…";
        body->Children->Append(status);
        if(route.cache)render(route.cache);
        else get(path,[this](Str data){render(data);});
    }
#include "Library.h"
#include "Playback.h"

    Grid^ overlay;
    void show(){
        clear();
        overlay->Children->Clear();
        if(route.screen==Settings){preferences();return;}
        if(route.screen==Watch){
            Grid::SetRow(surface,0);
            watch();
            return;
        }
        if(mini){
            Grid::SetRow(surface,2);
            miniBar();
        }
        navigation();
        switch(route.screen){
        case Home: case SearchPage: case Shorts: case Channel: case Alerts: case Subscriptions:
            feed();break;
        default:library();
        }
    }

    void events(){
        HardwareButtons::BackPressed+=ref new EventHandler<BackPressedEventArgs^>([this](Object^,BackPressedEventArgs^ e){
            e->Handled=back();
        });
        timer=ref new DispatcherTimer();
        TimeSpan interval;interval.Duration=2500000;
        timer->Interval=interval;
        timer->Tick+=ref new EventHandler<Object^>([this](Object^,Object^){tick();});
        player.view()->MediaOpened+=ref new RoutedEventHandler([this](Object^,RoutedEventArgs^){
            if(resume>0)seekTo(resume);
            resume=0;
        });
        player.view()->MediaEnded+=ref new RoutedEventHandler([this](Object^,RoutedEventArgs^){
            if(!playing.id)return;
            erase(L"pos:"+playing.id);
            if(mini){stop();show();return;}
            if(vertical&&on(L"loop")){seekTo(0);player.view()->Play();}
            else if(vertical||on(L"auto"))advance(1);
        });
        player.view()->MediaFailed+=ref new ExceptionRoutedEventHandler([this](Object^,ExceptionRoutedEventArgs^){
            status->Text=L"Видео недоступно. Проверьте подключение и журнал bridge.py.";
        });
        surface->ManipulationMode=XInput::ManipulationModes::TranslateY;
        surface->ManipulationCompleted+=ref new XInput::ManipulationCompletedEventHandler(
            [this](Object^,XInput::ManipulationCompletedRoutedEventArgs^ e){
                if(!vertical||route.screen!=Watch)return;
                float y=e->Cumulative.Translation.Y;
                if(y<-50)advance(1);
                if(y>50)advance(-1);
            });
        auto transfer=DataTransferManager::GetForCurrentView();
        transfer->DataRequested+=ref new TypedEventHandler<DataTransferManager^,DataRequestedEventArgs^>(
            [this](DataTransferManager^,DataRequestedEventArgs^ e){
                if(!shareUrl)return;
                e->Request->Data->Properties->Title=L"YouTube";
                e->Request->Data->SetWebLink(ref new Uri(shareUrl));
                e->Request->Data->SetText(shareUrl);
            });
    }
public:
    Shell():modern(mobile10()),serial(0),cursor(0),mini(false),vertical(false),resume(0),lastSaved(-1),active(false){
        http=ref new HttpClient();
        root=ref new Grid();
        root->RequestedTheme=ElementTheme::Dark;
        root->Background=color(0x101010);
        header=ref new StackPanel();
        footer=ref new StackPanel();
        body=ref new StackPanel();
        scroll=ref new ScrollViewer();
        scroll->Content=body;
        overlay=ref new Grid();
        surface=ref new Grid();
        surface->Background=color(0);
        surface->Children->Append(player.view());
        caption=label(L"",17);
        caption->VerticalAlignment=VerticalAlignment::Bottom;
        caption->HorizontalAlignment=HorizontalAlignment::Center;
        caption->Margin=Thickness(8,0,8,35);
        caption->IsHitTestVisible=false;
        surface->Children->Append(caption);
        for(int i=0;i<4;i++){
            auto r=ref new RowDefinition();
            r->Height=i==1?GridLengthHelper::FromValueAndType(1,GridUnitType::Star):GridLengthHelper::Auto;
            root->RowDefinitions->Append(r);
        }
        Grid::SetRow(scroll,1);
        Grid::SetRow(overlay,2);
        Grid::SetRow(footer,3);
        root->Children->Append(header);
        root->Children->Append(scroll);
        root->Children->Append(surface);
        root->Children->Append(overlay);
        root->Children->Append(footer);
        Window::Current->Content=root;
        events();
        base=setting(L"server");
        classic=setting(L"style")==L"common";
        if(!base||!setting(L"style"))route=Route(Settings);
        show();
    }
};
