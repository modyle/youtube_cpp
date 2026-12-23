    yt::Sources sources;
    MediaElement^ companion;
    bool separate;
    Str selectedVideo,selectedAudio;
    typedef network::Reply Reply;
    void post(const yt::Request& request,Reply done){
        auto dispatcher=root->Dispatcher;
        unsigned current=serial;
        network::send(http,request,[this,dispatcher,current,done](Str data){
            dispatcher->RunAsync(Core::CoreDispatcherPriority::Normal,ref new Core::DispatchedHandler([this,current,done,data](){
                if(current==serial)done(data);
            }));
        });
    }
    void subscriptionPage(yt::S ids,yt::S items,Reply done){
        if(ids.size()<24){done(network::stringOf(L"["+items+L"]"));return;}
        auto request=yt::feed(ids.substr(0,24),L"");
        post(request,[this,ids,items,done](Str json){
            auto next=items;
            if(json){
                auto rows=yt::list(json->Data(),L"",3);
                if(rows.size()>2)yt::add(next,rows.substr(1,rows.size()-2));
            }
            subscriptionPage(ids.size()>25?ids.substr(25):L"",next,done);
        });
    }
    void directFeed(Str ids){
        if(route.screen==Subscriptions||route.screen==Alerts){
            subscriptionPage(ids->Data(),L"",[this](Str items){render(items);});
            return;
        }
        yt::S sort=route.screen==Shorts?L"shorts":route.sort->Data();
        yt::S query=route.query->Data();
        if(route.screen==Shorts&&query.empty())query=L"shorts";
        auto request=route.screen==Home?yt::Request(L"browse",L"\"browseId\":\"FEwhat_to_watch\""):
            yt::feed(query,sort,route.token?route.token->Data():L"");
        post(request,[this,request,sort](Str data){
            if(!data){render(nullptr);return;}
            if(request.method==L"player"){
                yt::Sources result;
                result.parse(data->Data());
                render(network::stringOf(L"["+result.details+L"]"));
                return;
            }
            auto items=yt::list(data->Data(),sort);
            if(route.screen==Home&&items==L"[]"){
                post(yt::feed(language?L"Popular videos today":L"Популярное сегодня",L""),[this](Str feed){
                    render(feed?network::stringOf(yt::list(feed->Data())):nullptr);
                });
                return;
            }
            if(route.screen==Channel){
                auto header=yt::find(data->Data(),L"pageHeaderRenderer");
                auto name=yt::str(header,L"pageTitle");
                if(!name.empty()){
                    auto id=route.query;
                    auto title=network::stringOf(name);
                    auto line=row();
                    auto metadata=yt::find(data->Data(),L"channelMetadataRenderer");
                    auto photo=tj_first(tj_field(tj_field(metadata,L"avatar"),L"thumbnails"));
                    auto url=yt::str(photo,L"url");
                    if(url.find(L"https://yt3.googleusercontent.com/")==0||url.find(L"https://yt3.ggpht.com/")==0){
                        auto avatar=ref new Image();
                        avatar->Width=56;
                        avatar->Height=56;
                        avatar->Source=ref new Imaging::BitmapImage(ref new Uri(network::stringOf(url)));
                        line->Children->Append(avatar);
                    }
                    auto channelName=label(title,22);
                    channelName->MaxWidth=Window::Current->Bounds.Width-90;
                    line->Children->Append(channelName);
                    body->Children->Append(line);
                    auto about=yt::str(metadata,L"description");
                    if(!about.empty()){
                        auto summary=label(network::stringOf(about),14,0xaaaaaa);
                        summary->MaxLines=3;
                        summary->Tapped+=ref new XInput::TappedEventHandler([](Object^ sender,XInput::TappedRoutedEventArgs^){
                            auto block=safe_cast<TextBlock^>(sender);
                            block->MaxLines=block->MaxLines?0:3;
                        });
                        body->Children->Append(summary);
                    }
                    Str key=L"@"+id;
                    auto sub=action(body,setting(key)?tr(L"Вы подписаны"):tr(L"Подписаться"),[](){});
                    sub->Click+=ref new RoutedEventHandler([key,title](Object^ sender,RoutedEventArgs^){
                        if(setting(key))erase(key);else save(key,title);
                        safe_cast<Button^>(sender)->Content=setting(key)?tr(L"Вы подписаны"):tr(L"Подписаться");
                    });
                }
            }
            route.nextToken=network::stringOf(yt::continuation(data->Data()));
            render(network::stringOf(items));
        });
    }
    void directComments(Reply done){
        post(yt::video(L"next",playing.id->Data()),[this,done](Str data){
            if(!data){done(nullptr);return;}
            yt::S token;
            for(auto p=yt::find(data->Data(),L"itemSectionRenderer");p;p=yt::find(p+1,L"itemSectionRenderer")){
                if(yt::str(p,L"targetId")!=L"comments-section")continue;
                token=yt::str(yt::find(p,L"continuationCommand"),L"token");
                break;
            }
            if(token.empty()){done(nullptr);return;}
            post(yt::Request(L"next",L"\"continuation\":"+yt::quote(token)),[done](Str page){
                done(page?network::stringOf(yt::comments(page->Data())):nullptr);
            });
        });
    }
    void directPlayer(Reply done,bool retry=false){
        post(yt::video(L"player",playing.id->Data(),retry),[this,done,retry](Str data){
            if(!data){done(nullptr);return;}
            sources.parse(data->Data());
            yt::S v,a;
            if(!retry&&!sources.select(360,L"",v,a)){directPlayer(done,true);return;}
            done(network::stringOf(sources.details));
        });
    }
    void closeTracks(){
        separate=false;
        companion->Stop();
        companion->Source=nullptr;
        selectedVideo=selectedAudio=nullptr;
        player.close();
    }
    bool usedRangeVideo,usedRangeAudio;
    bool useRanges(bool sound){
        Str url=sound?selectedAudio:selectedVideo;
        if(!url||(sound?usedRangeAudio:usedRangeVideo))return false;
        auto found=sources.lengths.find(url->Data());
        if(found==sources.lengths.end()||!found->second)return false;
        if(sound)usedRangeAudio=true;else usedRangeVideo=true;
        try{
            auto stream=ref new Tube::RangeStream(url,found->second);
            (sound?companion:player.view())->SetSource(stream,sound?L"audio/mp4":L"video/mp4");
            return true;
        }catch(Exception^){return false;}
    }
    void startTracks(Str video,Str audio){
        closeTracks();
        selectedVideo=video;
        selectedAudio=audio;
        separate=audio&&!audio->IsEmpty();
        usedRangeVideo=usedRangeAudio=false;
        if(separate&&(!modern||!useRanges(true)))companion->Source=ref new Uri(audio);
        if(!modern||!useRanges(false))player.open(video);
    }
    void playDirect(){
        yt::S v,a;
        if(!sources.select(_wtoi(qualityChoice->Data()),audioChoice->Data(),v,a)){
            status->Text=sources.error.empty()?L"YouTube • нет совместимого потока":network::stringOf(sources.error);
            return;
        }
        try{startTracks(network::stringOf(v),network::stringOf(a));}
        catch(Exception^){status->Text=tr(L"Ошибка запуска видео");}
    }
    void syncAudio(){
        if(!separate)return;
        auto media=player.view();
        auto state=companion->CurrentState;
        if(media->CurrentState!=MediaElementState::Playing){
            if(state==MediaElementState::Playing)companion->Pause();
            return;
        }
        if(state==MediaElementState::Stopped&&media->Position.Duration==0){companion->Play();return;}
        if(state==MediaElementState::Closed||state==MediaElementState::Opening||state==MediaElementState::Buffering)return;
        auto delta=media->Position.Duration-companion->Position.Duration;
        if(companion->CanSeek&&(delta>1100000||delta< -1100000)){
            auto target=media->Position;
            if(delta>0)target.Duration+=650000;
            companion->Position=target;
        }
        if(state!=MediaElementState::Playing)companion->Play();
        if(companion->PlaybackRate!=media->PlaybackRate)companion->PlaybackRate=media->PlaybackRate;
        companion->IsMuted=media->IsMuted;
        companion->Volume=media->Volume;
    }
