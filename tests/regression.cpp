// Run in a disposable Windows or Wine desktop from the project root.
// The UI thread runs only the handlers under test. Never launch the app,
// send DDC commands, download files or touch the user's settings.
#define _WIN32_WINNT 0x0A00
#include <winsock2.h>
#include <windows.h>
#include <commdlg.h>
#include <cstdio>
#include <string>
static wchar_t chosen[MAX_PATH];
static int answer=IDNO;
static std::wstring question;
static BOOL WINAPI selectTestFile(OPENFILENAMEW *o){wcscpy(o->lpstrFile,chosen);return TRUE;}
static int WINAPI testDialog(HWND,LPCWSTR msg,LPCWSTR,UINT flags){
    if((flags&MB_TYPEMASK)==MB_YESNO){question=msg;return answer;}
    return IDOK;
}
#define GetOpenFileNameW selectTestFile
#define GetSaveFileNameW selectTestFile
#define MessageBoxW testDialog
#include "../stand_reminder.cpp"
#define CHECK(x) do { if(!(x)){printf("FAIL %d: %s\n",__LINE__,#x);return false;} }while(0)
static std::string readBytes(const wchar_t *path){
    FILE *f=_wfopen(path,L"rb");if(!f)return {};
    std::string s;char buf[8192];size_t n;
    while((n=fread(buf,1,sizeof buf,f))!=0)s.append(buf,n);
    fclose(f);return s;
}
static bool stats(){
    SetRegSz(GK_KEY,L"c:\\test=folder\\test.exe",L"PUBG");
    SetRegQ(GT_KEY,L"PUBG",1800);SetRegQ(GD_KEY,L"2025-12-19|PUBG",1800);
    LoadGameLists();RenameGame(L"PUBG",L"pubg");
    auto g=GameStats();
    CHECK(g.total[L"pubg"]==1800&&g.all==1800&&RegQ(GD_KEY,L"2025-12-19|pubg")==1800);
    SetRegQ(GT_KEY,L"Other",90);SetRegQ(GD_KEY,L"2025-12-19|Other",90);
    RenameGame(L"pubg",L"Other");
    CHECK(RegQ(GT_KEY,L"Other")==1890&&RegQ(GD_KEY,L"2025-12-19|Other")==1890);
    CHECK(!RegQ(GT_KEY,L"PUBG"));
    StatAdjustToday(1);time_t now=time(nullptr);
    RemSave(L"one",now,L"Проверка",2,now);
    SetRegQ(QUIT_KEY,L"Test",now);
    ExportStats(nullptr);
    std::string data=readBytes(chosen);
    StatsImport result;
    CHECK(parseStats(data,result)&&result.days==1&&result.total==1);
    CHECK(result.rems.size()==1&&result.rems[0].text==L"Проверка"&&result.rems[0].every==2);
    CHECK(result.gExe.size()==1&&result.gExe[0].first==L"c:\\test=folder\\test.exe");
    CHECK(result.quits.size()==1&&result.gDay.size()==1);
    StatAdjustToday(1);CHECK(StatGet(L"Total")==2);
    CHECK(!ImportStats(nullptr)&&question.find(L"1 день")!=wstring::npos&&StatGet(L"Total")==2);
    answer=IDYES;CHECK(ImportStats(nullptr)&&StatGet(L"Total")==1&&stood(L"Total")==5);
    CHECK(validDay("2024-02-29")&&!validDay("2100-02-29")&&validDay("2000-02-29"));
    auto legacy=statsHeader+"StepsPerDay=6500\r\n";
    for(auto bad:{statsHeader,legacy+"Total=abc\n",legacy+"Rem:a=99999999999999;bad\n",
                 legacy+"2025-02-29=1\n",legacy+"RemR:a=1;0;1;bad\n",data.substr(0,data.size()-1),
                 data.substr(0,data.rfind('\n',data.size()-2)+1)}){
        FILE *f=_wfopen(chosen,L"wb");CHECK(f);fwrite(bad.data(),1,bad.size(),f);fclose(f);
        question.clear();bool badAccepted=ImportStats(nullptr);
        if(badAccepted||!question.empty()||StatGet(L"Total")!=1)
            printf("input %s accepted %d question %s total %lu\n",bad.c_str(),badAccepted,W2U(question).c_str(),StatGet(L"Total"));
        CHECK(!badAccepted&&question.empty()&&StatGet(L"Total")==1);
    }
    for(int i=0;i<50000;++i)legacy+="GameTotal:TestGame"+std::to_string(i)+"=42\r\n";
    FILE *f=_wfopen(chosen,L"wb");CHECK(f);fwrite(legacy.data(),1,legacy.size(),f);fclose(f);
    answer=IDNO;
    CHECK(legacy.size()>1048576&&!ImportStats(nullptr)&&question.find(L"50000")!=wstring::npos);
    CHECK(StatGet(L"Total")==1);
    SetRegSz(REM_KEY,L"oversized",wstring(900,L'A'));
    RemSave(L"two",now,L"Test");CHECK(RemList().size()==2);
    CHECK(NextOccur(946728000,1)>now&&NextOccur(-1,1)==-1);
    CHECK(RoundUp5(1700000101)>1700000101);
    puts("Import, export, large and damaged files, game totals, reminders and dates OK");
    return true;
}
static bool updates(){
    UpdateInfo info;auto manifest=readBytes(L"latest.txt");
    CHECK(parseUpdate(manifest,info)&&info.version==APP_VERSION);
    CHECK(maintenance::matchesFile(L"release\\Napominalka.exe",info.digest));
    CHECK(maintenance::matchesFile(L"release\\Napominalka-"+info.version+L".exe",info.digest));
    CHECK(!maintenance::matchesFile(chosen,info.digest));
    info.digest[0]=info.digest[0]=='f'?'0':'f';
    CHECK(!maintenance::matchesFile(L"release\\Napominalka.exe",info.digest));
    CHECK(!parseUpdate(manifest.substr(0,manifest.size()-8),info));
    manifest[manifest.find("https")]='x';CHECK(!parseUpdate(manifest,info));
    puts("Published metadata, executable digest and rejected mismatches OK");return true;
}
static LRESULT CALLBACK testProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_GSI){gsiEvent(w,(SOCKET)wp,lp);return 0;}
    return DefWindowProcW(w,msg,wp,lp);
}
template<class F> static bool pumpUntil(F done){
    auto stop=GetTickCount64()+2500;
    while(!done()&&GetTickCount64()<stop){
        MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
        Sleep(1);
    }
    return done();
}
static bool game(){
    std::string body=R"({"previously":{"map":{"game_state":"POST_GAME"}},"map":{"game_state":"DOTA_GAMERULES_STATE_GAME_IN_PROGRESS"}})";
    std::string http="POST / HTTP/1.1\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;
    GsiClient frame;
    for(size_t i=0;i<http.size();++i){
        frame.data+=http[i];CHECK(gsiFrame(frame)==(i+1==http.size()?GsiFrame::Complete:GsiFrame::More));
    }
    CHECK(applyGsi(body)&&gsiInMatch);
    CHECK(!applyGsi("{}")&&gsiInMatch);
    CHECK(applyGsi(R"({"map":{"game_state":"DOTA_GAMERULES_STATE_POST_GAME"}})")&&!gsiInMatch);
    WSADATA w;CHECK(!WSAStartup(MAKEWORD(2,2),&w));
    gsiSock=socket(AF_INET,SOCK_STREAM,0);CHECK(gsiSock!=INVALID_SOCKET);
    sockaddr_in a={};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    int len=sizeof a;
    CHECK(!bind(gsiSock,(sockaddr*)&a,len)&&!getsockname(gsiSock,(sockaddr*)&a,&len));
    CHECK(!listen(gsiSock,1)&&!WSAAsyncSelect(gsiSock,hMain,WM_GSI,FD_ACCEPT));
    SOCKET client=socket(AF_INET,SOCK_STREAM,0);CHECK(client!=INVALID_SOCKET);
    CHECK(!connect(client,(sockaddr*)&a,len));
    CHECK(send(client,http.data(),20,0)==20);
    CHECK(pumpUntil([](){return !gsiClients.empty()&&gsiClients.begin()->second.data.size()==20;}));
    CHECK(!gsiInMatch);
    CHECK(send(client,http.data()+20,(int)http.size()-20,0)==(int)http.size()-20);
    CHECK(pumpUntil([](){return gsiClients.empty()&&gsiInMatch;}));
    char reply[128]={};CHECK(recv(client,reply,sizeof reply-1,0)>0&&strstr(reply,"200 OK"));
    closesocket(client);closesocket(gsiSock);gsiSock=INVALID_SOCKET;WSACleanup();
    puts("Dota 2 fragments, real loopback, previous and live state OK");return true;
}
static bool popups(){
    for(Kind kind:{P_TIMER,P_CUSTOM}){
        timerFiredMin=17;showCustomId=L"two";
        ShowPopup(kind);CHECK(cur&&cur->hwnd);
        for(int i=0;i<3;++i){
            gsiLast=GetTickCount();gsiInMatch=true;
            SendMessageW(cur->hwnd,WM_TIMER,T_TOP,0);
            CHECK(!cur&&notices.size()==1&&notices.front().silent);
            dispatch(false);CHECK(!cur&&notices.size()==1);
            gsiLast=0;gsiInMatch=false;dispatch(true);
            CHECK(cur&&cur->kind==kind&&notices.empty()&&remQueue.empty());
            CHECK(kind==P_CUSTOM?cur->customId==L"two":timerFiredMin==17);
        }
        DestroyWindow(cur->hwnd);
    }
    hBlack=CreateWindowW(L"STATIC",L"",WS_POPUP|WS_VISIBLE,0,0,1,1,nullptr,nullptr,hInst,nullptr);
    CHECK(oled::manualBlack());
    StatAddStandUp();Schedule(STAND_MIN,ACT_DONE);
    auto before=StatGet(L"Total");HandleCmd(hMain,M_ALREADY);
    CHECK(!cur&&StatGet(L"Total")==before&&dueAction==ACT_REMIND&&pendingKind==P_DONE);
    pendingKind=-1;timerPending=true;pendingMinutes=11;dispatch(true);
    CHECK(!cur&&notices.size()==1&&notices.front().minutes==11);
    DestroyWindow(hBlack);hBlack=nullptr;notices.clear();
    puts("Timer and custom notice requeue, silent return, manual blackout OK");return true;
}
static bool run(){
    hInst=GetModuleHandleW(nullptr);semiFont=L"Arial";
    WNDCLASSW wc={};wc.hInstance=hInst;wc.lpfnWndProc=testProc;wc.lpszClassName=L"ReminderTest";
    CHECK(RegisterClassW(&wc));wc.lpfnWndProc=PopupProc;wc.lpszClassName=L"StandPopup";CHECK(RegisterClassW(&wc));
    hMain=CreateWindowW(L"ReminderTest",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,hInst,nullptr);
    CHECK(hMain&&stats()&&updates()&&game()&&popups());return true;
}
int main(){
    setbuf(stdout,nullptr);
    wchar_t tmp[MAX_PATH];if(!GetTempPathW(MAX_PATH,tmp)||!GetTempFileNameW(tmp,L"npr",0,chosen))return 2;
    wstring subkey=L"Software\\NapominalkaTests-"+std::to_wstring(GetCurrentProcessId());
    HKEY key;DWORD disposition;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,subkey.c_str(),0,nullptr,0,KEY_ALL_ACCESS,nullptr,&key,&disposition)||
       disposition!=REG_CREATED_NEW_KEY||RegOverridePredefKey(HKEY_CURRENT_USER,key))return 2;
    GdiplusStartupInput input;ULONG_PTR token;
    if(GdiplusStartup(&token,&input,nullptr)!=Ok)return 2;
    bool ok=run();
    GdiplusShutdown(token);RegOverridePredefKey(HKEY_CURRENT_USER,nullptr);RegCloseKey(key);
    RegDeleteTreeW(HKEY_CURRENT_USER,subkey.c_str());DeleteFileW(chosen);
    return ok?0:1;
}
