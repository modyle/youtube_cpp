// Presentation and lifetime of the single shared MediaElement.
    void stop(){
        timer->Stop();
        mini=false;
        player.close();
        playing=Video();
        caption->Text=L"";
        lines.clear();segments.clear();
        queue.clear();
        vertical=false;
    }
    void play(Video v){
        auto results=parseVideos(route.cache);
        stop();
        queue=results;
        cursor=0;
        for(unsigned i=0;i<queue.size();i++)if(queue[i].id==v.id)cursor=i;
        vertical=route.sort==L"shorts";
        playing=v;
        if(route.screen==Watch)show();
        else go(Watch);
    }
    void advance(int direction){
        int next=int(cursor)+direction;
        if(next<0||next>=int(queue.size()))return;
        cursor=next;
        playing=queue[cursor];
        show();
    }
    void seekTo(double seconds){
        auto media=player.view();
        if(media->CanSeek){
            TimeSpan t;t.Duration=(__int64)(seconds*10000000);
            media->Position=t;
        }
    }
    void tick(){
        if(!playing.id)return;
        int now=int(player.view()->Position.Duration/10000);
        if(now/10000!=lastSaved&&!on(L"incognito")){
            lastSaved=now/10000;
            int seconds=now/1000;
            save(L"pos:"+playing.id,seconds.ToString());
        }
        for(auto& seg:segments)if(seg.start<=now&&now<seg.end){seekTo(seg.end/1000.0);break;}
        Str line=L"";
        for(auto& cue:lines){
            if(cue.start>now)break;
            if(now<cue.end)line=cue.text;
        }
        if(caption->Text!=line)caption->Text=line;
    }
    void loadCues(Str path,bool sponsor){
        get(path,[this,sponsor](Str data){
            auto& target=sponsor?segments:lines;
            target.clear();
            if(data)for(auto p=tj_first(data->Data());p;p=tj_next(p))target.push_back(Cue(p));
            if(!sponsor)status->Text=target.empty()?tr(L"Субтитры недоступны"):tr(L"Субтитры включены");
        });
    }
    void share(){
        shareUrl=L"https://youtu.be/"+playing.id;
        DataTransferManager::ShowShareUI();
    }
    void comments(Panel^ panel){
        panel->Children->Clear();
        note(panel,tr(L"Загрузка комментариев…"));
        get(L"/comments?id="+playing.id,[panel](Str data){
            panel->Children->Clear();
            if(data)for(auto p=tj_first(data->Data());p;p=tj_next(p)){
                note(panel,field(p,L"author")+L"   ·   "+field(p,L"likes")+L" ♥",13);
                note(panel,field(p,L"text"),16,0xffffff);
            }
            if(!panel->Children->Size)note(panel,tr(L"Нет доступных комментариев."));
        });
    }
    void rating(Str choice){
        Str key=L"rating:"+playing.id;
        if(setting(key)==choice){erase(key);forget(L"liked",playing.id);status->Text=tr(L"Оценка снята");return;}
        save(key,choice);
        if(choice==L"like")remember(L"liked",playing);
        else forget(L"liked",playing.id);
        status->Text=choice==L"like"?tr(L"Понравилось • на устройстве"):tr(L"Не понравилось • на устройстве");
    }

    void settingsPanel(Panel^ panel,Str data){
        panel->Children->Clear();
        note(panel,tr(L"Скорость"));
        auto speeds=row();
        for(double speed:{0.5,0.75,1.0,1.25,1.5,2.0})
            action(speeds,speed.ToString()+L"×",[this,speed](){player.view()->PlaybackRate=speed;});
        strip(panel,speeds);
        if(!data)return;
        auto choices=row();
        for(auto p=tj_first(tj_field(data->Data(),L"quality"));p;p=tj_next(p)){
            Str quality=value(p);
            action(choices,quality+L"p",[this,quality](){
                resume=player.view()->Position.Duration/10000000.0;
                player.open(base+L"/media/"+playing.id+L"?quality="+quality);
            });
        }
        if(choices->Children->Size){note(panel,tr(L"Качество"));strip(panel,choices);}
        auto languages=row();
        action(languages,tr(L"Выкл."),[this](){lines.clear();caption->Text=L"";});
        for(auto p=tj_first(tj_field(data->Data(),L"languages"));p;p=tj_next(p)){
            Str lang=value(p);
            action(languages,lang,[this,lang](){loadCues(L"/captions?id="+playing.id+L"&lang="+Uri::EscapeComponent(lang),false);});
        }
        note(panel,tr(L"Субтитры"));strip(panel,languages);
    }
    void details(Panel^ panel,Str data){
        if(!data)return;
        Video info(data->Data());
        if(info.id!=playing.id)return;
        if(!info.author->IsEmpty())playing.author=info.author;
        playing.channel=info.channel;
        if(vertical)shortsTitle->Text=playing.author+L"\n"+playing.title;
        panel->Children->Clear();
        note(panel,field(data->Data(),L"date")+L"  ·  "+info.views+tr(L" просмотров   ·   ♥ ")+field(data->Data(),L"likes"),14);
        if(info.channel->Length()==24){
            auto channel=row();
            auto name=action(channel,playing.author,[this,info](){minimize();go(Route(Channel,info.channel));});
            name->MaxWidth=Window::Current->Bounds.Width-160;
            Str key=L"@"+info.channel;
            auto sub=action(channel,setting(key)?tr(L"Вы подписаны"):tr(L"Подписаться"),[](){},accent);
            sub->Click+=ref new RoutedEventHandler([this,key](Object^ sender,RoutedEventArgs^){
                if(setting(key))erase(key);else save(key,playing.author);
                safe_cast<Button^>(sender)->Content=setting(key)?tr(L"Вы подписаны"):tr(L"Подписаться");
                status->Text=tr(L"Подписки на этом устройстве обновлены");
            });
            strip(panel,channel);
        }
        auto more=ref new StackPanel();
        action(panel,tr(L"Описание и главы"),[this,more,data](){
            if(more->Children->Size){more->Children->Clear();return;}
            note(more,field(data->Data(),L"description"));
            for(auto p=tj_first(tj_field(data->Data(),L"chapters"));p;p=tj_next(p)){
                int at=_wtoi(field(p,L"at")->Data());
                action(more,field(p,L"title"),[this,at](){seekTo(at);});
            }
        });
        panel->Children->Append(more);
    }
    void minimize(){
        mini=true;
        if(!back())tab(Home);
    }
    void miniBar(){
        surface->Visibility=Visibility::Visible;
        surface->Width=102;
        surface->Height=58;
        surface->HorizontalAlignment=HorizontalAlignment::Left;
        player.view()->AreTransportControlsEnabled=false;
        auto controls=row();
        controls->Margin=Thickness(106,0,0,0);
        auto open=action(controls,playing.title,[this](){go(Watch);});
        open->MaxWidth=Window::Current->Bounds.Width-205;
        tool(controls,L"pause",L"",[this](){player.toggle();});
        action(controls,L"×",[this](){stop();show();});
        Grid::SetRow(controls,2);
        overlay->Children->Append(controls);
    }

    void watch(){
        bool continuing=mini;
        mini=false;
        surface->Visibility=Visibility::Visible;
        auto media=player.view();
        media->AreTransportControlsEnabled=true;
        surface->Height=vertical?Window::Current->Bounds.Height*0.68:Window::Current->Bounds.Width*9/16;
        if(vertical&&classic){
            media->AreTransportControlsEnabled=false;
            surface->Height=Window::Current->Bounds.Height-52;
            shortsTitle->Visibility=Visibility::Visible;
            shortsTitle->Text=playing.title;
            tool(shortsTools,L"pause",L"",[this](){player.toggle();});
            tool(shortsTools,L"like",tr(L"Лайк"),[this](){rating(L"like");},true);
            tool(shortsTools,L"dislike",tr(L"Дизлайк"),[this](){rating(L"dislike");},true);
            tool(shortsTools,L"comments",tr(L"Обсудить"),[this](){
                surface->Height=Window::Current->Bounds.Height*0.48;
                body->Children->Clear();
                comments(body);
            },true);
            tool(shortsTools,L"share",tr(L"Поделиться"),[this](){share();},true);
            tool(shortsTools,L"more",L"",[this](){surface->Height=Window::Current->Bounds.Height*0.48;});
            navigation();
        }
        if(!continuing){
            lines.clear();segments.clear();
            caption->Text=L"";
            lastSaved=-1;
            auto position=setting(L"pos:"+playing.id);
            resume=position&&on(L"resume")&&!vertical?_wtoi(position->Data()):0;
            Str offline=setting(L"downloads");
            bool local=offline&&wcsstr(offline->Data(),playing.id->Data());
            try{player.open(local?L"ms-appdata:///local/"+playing.id+L".mp4":base+L"/media/"+playing.id);}
            catch(Exception^){status->Text=tr(L"Ошибка запуска видео");}
            if(!on(L"incognito"))remember(L"history",playing);
            timer->Start();
            if(on(L"sponsor"))loadCues(L"/skip?id="+playing.id,true);
        }
        auto controls=row();
        tool(controls,L"mini-player",L"",[this](){minimize();});
        if(vertical){
            action(controls,L"↑",[this](){advance(-1);});
            action(controls,L"↓",[this](){advance(1);});
        }else{
            action(controls,L"−10",[this](){player.seek(-10);});
            tool(controls,L"pause",L"",[this](){player.toggle();});
            action(controls,L"+10",[this](){player.seek(10);});
        }
        tool(controls,L"fullscreen",L"",[this](){player.view()->IsFullWindow=true;});
        auto sheet=ref new StackPanel();
        tool(controls,L"settings",L"",[this,sheet](){settingsPanel(sheet,route.cache);});
        if(!vertical||!classic)strip(footer,controls);else strip(body,controls);
        note(body,playing.title,18,0xffffff);
        if(!vertical&&queue.size()>1){
            auto next=row();
            int number=cursor+1;
            int total=int(queue.size());
            action(next,L"‹",[this](){advance(-1);});
            note(next,number.ToString()+L" / "+total.ToString());
            action(next,tr(L"Следующее ›"),[this](){advance(1);});
            strip(body,next);
        }
        auto meta=ref new StackPanel();
        body->Children->Append(meta);
        note(meta,playing.author);
        auto bar=row();
        tool(bar,L"like",L"",[this](){rating(L"like");});
        tool(bar,L"dislike",L"",[this](){rating(L"dislike");});
        tool(bar,L"comments",L"",[this,sheet](){comments(sheet);});
        tool(bar,L"share",L"",[this](){share();});
        tool(bar,L"save",L"",[this,sheet](){savePanel(sheet);});
        tool(bar,L"download",L"",[this](){download();});
        if(pairing)action(bar,L"YouTube",[this,sheet](){cloudVideo(sheet);},accent);
        strip(body,bar);
        body->Children->Append(status);
        body->Children->Append(sheet);
        if(on(L"dislikes"))get(L"/dislikes?id="+playing.id,[this](Str data){
            if(data)status->Text=tr(L"Дизлайки: ")+field(data->Data(),L"dislikes");
        });
        get(L"/details?id="+playing.id,[this,meta](Str data){route.cache=data;details(meta,data);});
        if(!vertical){
            auto related=ref new StackPanel();
            body->Children->Append(related);
            get(L"/related?id="+playing.id,[this,related](Str data){
                auto results=parseVideos(data);
                if(results.empty())return;
                note(related,tr(L"Похожие видео"),19,0xffffff);
                if(queue.empty()){queue.push_back(playing);cursor=0;}
                if(cursor+1==queue.size())queue.insert(queue.end(),results.begin(),results.end());
                for(auto v:results)card(related,v,true);
            });
        }
    }

