// Library and offline storage methods of Shell.
    void remember(Str group,Video v){
        Str order=setting(group);
        Str updated=v.id;
        if(order){
            for(unsigned i=0;i+11<=order->Length()&&updated->Length()<1100;i+=11){
                Str id=ref new String(order->Data()+i,11);
                if(id!=v.id)updated=updated+id;
            }
        }
        save(group,updated);
        save(L"title:"+v.id,v.title);
    }
    Videos list(Str group){
        Videos items;
        auto order=setting(group);
        if(order)for(unsigned i=0;i+11<=order->Length();i+=11){
            Str id=ref new String(order->Data()+i,11);
            auto title=setting(L"title:"+id);
            if(title)items.push_back(Video(id,title));
        }
        return items;
    }
    void forget(Str group,Str id){
        Str updated=L"";
        for(auto item:list(group))if(item.id!=id)updated=updated+item.id;
        save(group,updated);
    }
    void library(){
        if(route.screen==Library){
            top(tr(L"Вы"));
            profile();
            note(body,tr(L"На этом устройстве"),20,0xffffff);
            action(body,tr(L"История просмотров"),[this](){go(History);});
            action(body,tr(L"Посмотреть позже"),[this](){go(Later);});
            action(body,tr(L"Понравившиеся"),[this](){go(Liked);});
            action(body,tr(L"Избранное"),[this](){go(Favorites);});
            action(body,tr(L"Плейлисты"),[this](){go(Playlists);});
            tool(body,L"download",tr(L"Скачанные"),[this](){go(Downloads);});
            tool(body,L"settings",tr(L"Настройки"),[this](){go(Settings);});
            return;
        }
        if(route.screen==Playlists){
            top(tr(L"Плейлисты"));
            for(auto it=ApplicationData::Current->LocalSettings->Values->First();it->HasCurrent;it->MoveNext()){
                auto key=it->Current->Key;
                if(key->Length()>3&&!wcsncmp(key->Data(),L"pl:",3)){
                    Str name=ref new String(key->Data()+3);
                    action(body,name,[this,key](){go(Route(LocalList,key));});
                }
            }
            note(body,tr(L"Создайте список под видео или откройте ссылку на плейлист YouTube через поиск."));
            return;
        }
        Str group=L"history";
        Str title=tr(L"История");
        switch(route.screen){
        case Favorites: group=L"favorites";title=tr(L"Избранное");break;
        case Downloads: group=L"downloads";title=tr(L"Скачанные");break;
        case Later: group=L"later";title=tr(L"Позже");break;
        case Liked: group=L"liked";title=tr(L"Понравившиеся");break;
        case LocalList: group=route.query;title=ref new String(group->Data()+3);break;
        default: break;
        }
        top(title);
        auto items=list(group);
        if(items.empty())note(body,tr(L"Пока пусто"));
        if(route.screen==History)action(body,tr(L"Очистить историю"),[this](){
            for(auto v:list(L"history"))erase(L"pos:"+v.id);
            erase(L"history");show();
        });
        if(route.screen==LocalList&&!items.empty())action(body,tr(L"Воспроизвести все"),[this,items](){
            stop();queue=items;cursor=0;vertical=false;playing=queue[0];go(Watch);
        },accent);
        for(auto v:items){
            card(body,v,true);
            action(body,tr(L"Удалить"),[this,v,group](){
                if(group==L"downloads"){
                    if(setting(L"dual:"+v.id))removeFile(v.id+L".m4a");
                    erase(L"dual:"+v.id);
                    removeFile(v.id+L".mp4");
                }
                if(group==L"liked")erase(L"rating:"+v.id);
                if(group==L"history")erase(L"pos:"+v.id);
                forget(group,v.id);
                show();
            });
        }
        restoreOffset();
    }

    void removeFile(Str name){
        auto file=ApplicationData::Current->LocalFolder->GetFileAsync(name);
        file->Completed=ref new AsyncOperationCompletedHandler<StorageFile^>(
            [](IAsyncOperation<StorageFile^>^ op,AsyncStatus state){
                if(state==AsyncStatus::Completed)op->GetResults()->DeleteAsync();
            });
    }
    void download(){
        Video v=playing;
        if(setting(L"downloads")&&wcsstr(setting(L"downloads")->Data(),v.id->Data())){
            status->Text=tr(L"Видео уже скачано.");return;
        }
        if(active){status->Text=tr(L"Дождитесь окончания загрузки.");return;}
        if(!selectedVideo||!wcsncmp(selectedVideo->Data(),L"ms-appdata:",11))return;
        downloadTrack(v,selectedVideo,selectedAudio);
    }
    void downloadTrack(Video v,Str source,Str audio,bool second=false){
        auto url=ref new Uri(source);
        auto dispatcher=root->Dispatcher;
        active=true;
        status->Text=tr(L"Загрузка…");
        auto create=ApplicationData::Current->LocalFolder->CreateFileAsync(v.id+(second?L".m4a":L".mp4"),CreationCollisionOption::ReplaceExisting);
        create->Completed=ref new AsyncOperationCompletedHandler<StorageFile^>(
            [this,v,url,dispatcher,audio,second](IAsyncOperation<StorageFile^>^ op,AsyncStatus state){
                try{
                    auto file=op->GetResults();
                    auto downloader=ref new BackgroundDownloader();
                    auto transfer=downloader->CreateDownload(url,file);
                    transfer->StartAsync()->Completed=ref new AsyncOperationWithProgressCompletedHandler<DownloadOperation^,DownloadOperation^>(
                        [this,v,dispatcher,file,audio,second](IAsyncOperationWithProgress<DownloadOperation^,DownloadOperation^>^ result,AsyncStatus outcome){
                            bool ok=false;
                            try{
                                if(outcome==AsyncStatus::Completed){
                                    auto response=result->GetResults()->GetResponseInformation();
                                    ok=response->StatusCode==200||response->StatusCode==206;
                                }
                            }catch(Exception^){}
                            if(!ok)file->DeleteAsync();
                            dispatcher->RunAsync(Core::CoreDispatcherPriority::Normal,ref new Core::DispatchedHandler([this,v,ok,audio,second](){
                                if(ok&&!second&&audio&&!audio->IsEmpty()){downloadTrack(v,audio,nullptr,true);return;}
                                if(!ok&&second)removeFile(v.id+L".mp4");
                                if(ok&&second)save(L"dual:"+v.id,L"1");
                                active=false;
                                if(ok)remember(L"downloads",v);
                                if(playing.id==v.id)status->Text=ok?tr(L"Скачано"):tr(L"Ошибка загрузки");
                                if(route.screen==Downloads)show();
                            }));
                        });
                }catch(Exception^){
                    dispatcher->RunAsync(Core::CoreDispatcherPriority::Normal,ref new Core::DispatchedHandler([this](){
                        active=false;status->Text=tr(L"Не удалось сохранить файл.");
                    }));
                }
            });
    }
    bool active;
    void savePanel(Panel^ panel){
        panel->Children->Clear();
        for(auto key:{L"favorites",L"later"}){
            Str group=ref new String(key);
            action(panel,group==L"favorites"?tr(L"В избранное"):tr(L"Посмотреть позже"),[this,group](){
                remember(group,playing);status->Text=tr(L"Сохранено");
            });
        }
        auto name=ref new TextBox();
        name->PlaceholderText=tr(L"Название плейлиста");
        name->MaxLength=48;
        panel->Children->Append(name);
        action(panel,tr(L"Добавить в плейлист"),[this,name](){
            if(!name->Text->IsEmpty()){remember(L"pl:"+name->Text,playing);status->Text=tr(L"Сохранено");}
        });
    }

