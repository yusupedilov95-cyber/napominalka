// Run in a disposable Windows or Wine desktop from the project root.
// The UI thread runs only the handlers under test. Never launch the app,
// send DDC commands, download files or touch the user's settings.
#define _WIN32_WINNT 0x0A00
#include <winsock2.h>
#include <windows.h>
#include <commdlg.h>
#include <mmsystem.h>
static unsigned sounds=0,samples=0;
static bool failSample=false;
static BOOL WINAPI fakePlaySound(LPCWSTR name,HMODULE,DWORD flags){
    if(!name)return TRUE; // cancelling a prior playback isn't a sound
    if((flags&SND_MEMORY)&&(flags&SND_ASYNC)){
        ++samples;
        if(failSample)return FALSE;
    }
    ++sounds;return TRUE;
}
#define PlaySoundW fakePlaySound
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
// Only the windows we create for operaTransfer are treated as browser/game windows.
static const wchar_t *testImage=nullptr;
static BOOL WINAPI testProcessImage(HANDLE proc,DWORD flags,LPWSTR out,PDWORD len){
    if(!testImage||GetProcessId(proc)!=GetCurrentProcessId())
        return QueryFullProcessImageNameW(proc,flags,out,len);
    if(wcslen(testImage)>=*len)return FALSE;
    wcscpy(out,testImage);*len=(DWORD)wcslen(out);return TRUE;
}
#define QueryFullProcessImageNameW testProcessImage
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
    CHECK(maintenance::version327(L"release\\Napominalka-3.27.exe"));
    CHECK(!maintenance::version327(L"release\\Napominalka.exe"));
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
    CHECK(applyGsi(R"({"map":{"game_state":"DOTA_GAMERULES_STATE_GAME_IN_PROGRESS","win_team":"none"},"previously":{"map":{"win_team":"dire"}}})")&&gsiInMatch);
    CHECK(applyGsi(R"({"map":{"game_state":"DOTA_GAMERULES_STATE_GAME_IN_PROGRESS","win_team":"radiant"}})")&&!gsiInMatch);
    CHECK(applyGsi(R"({"map":{"win_team":"dire","game_state":"DOTA_GAMERULES_STATE_GAME_IN_PROGRESS"}})")&&!gsiInMatch);
    CHECK(applyGsi(body)&&gsiInMatch);
    CHECK(applyGsi(R"({"provider":{},"previously":{"map":{"game_state":"DOTA_GAMERULES_STATE_GAME_IN_PROGRESS"}}})")&&!gsiInMatch);
    CHECK(applyGsi(R"({"map":{"game_state":"DOTA_GAMERULES_STATE_LAST"}})")&&!gsiInMatch);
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
    BlackCreate(true,true);
    CHECK(oled::manualBlack());
    StatAddStandUp();Schedule(STAND_MIN,ACT_DONE);
    auto before=StatGet(L"Total");HandleCmd(hMain,M_ALREADY);
    CHECK(!cur&&StatGet(L"Total")==before&&dueAction==ACT_REMIND&&pendingKind==P_DONE);
    pendingKind=-1;timerPending=true;pendingMinutes=11;dispatch(true);
    CHECK(!cur&&notices.size()==1&&notices.front().minutes==11);
    DestroyWindow(hBlack);notices.clear();
    puts("Timer and custom notice requeue, silent return, manual blackout OK");return true;
}
static bool manualBreaks(){
    SetVoice(false);
    const auto count=StatGet(L"Total");
    unsigned start=sounds;
    CHECK(applyGsi(R"({"map":{"game_state":"DOTA_GAMERULES_STATE_GAME_IN_PROGRESS"}})")&&ShouldDefer());
    // An automatic reminder reached its deadline in a match. Keep an unrelated timer.
    dueAction=ACT_NONE;pendingKind=P_REMIND;timerPending=true;pendingMinutes=13;
    dispatch(false);CHECK(!cur&&notices.size()==2&&sounds==start);
    HandleCmd(hMain,M_NOW);
    CHECK(cur&&cur->kind==P_REMIND&&cur->manualStand&&IsWindowVisible(cur->hwnd));
    CHECK(pendingKind<0&&!manualPending&&notices.size()==1&&notices.front().kind==P_TIMER);
    HWND first=cur->hwnd;
    for(int i=0;i<3;i++){
        SendMessageW(first,WM_TIMER,T_TOP,0);
        CHECK(cur&&cur->hwnd==first);
        HandleCmd(hMain,M_NOW);
        CHECK(cur&&cur->hwnd==first&&sounds==start+1);
    }
    OnAction(cur,HIT_B2);
    CHECK(!cur&&StatGet(L"Total")==count+1&&dueAction==ACT_REMIND&&dueAt-time(NULL)>=WORK_MIN*60-1);
    CHECK(applyGsi(R"({"map":{"game_state":"DOTA_GAMERULES_STATE_POST_GAME"}})")&&!gsiInMatch);
    dispatch(true);CHECK(cur&&cur->kind==P_TIMER&&timerFiredMin==13&&notices.empty());
    DestroyWindow(cur->hwnd);dispatch(true);CHECK(!cur&&pendingKind<0);
    // An already visible reminder can be made manual without a second sound.
    pendingKind=P_REMIND;dispatch(true);CHECK(cur&&!cur->manualStand);
    first=cur->hwnd;start=sounds;
    gsiLast=GetTickCount();gsiInMatch=true;
    maintenance::shortcuts=true;
    MainProc(hMain,WM_HOTKEY,401,0);SendMessageW(first,WM_TIMER,T_TOP,0);
    CHECK(cur&&cur->hwnd==first&&cur->manualStand&&sounds==start);
    HandleCmd(hMain,M_ALREADY);
    CHECK(!cur&&pendingKind<0&&StatGet(L"Total")==count+2&&dueAction==ACT_REMIND);
    // A manual request waits for OLED protection, then bypasses the match once.
    oled::busy=true;MainProc(hMain,WM_HOTKEY,401,0);dispatch(false);
    CHECK(manualPending&&!cur&&sounds==start);
    oled::busy=false;
    BlackCreate(true,true);
    dispatch(false);CHECK(manualPending&&!cur);
    DestroyWindow(hBlack);dispatch(false);
    CHECK(cur&&cur->manualStand&&sounds==start+1&&!manualPending);
    OnAction(cur,HIT_B1);CHECK(!cur&&dueAction==ACT_DONE);
    HandleCmd(hMain,M_NOW);CHECK(!cur&&!manualPending&&dueAction==ACT_DONE);
    HandleCmd(hMain,M_ALREADY);CHECK(!cur&&StatGet(L"Total")==count+3&&pendingKind<0);
    maintenance::shortcuts=false;
    pendingKind=P_REMIND;dispatch(false);CHECK(!cur&&notices.size()==1);
    MainProc(hMain,WM_HOTKEY,401,0);CHECK(!cur);
    HandleCmd(hMain,M_ALREADY);
    CHECK(!cur&&pendingKind<0&&notices.empty()&&StatGet(L"Total")==count+4);
    gsiLast=0;gsiInMatch=false;dispatch(true);CHECK(!cur&&sounds==start+1);
    puts("Manual game override, repeated clicks, hotkey, OLED wait, credit once and no stale notice OK");
    return true;
}
static bool browserBreaks(){
    for(auto name:{L"Opera.exe",L"opera_gx.exe",L"CHROME.EXE",L"msedge.exe",L"firefox.exe",
                   L"brave.exe",L"vivaldi.exe",L"browser.exe",L"yandex.exe"})CHECK(BrowserExe(name));
    for(auto name:{L"dota2.exe",L"TslGame.exe",L"notopera.exe",L"opera.exe.bak",L"vlc.exe",L"?"})
        CHECK(!BrowserExe(name));
    PopupDelay breaks,other;
    CHECK(breaks.ready(false,1)&&!other.ready(true,1));
    CHECK(!breaks.ready(true,2)&&!breaks.ready(false,10)&&!breaks.ready(false,5009));
    CHECK(!breaks.ready(true,5010)&&!breaks.ready(false,5020)&&breaks.ready(false,10020));
    CHECK(!other.ready(true,10020)&&!other.ready(false,10021)&&other.ready(false,15021));
    gsiLast=GetTickCount();gsiInMatch=true;CHECK(ShouldDefer()&&StandBlocked(true));
    gsiLast=0;gsiInMatch=false;
    SetVoice(false);
    unsigned start=sounds;
    timerPending=true;pendingMinutes=13;pendingKind=P_DONE;
    dispatch(false);CHECK(!cur&&notices.size()==2&&sounds==start);
    // The stand deadline supersedes a stale return notice, behind another timer.
    pendingKind=P_REMIND;oled::busy=true;dispatch(false,true);oled::busy=false;
    CHECK(!cur&&sounds==start);
    dispatch(false,true);CHECK(cur&&cur->kind==P_REMIND&&pendingKind<0&&sounds==start+1);
    dispatch(false,true);CHECK(cur&&cur->kind==P_REMIND&&sounds==start+1);
    DestroyWindow(cur->hwnd);
    pendingKind=P_DONE;dispatch(false,true);CHECK(cur&&cur->kind==P_DONE&&sounds==start+2);
    DestroyWindow(cur->hwnd);dispatch(false,true);
    CHECK(!cur&&notices.size()==1&&notices.front().kind==P_TIMER);
    dispatch(true);CHECK(cur&&cur->kind==P_TIMER&&timerFiredMin==13&&notices.empty());
    DestroyWindow(cur->hwnd);
    puts("Browsers, match priority, Alt+Tab grace, isolated queue and single sound OK");return true;
}
static bool coveredBreaks(){
    SetVoice(false);
    SetCfg(L"BlackMove",0); // never transfer other test desktop windows
    BlackCreate(true);
    CHECK(hBlack&&oled::manualBlack()&&!blackBoth);
    RECT cover{};
    CHECK(GetWindowRect(hBlack,&cover));
    SetCfg(L"Position",POS_CUSTOM);
    SetCfg(L"PosX",cover.left+40);SetCfg(L"PosY",cover.top+40);
    const auto count=StatGet(L"Total");
    unsigned start=sounds;
    pendingKind=P_REMIND;dueAction=ACT_NONE;
    timerPending=true;pendingMinutes=17;
    dispatch(false,false);CHECK(!cur&&notices.size()==2);
    dispatch(true,true);
    if(GetSystemMetrics(SM_CMONITORS)>1){
        auto visible=[](const RECT &black){
            RECT window{},overlap{};
            return cur&&IsWindowVisible(cur->hwnd)&&GetWindowRect(cur->hwnd,&window)&&
                !IntersectRect(&overlap,&window,&black)&&oled::coversPanel(cur->standWork,window);
        };
        CHECK(cur&&cur->kind==P_REMIND&&!cur->manualStand&&sounds==start+1);
        cur->t=1;Render(cur);CHECK(visible(cover));
        CHECK(notices.size()==1&&notices.front().kind==P_TIMER);
        auto first=cur->hwnd;
        gsiLast=GetTickCount();gsiInMatch=true;
        ShowWindow(first,SW_HIDE);HandleCmd(hMain,M_NOW);
        SendMessageW(first,WM_TIMER,T_TOP,0);
        CHECK(visible(cover)&&cur->hwnd==first&&cur->manualStand&&sounds==start+1);
        OnAction(cur,HIT_B2);CHECK(!cur&&StatGet(L"Total")==count+1);
        gsiLast=0;gsiInMatch=false;
        pendingKind=P_DONE;dispatch(true,true);
        CHECK(cur&&cur->kind==P_DONE&&sounds==start+2);
        cur->t=1;Render(cur);CHECK(visible(cover));
        ShowWindow(hBlack,SW_MINIMIZE);SendMessageW(cur->hwnd,WM_TIMER,T_TOP,0);
        CHECK(cur&&IsRectEmpty(&cur->standWork)&&cur->x==cover.left+40&&cur->y==cover.top+40);
        CHECK((LONG)GetCfg(L"PosX",0)==cover.left+40&&(LONG)GetCfg(L"PosY",0)==cover.top+40);
        OnAction(cur,HIT_B0);
        puts("Two monitors: automatic, manual, hidden window recovery, return notice, original placement OK");
    }else{
        CHECK(!cur&&sounds==start&&StandScreen().blocked);
        HandleCmd(hMain,M_NOW);CHECK(!cur&&manualPending);
        ShowWindow(hBlack,SW_MINIMIZE);dispatch(false,false);
        CHECK(cur&&cur->manualStand&&sounds==start+1);
        OnAction(cur,HIT_B2);CHECK(!cur&&StatGet(L"Total")==count+1);
        puts("Single monitor: wait for cover to close and show manual request once OK");
    }
    dispatch(true);CHECK(cur&&cur->kind==P_TIMER&&timerFiredMin==17&&notices.empty());
    DestroyWindow(cur->hwnd);
    BlackCreate(true,true);CHECK(StandScreen().blocked);
    HandleCmd(hMain,M_NOW);CHECK(!cur&&manualPending);
    HandleCmd(hMain,M_ALREADY);CHECK(!manualPending&&!cur&&pendingKind==P_DONE);
    dispatch(true,true);CHECK(!cur);
    DestroyWindow(hBlack);dispatch(true,true);CHECK(cur&&cur->kind==P_DONE);
    DestroyWindow(cur->hwnd);SetCfg(L"Position",POS_BR);
    return true;
}
static bool oledClock(){
    using namespace oled;
    RECT panel={0,0,1920,1080},left={-1280,0,0,720},both={-1280,0,1920,1080};
    CHECK(coversPanel(panel,panel)&&coversPanel(both,panel)&&coversPanel(both,left));
    CHECK(!coversPanel(left,panel)&&!coversPanel(panel,left)&&!coversPanel(both,RECT{}));
    CHECK(!coversPanel(RECT{0,0,1920,1079},panel));
    enabled=lit=connected=true;automatic=false;
    elapsed=25800;interval=8;previous=1000;
    auto savedDue=dueAt,savedSince=sittingSince;
    accountTime(1450);
    blackPaused=true;
    for(ULONGLONG t=2450;t<=7201450;t+=1000)accountTime(t);
    CHECK(elapsed==25800&&remaining().find(L"50 мин")!=wstring::npos);
    CHECK(status().find(L"чёрный экран")!=wstring::npos);
    blackPaused=false;accountTime(7202000);CHECK(elapsed==25801);
    CHECK(dueAt==savedDue&&sittingSince==savedSince);
    lit=false;accountTime(7203000);lit=true;accountTime(7213000);CHECK(elapsed==25801);
    accountTime(7214000);CHECK(elapsed==25802);
    // Exercise actual manual opening, taskbar minimization, both screens and destruction.
    POINT cursor{};CHECK(GetCursorPos(&cursor));
    auto screen=MonitorFromPoint(cursor,MONITOR_DEFAULTTOPRIMARY);
    rememberPanel(screen);SetCfg(L"BlackMove",0);
    BlackCreate(false);CHECK(hBlack&&!blackPaused);
    BlackCreate(true);CHECK(blackPaused&&!blackBoth&&!blackTransfer);
    RECT original=panelBounds;
    OffsetRect(&panelBounds,original.right-original.left,0);
    syncBlackPause();CHECK(!blackPaused);
    rememberPanel(screen);CHECK(blackPaused);
    ShowWindow(hBlack,SW_MINIMIZE);CHECK(!blackPaused);
    blackAuto=true;ShowWindow(hBlack,SW_RESTORE);CHECK(!blackPaused);
    ShowWindow(hBlack,SW_MINIMIZE);CHECK(!blackAuto&&!blackPaused);
    BlackCreate(true,true);CHECK(blackPaused&&GetCfg(L"OledSeconds",0)==elapsed);
    SendMessageW(hBlack,WM_LBUTTONDOWN,0,0);CHECK(!blackPaused&&IsIconic(hBlack));
    BlackCreate(true,true);CHECK(blackPaused);
    DestroyWindow(hBlack);CHECK(!hBlack&&!blackPaused);
    enabled=false;rememberPanel(nullptr);previous=elapsed=0;
    puts("OLED 50 minutes preserved across 2 hours, coverage, pause, save, return and close OK");
    return true;
}
static bool operaTransfer(){
    using namespace oled;
    CHECK(!hBlack&&moved.empty()&&!blackTransfer);
    WNDCLASSW wc={};wc.hInstance=hInst;wc.lpfnWndProc=DefWindowProcW;wc.lpszClassName=L"Chrome_WidgetWin_1";
    CHECK(RegisterClassW(&wc));
    auto frame=[&](int x,int y,int w,int h,DWORD style,DWORD ex=0,HWND owner=nullptr){
        return CreateWindowExW(ex,wc.lpszClassName,L"",style,x,y,w,h,owner,nullptr,hInst,nullptr);
    };
    source=BlackPrimary();original=workspace(source);token=(HANDLE)(ULONG_PTR)(GetTickCount64()|1);
    Pair pair{};pair.asus=source;EnumDisplayMonitors(nullptr,nullptr,BlackMonitor,(LPARAM)&pair);
    MONITORINFO mi={sizeof(mi)};CHECK(GetMonitorInfoW(source,&mi));
    auto owner=frame(0,0,20,20,WS_POPUP);
    auto video=frame(0,0,mi.rcMonitor.right,mi.rcMonitor.bottom,WS_POPUP|WS_VISIBLE,0,owner);
    auto main=frame(30,50,540,360,WS_OVERLAPPEDWINDOW|WS_VISIBLE,WS_EX_NOACTIVATE);
    auto utility=frame(60,70,480,300,WS_POPUP|WS_VISIBLE,WS_EX_TOOLWINDOW);
    CHECK(owner&&video&&main&&utility);
    testImage=L"C:\\Games\\TslGame.exe";collect(video,TRUE);
    testImage=L"C:\\Games\\dota2.exe";collect(main,TRUE);
    CHECK(moved.empty()&&!GetPropW(video,marker)&&!GetPropW(main,marker));
    testImage=L"C:\\Apps\\opera.exe";collect(video,TRUE);
    CHECK(moved.size()==1&&moved[0].fullscreen&&!moved[0].waiting);
    testImage=L"C:\\Apps\\opera_gx.exe";collect(main,TRUE);collect(utility,TRUE);
    CHECK(moved.size()==3&&moved[1].waiting&&moved[2].waiting);
    CHECK(!readyOpera(moved[1])&&!readyOpera(moved[2]));
    SetWindowLongPtrW(main,GWL_EXSTYLE,GetWindowLongPtrW(main,GWL_EXSTYLE)&~WS_EX_NOACTIVATE);
    CHECK(readyOpera(moved[1])&&!moved[1].waiting);
    testImage=nullptr;
    if(pair.count==2){
        MONITORINFO target={sizeof(target)};CHECK(GetMonitorInfoW(pair.other,&target));
        auto left=frame(target.rcWork.left+20,target.rcWork.top+20,440,260,WS_OVERLAPPEDWINDOW|WS_VISIBLE);
        CHECK(left);collect(left,TRUE);CHECK(moved.size()==3&&!GetPropW(left,marker));
        hBlack=CreateWindowW(L"STATIC",L"",WS_POPUP|WS_VISIBLE,0,0,100,100,nullptr,nullptr,hInst,nullptr);
        CHECK(hBlack);blackManual=blackTransfer=true;blackTarget=pair.other;
        CHECK(operaMove(moved[0],blackTarget)&&operaMove(moved[1],blackTarget));
        auto onOther=[&](HWND w){return MonitorFromWindow(w,MONITOR_DEFAULTTONULL)==pair.other;};
        CHECK(onOther(video)&&onOther(main)&&!onOther(utility));
        RECT rect{};CHECK(GetWindowRect(video,&rect)&&EqualRect(&rect,&target.rcMonitor));
        auto fresh=frame(80,90,500,300,WS_OVERLAPPEDWINDOW|WS_VISIBLE);
        blackCheckId=SetTimer(hBlack,++blackSerial,220,nullptr);
        for(int i=0;i<5;i++){
            CHECK(blackCheckId);
            // A browser can snap back after the old final check at 1020 ms.
            if(i==3)CHECK(SetWindowPos(main,nullptr,30,50,540,360,SWP_NOACTIVATE|SWP_NOZORDER));
            BlackVerify(hBlack,blackCheckId);
            CHECK(onOther(main)&&onOther(video)&&!onOther(utility)&&!onOther(fresh));
        }
        CHECK(!blackCheckId&&onOther(left)&&!GetPropW(fresh,marker));
        BlackEnd();CHECK(!blackTransfer&&moved.empty()&&!onOther(video)&&!onOther(main)&&onOther(left));
        DestroyWindow(hBlack);hBlack=nullptr;DestroyWindow(left);DestroyWindow(fresh);
    }else CHECK(restoreWindows(source));
    CHECK(!GetPropW(utility,marker)&&!GetPropW(main,marker)&&!GetPropW(video,marker));
    DestroyWindow(utility);DestroyWindow(main);DestroyWindow(video);DestroyWindow(owner);
    UnregisterClassW(wc.lpszClassName,hInst);
    puts("Opera eligibility, temporary styles, fullscreen, game exclusion and cleanup OK");return true;
}
static bool training(){
    using namespace workout;
    constexpr int expected[2][11]={{120,120,120,120,120,90,60,90,60,60,60},
                                   {120,120,120,90,90,120,90,90,90,90,60}};
    // Start at every row in both modes. Simulate late ticks and a very long set.
    for(int plan=0;plan<2;++plan)for(bool bySet:{false,true})for(int from=0;from<count;++from){
        Session s;ULONGLONG now=100;
        CHECK(s.bySet&&s.act(plan?PlanB:PlanA,now));
        if(!bySet)CHECK(s.act(Whole,now));
        CHECK(s.act(First+from,now)&&s.first==from);
        for(int i=from;i<count;++i){
            int prescribed=(!plan&&i==9)||(plan&&i>=9)?2:3;
            CHECK(plans[plan][i].sets==prescribed);
            int sets=bySet?prescribed:1;
            for(int n=1;n<=sets;++n){
                CHECK(s.index==i&&s.set==n&&s.phase==Phase::Rest);
                CHECK(!s.act(bySet?Whole:Sets,now)&&s.bySet==bySet);
                CHECK(!s.signal&&!s.popup&&s.remaining(now)==expected[plan][i]*1000ULL);
                CHECK(!s.act(Complete,now)&&!s.tick(s.until-1)&&s.clock(s.until-1)==L"00:01");
                now=s.until;
                CHECK(s.tick(now)&&s.signal&&s.phase==Phase::Perform);
                now+=45*60000;
                CHECK(!s.tick(now)&&s.index==i&&s.set==n&&s.phase==Phase::Perform);
                CHECK(s.act(Complete,now)&&!s.act(Complete,now));
            }
        }
        CHECK(s.phase==Phase::Finished&&!s.signal&&!s.popup&&!s.tick(now+600000));
        CHECK(s.act(Again,now)&&s.phase==Phase::Choose);
    }
    Session clockTest;
    CHECK(clockTest.act(PlanB,0)&&clockTest.act(First+1,0));
    CHECK(clockTest.act(Time180,30000)&&clockTest.clock(30000)==L"02:30");
    CHECK(clockTest.act(Pause,40000)&&clockTest.clock(80000)==L"02:20");
    CHECK(clockTest.act(Time150,80000)&&clockTest.act(Resume,90000));
    CHECK(clockTest.until==200000&&!clockTest.act(Time60,100000));
    CHECK(clockTest.act(SkipRest,100000)&&!clockTest.signal&&clockTest.phase==Phase::Perform);
    CHECK(clockTest.act(Stop,100001)&&!clockTest.running()&&!clockTest.tick(200000));
    CHECK(clockTest.act(PlanA,0)&&clockTest.act(First+6,0)&&clockTest.act(Time90,1));
    CHECK(clockTest.act(Time60,70000)&&clockTest.signal&&clockTest.phase==Phase::Perform);
    puts("Workout A/B, 44 starts, every duration, sets, pause, range, skip and finish OK");

    auto click=[](int command){
        UpdateWindow(hHub);
        for(const auto &hit:hubHits)if(hit.act==A_CMD&&hit.arg==command){
            LPARAM pos=MAKELPARAM((int)hit.r.X+3,(int)hit.r.Y+3);
            SendMessageW(hHub,WM_LBUTTONDOWN,MK_LBUTTON,pos);
            SendMessageW(hHub,WM_LBUTTONUP,0,pos);
            return true;
        }
        return false;
    };
    HandleCmd(hMain,Open);
    CHECK(hHub&&hubTab==workoutTab&&session.bySet&&click(PlanB)&&click(First+3));
    // B4: mark the first set in the hub, the second in a popup and the last
    // in the hub again. Closing the popup alone does not complete a set.
    CHECK(session.index==3&&session.set==1&&session.restMs()==90000);
    CHECK(session.position().find(L"Подход 1 из 3")!=wstring::npos);
    CHECK(click(SkipRest)&&click(Complete));
    CHECK(session.index==3&&session.set==2&&session.phase==Phase::Rest&&session.restMs()==90000);
    CHECK(session.next().find(L"Подход 3 из 3")!=wstring::npos);
    CHECK(menuLabel().find(L"Подход 2 из 3")!=wstring::npos);
    // The foreground exercise page suppressed the set notification through 3.24.
    SetForegroundWindow(hHub);CHECK(GetForegroundWindow()==hHub);
    unsigned before=sounds,oldSamples=samples;
    CHECK(session.tick(session.until));dispatch(true);
    CHECK(cur&&cur->kind==P_WORKOUT&&cur->text.find(L"Подход 2 из 3")!=wstring::npos);
    CHECK(cur->title==L"Отдых окончен"&&cur->text.find(L"Тяга резинки сидя")!=wstring::npos);
    CHECK(IsWindowVisible(cur->hwnd)&&GetForegroundWindow()==hHub&&sounds==before+1&&samples==oldSamples+1);
    CHECK(playBuf.size()>44&&!memcmp(playBuf.data(),"RIFF",4)&&!memcmp(playBuf.data()+8,"WAVE",4));
    HWND shown=cur->hwnd;
    dispatch(true);CHECK(cur&&cur->hwnd==shown&&sounds==before+1);
    OnAction(cur,HIT_B1);
    CHECK(!cur&&session.index==3&&session.set==3&&session.phase==Phase::Rest&&session.restMs()==90000);
    CHECK(session.next().find(L"Ягодичный мост")!=wstring::npos);
    ShowWindow(hHub,SW_MINIMIZE);CHECK(IsIconic(hHub));
    CHECK(session.tick(session.until));dispatch(false);
    CHECK(!cur&&session.signal&&sounds==before+1);
    // Fullscreen browser is eligible even with a blocked general timer.
    timerPending=true;pendingMinutes=4;dispatch(false,true);
    CHECK(cur&&cur->kind==P_WORKOUT&&cur->text.find(L"Подход 3 из 3")!=wstring::npos);
    CHECK(sounds==before+2&&IsIconic(hHub)&&notices.size()==1);
    dispatch(false,true);CHECK(cur&&cur->kind==P_WORKOUT&&sounds==before+2);
    dispatch(true);CHECK(cur&&cur->kind==P_TIMER&&session.popup&&sounds==before+3);
    DestroyWindow(cur->hwnd);dispatch(true);
    CHECK(cur&&cur->kind==P_WORKOUT&&sounds==before+3);
    gsiLast=GetTickCount();gsiInMatch=true;
    SendMessageW(cur->hwnd,WM_TIMER,T_TOP,0);CHECK(!cur&&session.popup);
    dispatch(false);CHECK(!cur&&sounds==before+3);
    gsiLast=0;gsiInMatch=false;dispatch(true);
    CHECK(cur&&cur->kind==P_WORKOUT&&sounds==before+3);
    OnAction(cur,HIT_CLOSE);CHECK(!cur&&session.set==3&&session.phase==Phase::Perform);
    dispatch(true);CHECK(!cur&&sounds==before+3);
    WorkoutCommand(Open);CHECK(click(Complete));
    CHECK(session.index==4&&session.set==1&&session.phase==Phase::Rest&&session.restMs()==90000);
    CHECK(!session.act(Complete,GetTickCount64())&&session.set==1);
    CHECK(session.tick(session.until));oled::busy=true;dispatch(true);
    CHECK(!cur&&session.signal&&sounds==before+3);oled::busy=false;
    WorkoutCommand(Open);CHECK(session.popup);
    failSample=true;dispatch(true);failSample=false;
    CHECK(cur&&cur->kind==P_WORKOUT&&sounds==before+4&&samples==oldSamples+3);
    CHECK(cur->text.find(L"Ягодичный мост")!=wstring::npos);
    OnAction(cur,HIT_B0);dispatch(true);CHECK(!cur&&session.index==4&&sounds==before+4);
    puts("Foreground workout popup, minimized hub, browser, interruption, match, OLED and fallback sound OK");
    puts("Default B4, three individual 90s rests, hub, tray and popup to B5 set 1 OK");
    CHECK(session.act(Stop,GetTickCount64()));WorkoutCommand(Open);
    CHECK(click(PlanA)&&click(Whole)&&!session.bySet&&click(Sets)&&session.bySet);
    CHECK(click(Whole)&&click(First+3));
    CHECK(session.index==3&&session.restMs()==120000&&session.item().sets==3&&inUse());
    CHECK(click(Pause)&&session.phase==Phase::Paused&&click(Resume));
    CHECK(click(SkipRest)&&click(Complete)&&session.index==4&&session.clock(GetTickCount64())==L"02:00");
    DestroyWindow(hHub);
    CHECK(!hHub&&session.running()&&session.tick(session.until));
    auto prior=sounds;
    dispatch(false);CHECK(session.signal&&!cur&&sounds==prior);
    dispatch(true);CHECK(!session.signal&&cur&&cur->kind==P_WORKOUT&&sounds==prior+1);
    dispatch(true);CHECK(cur&&cur->autoMs==0&&sounds==prior+1);
    OnAction(cur,HIT_B1);CHECK(!cur&&session.index==5&&session.restMs()==90000);
    CHECK(session.tick(session.until));dispatch(true);CHECK(cur&&cur->kind==P_WORKOUT);
    OnAction(cur,HIT_CLOSE);CHECK(!cur&&session.index==5&&session.phase==Phase::Perform);
    WorkoutCommand(Open);CHECK(click(Complete)&&session.index==6&&session.restMs()==60000);
    CHECK(click(Time90)&&session.restMs()==90000&&click(Time60)&&session.restMs()==60000);
    CHECK(session.act(Stop,GetTickCount64()));DestroyWindow(hHub);session=Session{};
    puts("Real hub controls, exercise 4, tray, deferred signal once, close and confirm OK");
    return true;
}
static bool run(){
    hInst=GetModuleHandleW(nullptr);semiFont=L"Arial";
    WNDCLASSW wc={};wc.hInstance=hInst;wc.lpfnWndProc=testProc;wc.lpszClassName=L"ReminderTest";
    CHECK(RegisterClassW(&wc));wc.lpfnWndProc=PopupProc;wc.lpszClassName=L"StandPopup";CHECK(RegisterClassW(&wc));
    hMain=CreateWindowW(L"ReminderTest",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,hInst,nullptr);
    CHECK(hMain&&stats()&&updates()&&game()&&popups()&&manualBreaks()&&browserBreaks()&&coveredBreaks()&&oledClock()&&operaTransfer()&&training());return true;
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
