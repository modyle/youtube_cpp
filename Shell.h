#pragma once
#include "InnerHttp.h"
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
    bool modern,classic,menuOpen;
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

#include "Direct.h"
    void get(Str path,Reply done){
        if(!wcsncmp(path->Data(),L"/details",8)){directPlayer(done);return;}
        if(!wcsncmp(path->Data(),L"/comments",9)){directComments(done);return;}
        if(!wcsncmp(path->Data(),L"/related",8)){
            post(yt::video(L"next",playing.id->Data()),[done](Str page){
                done(page?network::stringOf(yt::list(page->Data(),L"",12)):nullptr);
            });
            return;
        }
        bool skips=!wcsncmp(path->Data(),L"/skip",5);
        bool subtitles=!wcsncmp(path->Data(),L"/captions",9);
        Str target;
        if(subtitles){
            auto lang=Uri::UnescapeComponent(ref new String(wcsstr(path->Data(),L"&lang=")+6));
            auto selected=sources.captions.find(lang->Data());
            if(selected==sources.captions.end()){done(nullptr);return;}
            target=network::stringOf(selected->second)+L"&fmt=json3";
        }else if(skips)target=L"https://sponsor.ajay.app/api/skipSegments?videoID="+playing.id;
        else target=L"https://returnyoutubedislikeapi.com/votes?videoId="+playing.id;
        unsigned current=serial;
        auto dispatcher=root->Dispatcher;
        auto request=http->GetStringAsync(ref new Uri(target));
        request->Completed=ref new AsyncOperationWithProgressCompletedHandler<Str,HttpProgress>(
            [this,current,dispatcher,done,skips,subtitles](IAsyncOperationWithProgress<Str,HttpProgress>^ op,AsyncStatus state){
                Str json=nullptr;
                try{
                    if(state==AsyncStatus::Completed)json=op->GetResults();
                    if(json&&!tj_valid(json->Data()))json=nullptr;
                    if(json){
                        yt::S rows;
                        if(subtitles){
                            for(auto p=tj_first(tj_field(json->Data(),L"events"));p;p=tj_next(p)){
                                int start=yt::number(p,L"tStartMs");
                                int span=yt::number(p,L"dDurationMs");
                                yt::S line;
                                for(auto segment=tj_first(tj_field(p,L"segs"));segment;segment=tj_next(segment))
                                    line+=yt::str(segment,L"utf8");
                                if(!line.empty())yt::add(rows,L"{\"at\":"+yt::quote(std::to_wstring(start))+L",\"end\":"+
                                    yt::quote(std::to_wstring(start+span))+L",\"text\":"+yt::quote(line)+L"}");
                            }
                        }else if(skips){
                            for(auto p=tj_first(json->Data());p;p=tj_next(p)){
                                auto t=tj_first(tj_field(p,L"segment"));
                                if(!t||!tj_next(t)||yt::str(p,L"category")!=L"sponsor")continue;
                                yt::add(rows,L"{\"at\":"+yt::quote(std::to_wstring(int(_wtof(t)*1000)))+
                                    L",\"end\":"+yt::quote(std::to_wstring(int(_wtof(tj_next(t))*1000)))+L"}");
                            }
                        }
                        if(skips||subtitles)json=network::stringOf(L"["+rows+L"]");
                        else json=network::stringOf(L"{\"dislikes\":"+yt::quote(std::to_wstring(yt::number(json->Data(),L"dislikes")))+L"}");
                    }
                }catch(Exception^){}
                dispatcher->RunAsync(Core::CoreDispatcherPriority::Normal,ref new Core::DispatchedHandler(
                    [this,current,json,done](){if(current==serial)done(json);}));
            });
    }
    StackPanel^ shortsTools;
    TextBlock^ shortsTitle;
    void clear(){
        ++serial;
        header->Children->Clear();
        body->Children->Clear();
        footer->Children->Clear();
        if(preview){
            unsigned index=0;
            if(surface->Children->IndexOf(preview,&index))surface->Children->RemoveAt(index);
            preview=nullptr;progress=nullptr;frames=nullptr;
        }
        shortsTools->Children->Clear();
        shortsTitle->Visibility=Visibility::Collapsed;
        surface->Visibility=Visibility::Collapsed;
        surface->Height=0;
        surface->Width=Window::Current->Bounds.Width;
        surface->HorizontalAlignment=HorizontalAlignment::Center;
        status=label(L"",15,0xcccccc);
        accent=classic?0xb51830:modern?0x0078d7:0x006fa6;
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
        if(route.screen==Watch&&!mini)stop();
        trail.clear();
        if(screen!=Home)trail.push_back(Route());
        go(Route(screen),true);
    }
    void notifications(bool enabled){
        using namespace Windows::ApplicationModel::Background;
        auto tasks=BackgroundTaskRegistration::AllTasks;
        for(auto it=tasks->First();it->HasCurrent;it->MoveNext()){
            auto task=it->Current->Value;
            if(task->Name==L"TubeSubscriptions"){task->Unregister(true);break;}
        }
        save(L"notifications",L"0");
        if(!enabled)return;
        auto dispatcher=root->Dispatcher;
        BackgroundExecutionManager::RequestAccessAsync()->Completed=ref new AsyncOperationCompletedHandler<BackgroundAccessStatus>(
            [this,dispatcher](IAsyncOperation<BackgroundAccessStatus>^ op,AsyncStatus state){
                bool allowed=state==AsyncStatus::Completed&&op->GetResults()!=BackgroundAccessStatus::Denied;
                dispatcher->RunAsync(Core::CoreDispatcherPriority::Normal,ref new Core::DispatchedHandler([this,allowed](){
                    if(!allowed){status->Text=L"Windows • background access denied";return;}
                    try{
                        auto builder=ref new BackgroundTaskBuilder();
                        builder->TaskEntryPoint=L"TubeUpdates.Poll";
                        builder->Name=L"TubeSubscriptions";
                        builder->SetTrigger(ref new TimeTrigger(60,false));
                        builder->AddCondition(ref new SystemCondition(SystemConditionType::InternetAvailable));
                        builder->Register();
                        save(L"notifications",L"1");
                        status->Text=tr(L"Сохранено");
                    }catch(Exception^){status->Text=L"Windows • background task unavailable";}
                }));
            });
    }

    void preferences(){
        note(body,L"TUBE",16,0xff4961);
        note(body,tr(L"Интерфейс"),34,0xffffff);
        note(body,modern?L"Windows 10 Mobile":L"Windows Phone 8.1");
        auto choose=[this](bool common){
            save(L"style",common?L"common":L"system");
            classic=common;
            theme();
            tab(Home);
        };
        bool compact=classic;
        Str compactName=ref new String(compact?L"✓ YouTube Compact":L"YouTube Compact");
        Str systemName=tr(modern?L"Системный • Windows 10 Mobile":L"Системный • Windows Phone 8.1");
        if(!compact)systemName=ref new String((std::wstring(L"✓ ")+systemName->Data()).c_str());
        action(body,compactName,[choose](){choose(true);},compact?0xb91832:0x272727);
        action(body,systemName,[choose](){choose(false);},compact?0x272727:accent);
        body->Children->Append(status);
        if(!setting(L"style"))return;
        action(body,tr(L"Назад"),[this](){back();});
        auto locale=ref new ComboBox();
        locale->Header=tr(L"Язык");
        locale->Margin=Thickness(12);
        for(auto& lang:translations)locale->Items->Append(ref new String(lang.tag));
        locale->SelectedIndex=language;
        body->Children->Append(locale);
        if(classic)toggleSetting(body,tr(L"Светлая тема"),L"light");
        action(body,tr(L"Применить"),[this,locale](){
            language=locale->SelectedIndex<0?0:locale->SelectedIndex;
            save(L"lang",ref new String(translations[language].tag));
            theme();
            show();
        });

        note(body,tr(L"Воспроизведение"),22,0xffffff);
        for(auto key:{L"videoQuality",L"shortsQuality"}){
            Str option=ref new String(key);
            auto combo=ref new ComboBox();
            combo->Header=tr(L"Качество")+(option==L"videoQuality"?L" • YouTube":L" • Shorts");
            combo->Margin=Thickness(12);
            int index=0;
            for(auto choice:{L"Auto",L"144",L"240",L"360",L"480",L"720",L"1080"}){
                Str value=ref new String(choice);
                combo->Items->Append(value);
                if(value==setting(option))index=combo->Items->Size-1;
            }
            combo->SelectedIndex=index;
            combo->SelectionChanged+=ref new SelectionChangedEventHandler([option](Object^ sender,SelectionChangedEventArgs^){
                auto item=dynamic_cast<Str>(safe_cast<ComboBox^>(sender)->SelectedItem);
                if(item)save(option,item);
            });
            body->Children->Append(combo);
        }
        toggleSetting(body,tr(L"Следующее видео автоматически"),L"auto");
        toggleSetting(body,tr(L"Продолжать с места остановки"),L"resume");
        toggleSetting(body,tr(L"Не сохранять историю"),L"incognito");
        toggleSetting(body,tr(L"Полный экран при повороте"),L"rotate");
        toggleSetting(body,tr(L"Зациклить Shorts"),L"loop");
        note(body,tr(L"Внешние сервисы получают ID открытого видео."));
        toggleSetting(body,tr(L"SponsorBlock • пропуск рекламы"),L"sponsor");
        toggleSetting(body,L"Return YouTube Dislike",L"dislikes");
        auto alerts=ref new ToggleSwitch();
        alerts->Header=tr(L"Уведомления")+L" • 60 min";
        alerts->Margin=Thickness(12);
        alerts->IsOn=on(L"notifications");
        alerts->Toggled+=ref new RoutedEventHandler([this](Object^ sender,RoutedEventArgs^){
            notifications(safe_cast<ToggleSwitch^>(sender)->IsOn);
        });
        body->Children->Append(alerts);
    }

    void top(Str title){
        auto bar=ref new Grid();
        bar->Height=classic?56:modern?48:52;
        bar->Background=color(classic?0x101010:modern?0x202020:0x101010);
        auto left=row();
        if(!trail.empty())tool(left,L"back",L"",[this](){back();});
        if(classic&&route.screen==Home){
            auto logo=icon(L"ytlogo",32);
            logo->Margin=Thickness(12,0,0,0);
            left->Children->Append(logo);
        }else{
            if(!classic&&modern)action(left,L"☰",[this](){menuOpen=!menuOpen;show();},accent);
            auto text=label(title,classic?21:modern?19:40);
            text->MaxWidth=Window::Current->Bounds.Width-(classic?152:modern?152:44);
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
        if(route.screen==SearchPage)tool(commands,L"microphone",L"",[this](){voice();});
        else tool(commands,L"search",L"",[this](){go(SearchPage);});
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
            auto button=tool(bar,image+(route.screen==view?L"-icon-active":L"-icon"),tr(names[i]),
                             [this,view](){tab(view);},true);
            button->Height=modern?50:64;
            stretch(button);
            button->HorizontalContentAlignment=HorizontalAlignment::Center;
            Grid::SetColumn(button,i);
        }
        if(classic||modern)footer->Children->Append(bar);
        else{
            auto pivot=row();
            Screen views[]={Home,Shorts,Subscriptions,Library};
            const wchar_t* labels[]={L"Главная",L"Shorts",L"Подписки",L"Вы"};
            for(int i=0;i<4;i++){
                Screen view=views[i];
                auto item=action(pivot,tr(labels[i]),[this,view](){tab(view);},route.screen==view?accent:0x101010);
                item->FontSize=17;
                item->Padding=Thickness(14,8,14,8);
            }
            strip(header,pivot);
            auto appbar=row();
            tool(appbar,L"search",tr(L"Поиск"),[this](){go(SearchPage);});
            tool(appbar,L"notifications",tr(L"Уведомления"),[this](){go(Alerts);});
            tool(appbar,L"settings",tr(L"Настройки"),[this](){go(Settings);});
            strip(footer,appbar);
        }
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
        image->Source=ref new Imaging::BitmapImage(ref new Uri(L"https://i.ytimg.com/vi/"+video.id+L"/mqdefault.jpg"));
        cover->Children->Append(image);
        if(!video.duration->IsEmpty()){
            auto badge=ref new Border();
            badge->Background=color(video.duration==L"LIVE"?0xc90000:0x111111);
            badge->HorizontalAlignment=HorizontalAlignment::Right;
            badge->VerticalAlignment=VerticalAlignment::Bottom;
            badge->Margin=Thickness(6);
            auto t=label(video.duration,12);
            t->Foreground=color(0xfefefe);
            t->Margin=Thickness(4,1,4,1);
            badge->Child=t;
            cover->Children->Append(badge);
        }
        auto description=ref new StackPanel();
        note(description,video.title,16,0xffffff);
        Str sub=video.author;
        if(!video.views->IsEmpty())sub=sub+L"  ·  "+video.views;
        if(!sub->IsEmpty())note(description,sub,13,0xaaaaaa);
        if(classic&&!compact){
            cover->Height=Window::Current->Bounds.Width*9/16;
            cover->VerticalAlignment=VerticalAlignment::Top;
            description->Margin=Thickness(0,cover->Height+4,0,6);
        }else if(!modern&&!compact){
            cover->Height=Window::Current->Bounds.Width*9/16;
            cover->VerticalAlignment=VerticalAlignment::Top;
            description->Margin=Thickness(0,cover->Height+4,0,10);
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
    void collections(Str json){
        unsigned count=0;
        bool channels=route.sort==L"channels";
        for(auto p=tj_first(json->Data());p;p=tj_next(p)){
            Str id=field(p,L"id");
            if(id->IsEmpty())continue;
            auto b=action(body,field(p,L"title"),[this,id,channels](){go(Route(channels?Channel:SearchPage,id));});
            b->HorizontalAlignment=HorizontalAlignment::Stretch;
            ++count;
        }
        status->Visibility=count?Visibility::Collapsed:Visibility::Visible;
        status->Text=tr(L"Нет результатов");
    }
    void voice(){
        using namespace Windows::Media::SpeechRecognition;
        auto dispatcher=root->Dispatcher;
        unsigned current=serial;
        auto finish=[this,dispatcher,current](Str text){
            dispatcher->RunAsync(Core::CoreDispatcherPriority::Normal,ref new Core::DispatchedHandler([this,current,text](){
                if(current!=serial)return;
                if(text&&!text->IsEmpty())search(text);
                else note(body,tr(L"Голосовой поиск недоступен"));
            }));
        };
        try{
            auto recognizer=ref new SpeechRecognizer();
            recognizer->CompileConstraintsAsync()->Completed=ref new AsyncOperationCompletedHandler<SpeechRecognitionCompilationResult^>(
                [recognizer,dispatcher,finish](IAsyncOperation<SpeechRecognitionCompilationResult^>^ op,AsyncStatus state){
                    if(state!=AsyncStatus::Completed||op->GetResults()->Status!=SpeechRecognitionResultStatus::Success){
                        finish(nullptr);return;
                    }
                    dispatcher->RunAsync(Core::CoreDispatcherPriority::Normal,ref new Core::DispatchedHandler([recognizer,finish](){
                        try{
                            recognizer->RecognizeWithUIAsync()->Completed=ref new AsyncOperationCompletedHandler<SpeechRecognitionResult^>(
                                [recognizer,finish](IAsyncOperation<SpeechRecognitionResult^>^ op,AsyncStatus state){
                                    finish(state==AsyncStatus::Completed?op->GetResults()->Text:nullptr);
                                });
                        }catch(Exception^){finish(nullptr);}
                    }));
                });
        }catch(Exception^){finish(nullptr);}
    }
    void searchBox(){
        auto box=ref new TextBox();
        box->PlaceholderText=tr(L"Запрос, канал, ссылка или ID");
        box->MaxLength=150;
        box->Text=route.query;
        box->Margin=Thickness(8,0,84,0);
        auto panel=ref new Grid();
        panel->Children->Append(box);
        auto submit=action(panel,tr(L"Найти"),[this,box](){search(box->Text);},accent);
        submit->MinWidth=0;
        submit->Width=76;
        submit->VerticalAlignment=VerticalAlignment::Top;
        right(submit);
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
            status->Text=L"YouTube • проверьте сеть и поддержку HTTPS.";
            action(body,tr(L"Повторить"),[this](){show();});
            return;
        }
        route.cache=json;
        if(route.sort==L"channels"||route.sort==L"playlists"){collections(json);return;}
        auto videos=parseVideos(json);
        if(videos.empty()){status->Text=tr(L"Нет результатов.");return;}
        status->Visibility=Visibility::Collapsed;
        if(route.screen==Shorts){
            stop();queue=videos;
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
        if(route.screen==Alerts&&body->Children->Size==2){status->Visibility=Visibility::Visible;status->Text=tr(L"Пока пусто");}
        if((route.screen==SearchPage||route.screen==Channel)&&route.nextToken&&!route.nextToken->IsEmpty()&&route.page<20)
            action(body,tr(L"Далее →"),[this](){Route next(route.screen,route.query,route.sort,route.page+1);next.token=route.nextToken;go(next);});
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
        Str ids=L"";
        if(route.screen==Home){
            top(L"YouTube");
            auto tabs=row();
            action(tabs,tr(L"Все"),[this](){tab(Home);},0x595959);
            for(auto name:{L"Музыка",L"Игры",L"Технологии",L"Кино",L"Спорт",L"Новости"}){
                Str term=tr(name);
                action(tabs,term,[this,term](){search(term);});
            }
              if(classic||modern)strip(header,tabs);else strip(body,tabs);
        }else if(route.screen==Subscriptions||route.screen==Alerts){
            top(route.screen==Alerts?tr(L"Уведомления"):tr(L"Подписки"));
            auto channels=row();

            for(auto it=ApplicationData::Current->LocalSettings->Values->First();it->HasCurrent;it->MoveNext()){
                auto entry=it->Current;
                auto key=entry->Key;
                if(key->Length()!=25||key->Data()[0]!='@')continue;
                Str id=ref new String(key->Data()+1);
                if(ids->Length()<500)ids=ids+id+L",";
                action(channels,safe_cast<Str>(entry->Value),[this,id](){go(Route(Channel,id));});
            }
            if(ids->IsEmpty()){note(body,tr(L"Подпишитесь на канал под видео."));return;}
            strip(body,channels);

        }else if(route.screen!=Shorts){
            bool channel=route.screen==Channel;
            top(channel?tr(L"Канал"):tr(L"Поиск"));
            if(!channel)searchBox();
            if(route.query->IsEmpty()){
                note(body,tr(L"Недавние запросы"),18,0xffffff);
                for(int i=0;i<8;i++){
                    auto q=setting(L"query"+i.ToString());
                    if(q)action(body,q,[this,q](){search(q);});
                }
                action(body,tr(L"Очистить"),[this](){
                    for(int i=0;i<8;i++)erase(L"query"+i.ToString());
                    show();
                });
                return;
            }
            auto tabs=row();
            filter(tabs,tr(L"Видео"),L"");
            action(tabs,L"Shorts",[this,channel](){
                if(channel)go(Route(Channel,route.query,L"shorts"));
                else go(Route(Shorts,route.query));
            });
            filter(tabs,tr(L"Эфиры"),channel?L"streams":L"live");
            if(!channel){filter(tabs,tr(L"Сначала новые"),L"date");filter(tabs,tr(L"Просмотры"),L"views");}
            filter(tabs,tr(L"Плейлисты"),L"playlists");
            if(!channel)filter(tabs,tr(L"Каналы"),L"channels");
            if(classic||modern)strip(header,tabs);else strip(body,tabs);
        }
        status->Text=tr(L"Загрузка…");
        body->Children->Append(status);
        if(route.cache)render(route.cache);
        else directFeed(ids);
    }
#include "Account.h"
#include "Library.h"
#include "Playback.h"

    Grid^ overlay;
    void theme(){
        light=classic&&on(L"light");
        root->RequestedTheme=classic?(light?ElementTheme::Light:ElementTheme::Dark):ElementTheme::Default;
        root->Background=color(0x101010);
    }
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
        if(modern&&menuOpen){
            auto pane=ref new StackPanel();
            pane->Background=color(0x202020);
            pane->Width=Window::Current->Bounds.Width*0.72;
            pane->HorizontalAlignment=HorizontalAlignment::Left;
            Grid::SetRow(pane,1);
            Screen views[]={Home,Shorts,Subscriptions,Library,History,Later,Downloads,Settings};
            const wchar_t* labels[]={L"Главная",L"Shorts",L"Подписки",L"Вы",L"История",L"Позже",L"Скачанные",L"Настройки"};
            for(int i=0;i<8;i++){
                Screen view=views[i];
                action(pane,tr(labels[i]),[this,view](){menuOpen=false;go(view);});
            }
            overlay->Children->Append(pane);
        }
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
        player.view()->CurrentStateChanged+=ref new RoutedEventHandler([this](Object^,RoutedEventArgs^){syncAudio();});
        companion->MediaOpened+=ref new RoutedEventHandler([this](Object^,RoutedEventArgs^){syncAudio();});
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
            if(selectedVideo&&!useRanges(false))status->Text=L"YouTube • ошибка воспроизведения MP4";
        });
        surface->ManipulationMode=XInput::ManipulationModes::TranslateY;
        surface->ManipulationCompleted+=ref new XInput::ManipulationCompletedEventHandler(
            [this](Object^,XInput::ManipulationCompletedRoutedEventArgs^ e){
                if(!vertical||route.screen!=Watch)return;
                float y=e->Cumulative.Translation.Y;
                if(y<-50)advance(1);
                if(y>50)advance(-1);
            });
        Window::Current->SizeChanged+=ref new WindowSizeChangedEventHandler([this](Object^,Core::WindowSizeChangedEventArgs^ e){
            if(route.screen!=Watch)return;
            surface->Width=e->Size.Width;
            if(vertical)surface->Height=e->Size.Height-80;
            else{
                surface->Height=e->Size.Width*9/16;
                if(on(L"rotate"))player.view()->IsFullWindow=e->Size.Width>e->Size.Height;
            }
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
    void launch(Str id){
        if(validId(id))play(Video(id,id));
    }
    Shell():modern(mobile10()),menuOpen(false),serial(0),cursor(0),mini(false),vertical(false),resume(0),lastSaved(-1),active(false){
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
        separate=false;
        companion=ref new MediaElement();
        companion->AutoPlay=false;
        companion->Width=1;
        companion->Height=1;
        companion->IsHitTestVisible=false;
        companion->MediaFailed+=ref new ExceptionRoutedEventHandler([this](Object^,ExceptionRoutedEventArgs^){
            if(separate&&!useRanges(true))status->Text=L"YouTube • AAC недоступно";
        });
        surface->Children->Append(companion);
        surface->Children->Append(player.view());
        caption=label(L"",17);
        caption->VerticalAlignment=VerticalAlignment::Bottom;
        caption->HorizontalAlignment=HorizontalAlignment::Center;
        caption->Margin=Thickness(8,0,8,35);
        caption->IsHitTestVisible=false;
        surface->Children->Append(caption);
        shortsTools=ref new StackPanel();
        shortsTools->HorizontalAlignment=HorizontalAlignment::Right;
        shortsTools->VerticalAlignment=VerticalAlignment::Bottom;
        shortsTools->Margin=Thickness(0,0,6,56);
        surface->Children->Append(shortsTools);
        shortsTitle=label(L"",15);
        shortsTitle->VerticalAlignment=VerticalAlignment::Bottom;
        shortsTitle->Margin=Thickness(12,0,76,15);
        shortsTitle->MaxLines=3;
        shortsTitle->IsHitTestVisible=false;
        surface->Children->Append(shortsTitle);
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
        root->Margin=Thickness(0,24,0,4);
        Window::Current->Content=root;
        events();
        auto selected=setting(L"lang");
        if(selected)for(unsigned i=0;i<_countof(translations);++i)
            if(!wcscmp(selected->Data(),translations[i].tag))language=i;
        classic=setting(L"style")&&!wcscmp(setting(L"style")->Data(),L"common");
        if(!setting(L"style"))save(L"style",L"system");
        theme();
        shortsTitle->Foreground=color(0xfefefe);
        caption->Foreground=color(0xfefefe);
        if(!setting(L"migrated")){
            Videos old;
            for(auto it=ApplicationData::Current->LocalSettings->Values->First();it->HasCurrent;it->MoveNext()){
                auto entry=it->Current;
                if(entry->Key->Length()==12&&entry->Key->Data()[0]=='#')
                    old.push_back(Video(ref new String(entry->Key->Data()+1),safe_cast<Str>(entry->Value)));
            }
            for(auto v:old)remember(L"favorites",v);
            save(L"migrated",L"1");
        }
        erase(L"server");
        show();
    }
};
