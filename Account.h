// Optional HTTPS pairing with the desktop OAuth session.
    Str pairing;
    template<class F> void account(Str op,Str id,Str input,F callback){
        if(!pairing||!base||wcsncmp(base->Data(),L"https://",8)){
            status->Text=tr(L"Для подключения Google нужен адрес HTTPS и код ПК.");return;
        }
        Str form=L"token="+Uri::EscapeComponent(pairing)+L"&op="+op+L"&id="+Uri::EscapeComponent(id)+L"&value="+Uri::EscapeComponent(input);
        auto data=ref new HttpStringContent(form,Windows::Storage::Streams::UnicodeEncoding::Utf8,L"application/x-www-form-urlencoded");
        auto dispatcher=root->Dispatcher;
        unsigned current=serial;
        auto finish=[this,dispatcher,current,callback](Str json){
            dispatcher->RunAsync(Core::CoreDispatcherPriority::Normal,ref new Core::DispatchedHandler([this,current,callback,json](){
                if(current!=serial)return;
                if(!json||!tj_valid(json->Data())){
                    status->Text=tr(L"Ошибка Google. Проверьте код, доступ и подключение HTTPS.");return;
                }
                status->Text=L"";
                callback(json);
            }));
        };
        status->Text=L"YouTube…";
        auto request=http->PostAsync(ref new Uri(base+L"/account"),data);
        request->Completed=ref new AsyncOperationWithProgressCompletedHandler<HttpResponseMessage^,HttpProgress>(
            [finish](IAsyncOperationWithProgress<HttpResponseMessage^,HttpProgress>^ op,AsyncStatus state){
                try{
                    auto response=op->GetResults();
                    if(!response->IsSuccessStatusCode){finish(nullptr);return;}
                    response->Content->ReadAsStringAsync()->Completed=ref new AsyncOperationWithProgressCompletedHandler<Str,unsigned long long>(
                        [finish](IAsyncOperationWithProgress<Str,unsigned long long>^ read,AsyncStatus state){
                            try{finish(read->GetResults());}catch(Exception^){finish(nullptr);}
                        });
                }catch(Exception^){finish(nullptr);}
            });
    }
    void submit(Str op,Str id,Str input){
        account(op,id,input,[this](Str){status->Text=tr(L"Готово • YouTube");});
    }
    void cloudLists(Panel^ panel,Str op,bool add=false){
        account(op,L"",L"",[this,panel,op,add](Str data){
            panel->Children->Clear();
            if(op==L"liked"){
                for(auto v:parseVideos(data))card(panel,v,true);
            }else for(auto p=tj_first(data->Data());p;p=tj_next(p)){
                Str id=field(p,L"id");
                Str title=field(p,L"name");
                action(panel,title,[this,op,id,add](){
                    if(add)submit(L"add",playing.id,id);
                    else go(Route(op==L"subscriptions"?Channel:SearchPage,id));
                });
            }
            if(!panel->Children->Size)note(panel,tr(L"Пока пусто"));
        });
    }
    void profile(){
        body->Children->Append(status);
        if(!pairing){
            auto optional=ref new StackPanel();
            optional->Visibility=Visibility::Collapsed;
            action(body,tr(L"Подключить Google")+L" • OAuth",[optional](){
                optional->Visibility=optional->Visibility==Visibility::Visible?Visibility::Collapsed:Visibility::Visible;
            });
            body->Children->Append(optional);
            auto address=ref new TextBox();
            address->PlaceholderText=L"HTTPS • OAuth (опционально)";
            address->Margin=Thickness(12);
            optional->Children->Append(address);
            auto code=ref new PasswordBox();
            code->PlaceholderText=tr(L"Код подключения с ПК");
            code->Margin=Thickness(12,0,12,0);
            optional->Children->Append(code);
            action(optional,tr(L"Подключить Google"),[this,code,address](){
                try{
                    auto uri=ref new Uri(address->Text);
                    if(uri->SchemeName!=L"https"||uri->Host->IsEmpty())throw ref new InvalidArgumentException();
                    base=L"https://"+uri->Host+L":"+uri->Port.ToString();
                }catch(Exception^){status->Text=L"HTTPS • OAuth";return;}
                if(!code->Password->IsEmpty()){pairing=code->Password;show();}
            });
            return;
        }
        auto name=label(L"Google",20);
        body->Children->Append(name);
        account(L"profile",L"",L"",[name](Str result){name->Text=field(result->Data(),L"name");});
        auto panel=ref new StackPanel();
        auto bar=row();
        action(bar,tr(L"Подписки"),[this,panel](){cloudLists(panel,L"subscriptions");});
        action(bar,tr(L"Плейлисты"),[this,panel](){cloudLists(panel,L"playlists");});
        action(bar,tr(L"Лайки"),[this,panel](){cloudLists(panel,L"liked");});
        action(bar,tr(L"Отключить"),[this](){pairing=nullptr;show();});
        strip(body,bar);
        body->Children->Append(panel);
        auto nameBox=ref new TextBox();
        nameBox->PlaceholderText=tr(L"Новый плейлист YouTube");
        nameBox->MaxLength=100;
        body->Children->Append(nameBox);
        action(body,tr(L"Создать закрытый плейлист"),[this,nameBox](){
            if(!nameBox->Text->IsEmpty())submit(L"playlist",L"",nameBox->Text);
        });
    }
    void cloudVideo(Panel^ panel){
        panel->Children->Clear();
        note(panel,tr(L"Действия от имени аккаунта YouTube"),17,0xffffff);
        auto buttons=row();
        action(buttons,tr(L"Нравится"),[this](){submit(L"rate",playing.id,L"like");});
        action(buttons,tr(L"Не нравится"),[this](){submit(L"rate",playing.id,L"dislike");});
        action(buttons,tr(L"Убрать оценку"),[this](){submit(L"rate",playing.id,L"none");});
        strip(panel,buttons);
        if(playing.channel->Length()==24){
            action(panel,tr(L"Подписаться на YouTube"),[this](){submit(L"follow",playing.channel,L"");});
            action(panel,tr(L"Отписаться на YouTube"),[this](){submit(L"unfollow",playing.channel,L"");});
        }
        auto compose=ref new TextBox();
        compose->MaxLength=1000;
        compose->PlaceholderText=tr(L"Текст комментария или чата");
        panel->Children->Append(compose);
        action(panel,tr(L"Опубликовать комментарий"),[this,compose](){
            if(!compose->Text->IsEmpty())submit(L"comment",playing.id,compose->Text);
        });
        auto result=ref new StackPanel();
        action(panel,tr(L"Открыть / обновить чат"),[this,result](){
            account(L"chat",playing.id,L"",[result](Str data){
                result->Children->Clear();
                for(auto p=tj_first(data->Data());p;p=tj_next(p))note(result,field(p,L"author")+L" • "+field(p,L"text"));
            });
        });
        action(panel,tr(L"Отправить в чат"),[this,compose](){
            if(!compose->Text->IsEmpty())submit(L"send",playing.id,compose->Text);
        });
        action(panel,tr(L"Добавить в плейлист YouTube…"),[this,result](){cloudLists(result,L"playlists",true);});
        panel->Children->Append(result);
    }

