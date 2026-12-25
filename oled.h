#pragma once
#include <lowlevelmonitorconfigurationapi.h>

// XG27AQDPG only. Same identification and state checks as OLED Cleaning Test.
namespace oled {
static const WCHAR model[]=L"ASUS XG27AQDPG";
typedef struct { PHYSICAL_MONITOR panel; HMONITOR screen; unsigned hits; BOOL failed; } Target;

static BOOL CALLBACK findPanel(HMONITOR screen,HDC dc,LPRECT rect,LPARAM arg){
    (void)dc;(void)rect;
    Target *t=(Target*)arg;
    DWORD count=0;
    if(!GetNumberOfPhysicalMonitorsFromHMONITOR(screen,&count)||count!=1){t->failed=TRUE;return TRUE;}
    PHYSICAL_MONITOR p={0};
    if(!GetPhysicalMonitorsFromHMONITOR(screen,1,&p)){t->failed=TRUE;return TRUE;}
    if(!_wcsicmp(p.szPhysicalMonitorDescription,model) && ++t->hits==1){
        t->panel=p;t->screen=screen;
    }else DestroyPhysicalMonitor(p.hPhysicalMonitor);
    return TRUE;
}
static BOOL validCaps(const char *caps){
    return strstr(caps,"model(XG27AQDPG)") && strstr(caps,"FD(7879)");
}
static BOOL readPanel(Target *t,DWORD *state,DWORD *brightness){
    if(!EnumDisplayMonitors(NULL,NULL,findPanel,(LPARAM)t)||t->failed||t->hits!=1)return FALSE;
    HANDLE h=t->panel.hPhysicalMonitor;
    DWORD n=0,max=0,input=0,power=0;MC_VCP_CODE_TYPE kind;
    if(!GetCapabilitiesStringLength(h,&n)||!n||n>65536)return FALSE;
    char *caps=(char*)calloc(n+1,1);
    if(!caps)return FALSE;
    BOOL ok=CapabilitiesRequestAndCapabilitiesReply(h,caps,n)&&validCaps(caps);
    free(caps);
    if(!ok)return FALSE;
    Sleep(80);
    if(!GetVCPFeatureAndVCPFeatureReply(h,0x60,&kind,&input,&max)||input!=0x0f)return FALSE;
    Sleep(80);
    if(!GetVCPFeatureAndVCPFeatureReply(h,0xd6,&kind,&power,&max)||power!=1)return FALSE;
    Sleep(80);
    if(!GetVCPFeatureAndVCPFeatureReply(h,0x10,&kind,brightness,&max)||max!=100||*brightness>100)return FALSE;
    Sleep(80);
    if(!GetVCPFeatureAndVCPFeatureReply(h,0xfd,&kind,state,&max))return FALSE;
    return max==0x7879 && (*state==0x7829 || *state==0x7869);
}
static void releaseTarget(Target *t){
    if(t->panel.hPhysicalMonitor)DestroyPhysicalMonitor(t->panel.hPhysicalMonitor);
}

enum { Auto=1899, Toggle=1900, Start, Later, Done, Transfer, Preview, Restore, Interval, Shortcut=Interval+4, History, Last=History };
static const DWORD hours[]={2,4,8,12};
static bool automatic=false, enabled=false, moving=true, lit=true, busy=false, preview=false;
static DWORD elapsed=0, interval=8;
static time_t snooze=0, last=0, requested=0;
static ULONGLONG finish=0,nextProbe=0,previous=0;
static HPOWERNOTIFY power=nullptr;
static const GUID displayState={0x6fe69556,0x704a,0x47a0,{0x8f,0x24,0xc2,0x8d,0x93,0x6f,0xda,0x47}};
static const wchar_t *caption=L"Уход за OLED  ·  XG27AQDPG";

struct Pair { HMONITOR asus=nullptr,other=nullptr; int count=0, matches=0; };
static BOOL CALLBACK locate(HMONITOR h,HDC,LPRECT,LPARAM data){
    Pair &p=*(Pair*)data;
    MONITORINFOEXW mi={};mi.cbSize=sizeof(mi);
    if(!GetMonitorInfoW(h,&mi))return TRUE;
    p.count++;
    UINT32 np=0,nm=0;
    if(GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&np,&nm)!=ERROR_SUCCESS)return TRUE;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(np);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(nm);
    if(QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&np,paths.data(),&nm,modes.data(),nullptr)!=ERROR_SUCCESS)return TRUE;
    bool hit=false;int targets=0;
    for(UINT32 i=0;i<np;i++){
        DISPLAYCONFIG_SOURCE_DEVICE_NAME src={};
        src.header={DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME,sizeof(src),paths[i].sourceInfo.adapterId,paths[i].sourceInfo.id};
        if(DisplayConfigGetDeviceInfo(&src.header)!=ERROR_SUCCESS||_wcsicmp(src.viewGdiDeviceName,mi.szDevice))continue;
        ++targets;
        DISPLAYCONFIG_TARGET_DEVICE_NAME dst={};
        dst.header={DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME,sizeof(dst),paths[i].targetInfo.adapterId,paths[i].targetInfo.id};
        if(DisplayConfigGetDeviceInfo(&dst.header)==ERROR_SUCCESS && (!_wcsicmp(dst.monitorFriendlyDeviceName,L"XG27AQDPG")||!_wcsicmp(dst.monitorFriendlyDeviceName,model))
           && paths[i].targetInfo.outputTechnology==DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EXTERNAL) hit=true;
    }
    hit=hit && targets==1;
    if(hit){p.asus=h;p.matches++;}else p.other=h;
    return TRUE;
}
static Pair screens(){
    Pair p;
    EnumDisplayMonitors(NULL,NULL,locate,(LPARAM)&p);
    if(p.matches!=1)p.asus=nullptr;
    if(p.count!=2)p.other=nullptr;
    return p;
}
enum Reason : DWORD { Unknown, Waiting, LostReply, SleepInterrupted, Restarted, NoReturn, Disconnected };
static Reason reason=Unknown;
static DWORD lastKind=0; // 0 legacy, 1 user mark, 2 estimated return
static time_t lastCycle=0;
static const wchar_t *delivery=L"";
static constexpr unsigned repeatSeconds=10*60;
static constexpr ULONGLONG repeatMs=repeatSeconds*1000ULL;
static ULONGLONG lastNotice=0;
static bool missedNotice=false;
static bool repeatDue(ULONGLONG now){return !lastNotice||now-lastNotice>=repeatMs;}
static void returnedToDesk(){
    if(missedNotice&&!requested&&!finish&&snooze<=time(NULL))lastNotice=0;
    missedNotice=false;
}
static void record(const wstring &event){
    Log(L"OLED: "+event);
    if(!testMode)AppendLog(LogPath(true),event);
}
static wstring stamp(time_t t){return DateStr(t)+L" в "+Clock(t);}
static wstring pendingLine(){return requested?L"Запрос очистки — "+stamp(requested):L"";}
static wstring remaining(){
    DWORD total=interval*3600;
    DWORD left=elapsed>=total?0:total-elapsed;
    return L"До очистки ≈ "+HM(left+59)+L" из "+std::to_wstring(interval)+L" ч";
}
static wstring lastLine(){
    if(!last)return L"Последняя очистка — нет данных";
    return L"Последняя очистка — "+stamp(lastCycle?lastCycle:last)+
        (lastKind==2?L" (оценка)":lastKind==1?L" (отмечена)":L" (по старой записи)");
}
static wstring pauseReason(){
    switch(reason){
    case LostReply:return L"Нет ответа на команду очистки";
    case SleepInterrupted:return L"ПК перешёл в сон во время очистки";
    case Restarted:return L"Перезапуск до проверки результата";
    case NoReturn:return L"Три проверки возврата не прошли";
    case Disconnected:return L"ASUS недоступен после очистки";
    default:return L"Не подтверждена предыдущая очистка";
    }
}
static bool connected=false;
static bool blackVisible(){return hBlack&&IsWindowVisible(hBlack)&&!IsIconic(hBlack);}
static bool manualBlack(){return !blackAuto&&blackVisible();}
static RECT panelBounds{};
static bool blackPaused=false;
static void save(){
    if(testMode)return;
    SetCfg(L"OledSeconds",elapsed);SetCfg(L"OledLater",(DWORD)snooze);
    SetCfg(L"OledReason",requested?DWORD(reason):0);
    SetCfg(L"OledRequested",(DWORD)requested);
}
// Split accounting at the instant the manual cover opens or closes. Keep
// fractional seconds across pauses and never charge a suspended interval.
static void accountTime(ULONGLONG now){
    ULONGLONG delta=previous?now-previous:0;
    previous=now;
    if(!enabled||!connected||!lit||requested||finish||blackPaused||delta>5000)return;
    static DWORD ms=0;
    ms+=(DWORD)delta;
    if(ms<1000)return;
    DWORD before=elapsed;
    elapsed+=ms/1000;ms%=1000;
    if(elapsed/60!=before/60)save();
}
static bool coversPanel(const RECT &cover,const RECT &panel){
    return !IsRectEmpty(&panel)&&cover.left<=panel.left&&cover.top<=panel.top&&
           cover.right>=panel.right&&cover.bottom>=panel.bottom;
}
static void syncBlackPause(){
    RECT cover{};
    bool covered=manualBlack()&&GetWindowRect(hBlack,&cover)&&coversPanel(cover,panelBounds);
    if(blackPaused==covered)return;
    accountTime(GetTickCount64());
    blackPaused=covered;
    if(enabled&&covered)save();
}
static void rememberPanel(HMONITOR screen){
    connected=screen!=nullptr;
    MONITORINFO mi={sizeof(mi)};
    panelBounds=screen&&GetMonitorInfoW(screen,&mi)?mi.rcMonitor:RECT{};
    syncBlackPause();
}
static void refresh(){rememberPanel(screens().asus);}
static bool shortcut=false;
static constexpr int shortcutId=404;
static void setShortcut(bool enable,bool interactive){
    if(enable==shortcut)return;
    if(enable){
        if(!RegisterHotKey(hMain,shortcutId,MOD_NOREPEAT|MOD_CONTROL|MOD_ALT,'O')){
            if(interactive)MessageBoxW(hMain,L"Не удалось назначить Ctrl + Alt + O. Возможно, сочетание уже занято.",caption,MB_ICONWARNING|MB_TOPMOST);
            else Log(L"OLED: не удалось назначить Ctrl + Alt + O");
            return;
        }
    }else UnregisterHotKey(hMain,shortcutId);
    shortcut=enable;
    if(interactive)SetCfg(L"OledShortcut",shortcut);
}
static void init(){
    if(testMode)return;
    setShortcut(GetCfg(L"OledShortcut",0)!=0,false);
    enabled=GetCfg(L"OledEnabled",0)!=0;
    automatic=GetCfg(L"OledAuto",0)!=0;
    moving=GetCfg(L"OledMove",1)!=0;
    for(auto n:hours)if(GetCfg(L"OledHours",8)==n)interval=n;
    elapsed=GetCfg(L"OledSeconds",0);snooze=GetCfg(L"OledLater",0);
    last=GetCfg(L"OledConfirmed",0);requested=GetCfg(L"OledRequested",0);
    lastCycle=GetCfg(L"OledLastCycle",0);
    lastKind=GetCfg(L"OledLastKind",0);
    if(GetCfg(L"OledLastReset",0)!=last){lastCycle=0;lastKind=0;}
    if(requested){
        DWORD r=GetCfg(L"OledReason",0);
        reason=r<=Disconnected?Reason(r):Unknown;
        if(reason==Waiting){
            reason=Restarted;save();
            record(pauseReason()+L". "+pendingLine());
        }
    }
    if((last||requested)&&GetFileAttributesW(LogPath(true).c_str())==INVALID_FILE_ATTRIBUTES){
        if(last)AppendLog(LogPath(true),L"На момент обновления. "+lastLine());
        if(requested)AppendLog(LogPath(true),L"На момент обновления. "+pendingLine()+L". "+pauseReason());
    }
    power=RegisterPowerSettingNotification(hMain,&displayState,DEVICE_NOTIFY_WINDOW_HANDLE);
    refresh();
}
static wstring status(){
    if(preview)return L"Пауза — проверка переноса окон";
    if(finish){
        if(!lit)return L"Пауза — дисплей выключен во время проверки";
        if(reason==LostReply||reason==SleepInterrupted)return L"Пауза — "+pauseReason();
        ULONGLONG now=GetTickCount64();
        if(now<finish)return L"Очистка · до проверки "+std::to_wstring((finish-now+999)/1000)+L" с";
        if(!connected)return L"Пауза — ждём подключения ASUS";
        return busy?L"Проверяем возврат экрана":L"Ожидание повторной проверки ASUS";
    }
    if(requested)return L"Пауза — "+pauseReason();
    if(!enabled)return L"Пауза — напоминания выключены";
    if(!connected)return L"Пауза — XG27AQDPG не обнаружен";
    if(!lit)return L"Пауза — Windows выключила дисплей";
    if(blackPaused)return L"Пауза — чёрный экран на ASUS";
    if(busy)return L"Проверка перед запуском";
    if(snooze>time(NULL))return L"Напоминание отложено до "+Clock(snooze);
    if(elapsed<interval*3600)return L"Идёт отсчёт времени работы экрана";
    if(*delivery)return delivery;
    ULONGLONG now=GetTickCount64();
    if(!repeatDue(now))return L"Повтор через "+std::to_wstring((repeatMs-(now-lastNotice)+59999)/60000)+L" мин";
    return L"Срок наступил · пора очистить пиксели";
}
static void note(const wstring &s){MessageBoxW(NULL,s.c_str(),caption,MB_OK|MB_TOPMOST);}
static bool ask(const wstring &s){
    return MessageBoxW(NULL,s.c_str(),caption,MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2|MB_TOPMOST)==IDYES;
}
static void later(unsigned seconds=1800){missedNotice=false;snooze=time(NULL)+seconds;save();record(L"Напоминание отложено до "+stamp(snooze));}
static void confirm(bool estimated=false){
    last=time(NULL);lastCycle=requested?requested:last;
    lastKind=estimated?2:1;
    SetCfg(L"OledLastCycle",(DWORD)lastCycle);SetCfg(L"OledLastKind",lastKind);SetCfg(L"OledLastReset",(DWORD)last);
    lastNotice=0;missedNotice=false;
    requested=0;reason=Unknown;elapsed=0;snooze=0;previous=0;delivery=L"";
    SetCfg(L"OledConfirmed",(DWORD)last);save();
    record((estimated?L"ASUS отвечает, очистка зачтена по оценке. ":L"Очистка отмечена пользователем. ")+
           lastLine()+L". Новый интервал — "+std::to_wstring(interval)+L" ч");
}
// Track only windows originally on ASUS. A window property disappears on destruction,
// so a recycled HWND cannot accidentally receive another application's placement.
struct Saved {
    HWND w; DWORD pid; WINDOWPLACEMENT placement; bool opera;
    unsigned retries=0;
    bool fullscreen=false;
    bool waiting=false; // candidate marked at the click, no move attempted yet
};
static std::vector<Saved> moved;
static const wchar_t *marker=L"StandReminder.OledMove.3.5";
static HANDLE token=nullptr;
static RECT original={};
static HMONITOR source;
static unsigned skipped=0;
// Resolve each eligible window during the manual snapshot only. Never move
// a protected process if Windows won't let us identify its executable.
static bool keepOnPrimary(const wstring &path){
    if(path.empty())return true;
    const wchar_t *exe=path.c_str()+(path.find_last_of(L"\\/")+1);
    return gameName(exe)||knownGames.count(path)||
        path.find(L"\\steamapps\\common\\")!=wstring::npos||
        path.find(L"\\xboxgames\\")!=wstring::npos||
        path.find(L"\\gog games\\")!=wstring::npos||
        path.find(L"\\gog galaxy\\games\\")!=wstring::npos||
        (path.find(L"\\epic games\\")!=wstring::npos&&!NeverAGame(path))||
        path==fsCandidate;
}
static bool manualCandidate(Saved &s,LONG_PTR style){
    HANDLE pr=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,s.pid);
    if(!pr)return false;
    wchar_t buf[1024];DWORD n=1024;
    bool ok=QueryFullProcessImageNameW(pr,0,buf,&n)!=FALSE;
    CloseHandle(pr);
    if(!ok)return false;
    wstring path=Lower(buf);
    if(keepOnPrimary(path))return false;
    // Protect a newly launched borderless game before the first statistics poll.
    if(!(style&WS_CAPTION)&&!IsIconic(s.w)&&!ignoredExe.count(path)&&!NeverAGame(path)){
        MONITORINFO mi={sizeof(mi)};RECT r;
        if(GetMonitorInfoW(source,&mi)&&GetWindowRect(s.w,&r)&&
           r.left<=mi.rcMonitor.left&&r.top<=mi.rcMonitor.top&&
           r.right>=mi.rcMonitor.right&&r.bottom>=mi.rcMonitor.bottom)return false;
    }
    auto exe=path.substr(path.find_last_of(L"\\/")+1);
    s.opera=exe==L"opera.exe"||exe==L"opera_gx.exe";
    return true;
}
static bool operaFullscreen(HWND w){
    MONITORINFO mi={sizeof(mi)};
    RECT bounds{};
    return !IsIconic(w)&&!IsZoomed(w)&&GetWindowRect(w,&bounds)&&
           GetMonitorInfoW(source,&mi)&&coversPanel(bounds,mi.rcMonitor);
}
static bool transferHidden(HWND w,LONG_PTR style,LONG_PTR ex,bool operaFull){
    if(!IsWindowVisible(w)||(style&WS_CHILD)||(ex&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)))return true;
    HWND owner=GetWindow(w,GW_OWNER);
    if(owner&&!(ex&WS_EX_APPWINDOW)&&(IsWindowVisible(owner)||(!(style&WS_SYSMENU)&&!operaFull)))return true;
    DWORD cloaked=0;
    return SUCCEEDED(DwmGetWindowAttribute(w,DWMWA_CLOAKED,&cloaked,sizeof cloaked))&&cloaked;
}
static BOOL CALLBACK collect(HWND w,LPARAM manual){
    if(w==GetShellWindow()||(!manual&&!IsWindowVisible(w)))return TRUE;
    wchar_t cls[128]={};GetClassNameW(w,cls,128);
    const bool browserFrame=manual&&!wcscmp(cls,L"Chrome_WidgetWin_1");
    if((!browserFrame&&!IsWindowVisible(w))||MonitorFromWindow(w,MONITOR_DEFAULTTONULL)!=source)return TRUE;
    if(!wcscmp(cls,L"Progman")||!wcscmp(cls,L"WorkerW")||!wcsncmp(cls,L"Shell_",6)||
       !wcscmp(cls,L"StandPopup")||!wcscmp(cls,L"StandBlackScreen"))return TRUE;
    auto style=GetWindowLongPtrW(w,GWL_STYLE),ex=GetWindowLongPtrW(w,GWL_EXSTYLE);
    if((style&WS_CHILD)||(!browserFrame&&transferHidden(w,style,ex,false)))return TRUE;
    Saved s={};s.w=w;s.placement.length=sizeof(WINDOWPLACEMENT);
    GetWindowThreadProcessId(w,&s.pid);
    if(manual&&!manualCandidate(s,style))return TRUE;
    s.fullscreen=s.opera&&operaFullscreen(w);
    if(browserFrame&&transferHidden(w,style,ex,s.fullscreen)){
        // A Chromium frame may change its visibility and styles during activation.
        // Never include a new HWND on a later pass or move a persistent utility window.
        RECT bounds{};
        if(!s.opera||IsIconic(w)||!GetWindowRect(w,&bounds)||
           bounds.right-bounds.left<320||bounds.bottom-bounds.top<180)return TRUE;
        s.waiting=true;
    }
    bool saved=GetWindowPlacement(w,&s.placement)!=FALSE;
    if(!saved&&s.opera&&browserFrame)s.waiting=true;
    if((saved||s.waiting)&&SetPropW(w,marker,token))moved.push_back(s);
    else {
        DWORD err=GetLastError();++skipped;
        if(s.opera)Log(L"Луна: Opera — нет доступа к окну, код "+std::to_wstring(err));
    }
    return TRUE;
}
static bool alive(const Saved &s){
    DWORD pid=0;GetWindowThreadProcessId(s.w,&pid);
    return pid==s.pid&&GetPropW(s.w,marker)==token;
}
static bool readyOpera(Saved &s){
    if(!s.waiting||!alive(s)||IsIconic(s.w)||MonitorFromWindow(s.w,MONITOR_DEFAULTTONULL)!=source)return false;
    s.fullscreen=operaFullscreen(s.w);
    if(transferHidden(s.w,GetWindowLongPtrW(s.w,GWL_STYLE),GetWindowLongPtrW(s.w,GWL_EXSTYLE),s.fullscreen))return false;
    s.placement.length=sizeof(WINDOWPLACEMENT);
    if(!GetWindowPlacement(s.w,&s.placement))return false;
    s.waiting=false;
    return true;
}
static RECT fit(RECT r,RECT from,RECT to){
    LONG width=std::min(r.right-r.left,to.right-to.left);
    LONG height=std::min(r.bottom-r.top,to.bottom-to.top);
    LONG x=std::clamp(to.left+r.left-from.left,to.left,to.right-width);
    LONG y=std::clamp(to.top+r.top-from.top,to.top,to.bottom-height);
    return {x,y,x+width,y+height};
}
static bool place(const Saved &s,RECT to,bool back){
    if(!alive(s))return true;
    WINDOWPLACEMENT wp=s.placement;
    if(!back || !EqualRect(&original,&to)){
        wp.rcNormalPosition=fit(wp.rcNormalPosition,original,to);
        wp.ptMaxPosition={-1,-1};wp.ptMinPosition={-1,-1};
        wp.flags&=~WPF_SETMINPOSITION;
    }
    if(wp.showCmd==SW_SHOWMINIMIZED)wp.showCmd=SW_SHOWMINNOACTIVE;
    wp.flags|=WPF_ASYNCWINDOWPLACEMENT;
    // Maximized windows otherwise sometimes keep their current monitor.
    if(wp.showCmd==SW_SHOWMAXIMIZED&&IsZoomed(s.w)){
        WINDOWPLACEMENT normal=wp;normal.showCmd=SW_SHOWNOACTIVATE;
        SetWindowPlacement(s.w,&normal);
    }
    return SetWindowPlacement(s.w,&wp)!=FALSE;
}
// Chromium may re-maximize on the old monitor before asynchronous placement completes.
// Keep the browser in a normal window sized to the destination until the cover closes.
static bool operaWide(const Saved &s){
    return s.opera&&s.placement.showCmd==SW_SHOWMAXIMIZED;
}
static bool operaMove(const Saved &s,HMONITOR destination,bool placementFirst=false){
    MONITORINFO mi={sizeof(mi)};
    if(s.waiting||!GetMonitorInfoW(destination,&mi)||IsRectEmpty(&mi.rcWork)||!alive(s)||IsIconic(s.w))return false;
    RECT r=s.fullscreen?mi.rcMonitor:mi.rcWork;
    if(!s.fullscreen&&!operaWide(s)){
        RECT work={mi.rcMonitor.left,mi.rcMonitor.top,mi.rcMonitor.left+mi.rcWork.right-mi.rcWork.left,
                   mi.rcMonitor.top+mi.rcWork.bottom-mi.rcWork.top};
        r=fit(s.placement.rcNormalPosition,original,work);
        OffsetRect(&r,mi.rcWork.left-work.left,mi.rcWork.top-work.top);
    }
    if(placementFirst&&!s.fullscreen){
        // Some browsers accept SetWindowPos but go back to their old maximized bounds.
        WINDOWPLACEMENT normal=s.placement;
        normal.flags=WPF_ASYNCWINDOWPLACEMENT;
        normal.showCmd=SW_SHOWNOACTIVATE;
        normal.ptMaxPosition={-1,-1};normal.ptMinPosition={-1,-1};
        normal.rcNormalPosition=r;
        OffsetRect(&normal.rcNormalPosition,mi.rcMonitor.left-mi.rcWork.left,mi.rcMonitor.top-mi.rcWork.top);
        if(SetWindowPlacement(s.w,&normal))return true;
    }
    if(IsZoomed(s.w))ShowWindowAsync(s.w,SW_SHOWNOACTIVATE);
    return SetWindowPos(s.w,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,
        SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS)!=FALSE;
}
static RECT workspace(HMONITOR h){
    MONITORINFO mi={sizeof(mi)};
    if(!GetMonitorInfoW(h,&mi))return {};
    // WINDOWPLACEMENT uses workspace coordinates for normal top-level windows.
    return {mi.rcMonitor.left,mi.rcMonitor.top,mi.rcMonitor.left+mi.rcWork.right-mi.rcWork.left,
            mi.rcMonitor.top+mi.rcWork.bottom-mi.rcWork.top};
}
static bool shift(Pair p,bool manual=false){
    if(!p.asus||!p.other||!moved.empty())return false;
    source=p.asus;original=workspace(source);RECT dest=workspace(p.other);
    if(IsRectEmpty(&original)||IsRectEmpty(&dest))return false;
    token=(HANDLE)(ULONG_PTR)(GetTickCount64()|1);
    skipped=0;
    if(manual&&!gamesLoaded)LoadGameLists();
    EnumWindows(collect,manual);
    unsigned rejected=0;
    for(const auto &s:moved){
        if(s.waiting)continue;
        if(s.opera&&s.placement.showCmd!=SW_SHOWMINIMIZED&&operaMove(s,p.other))continue;
        if(!place(s,dest,false))++rejected;
    }
    if(skipped||rejected)Log(L"Перенос: не удалось сохранить окон — "+std::to_wstring(skipped)+
        L", Windows отклонила перемещение — "+std::to_wstring(rejected));
    auto waiting=std::count_if(moved.begin(),moved.end(),[](const Saved &s){return s.waiting;});
    Log(L"Перенос: сохранено окон — "+std::to_wstring(moved.size()-waiting));
    if(waiting)Log(L"Луна: временно недоступных окон Opera — "+std::to_wstring(waiting));
    return true;
}
// Manual blackout and pixel cleaning never own the same snapshot at once.
static bool blackTransfer=false;
// Never infer success from a pending registry entry (restart, older version or lost reply).
static bool sentOK=false, deferredRestore=false;
static bool submitting=false;
static void suspendCycle(){
    if((submitting||sentOK)&&requested){
        reason=SleepInterrupted;
        record(pauseReason()+L". "+pendingLine());
    }
    sentOK=false;
}

static unsigned returnFailures=0;
// A different process may reject SetWindowPlacement even when SetWindowPos works.
static bool blackReturnNormal(const Saved &s,HMONITOR destination,RECT to){
    if(!blackTransfer||!alive(s))return false;
    bool wide=operaWide(s);
    if(!wide&&(s.placement.showCmd!=SW_SHOWNORMAL||IsIconic(s.w)||IsZoomed(s.w)))return false;
    MONITORINFO mi={sizeof(mi)};
    if(!GetMonitorInfoW(destination,&mi))return false;
    RECT r=s.placement.rcNormalPosition;
    if(!EqualRect(&original,&to))r=fit(r,original,to);
    OffsetRect(&r,mi.rcWork.left-to.left,mi.rcWork.top-to.top);
    if(wide&&(IsZoomed(s.w)||IsIconic(s.w)))ShowWindowAsync(s.w,SW_SHOWNOACTIVATE);
    bool ok=SetWindowPos(s.w,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,
        SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_ASYNCWINDOWPOS)!=FALSE;
    if(ok&&wide)ShowWindowAsync(s.w,SW_SHOWMAXIMIZED);
    return ok;
}
static bool restoreWindows(HMONITOR destination){
    if(!moved.empty()){
        if(!destination)return false;
        RECT to=workspace(destination);if(IsRectEmpty(&to))return false;
        // Retry only rejected manual returns. Never move a restored window twice.
        std::vector<Saved> pending;
        for(auto &s:moved)if(alive(s)){
            if(!s.waiting&&!place(s,to,true)&&!blackReturnNormal(s,destination,to)){
                if(blackTransfer&&s.retries<2){
                    ++s.retries;pending.push_back(s);continue;
                }
                Log(L"Windows отклонила возврат окна");
            }
            RemovePropW(s.w,marker);
        }
        moved.swap(pending);
        if(!moved.empty())return false;
    }
    return true;
}
static bool restore(){
    if(blackTransfer || (!moved.empty()&&!restoreWindows(screens().asus)))return false;
    finish=0;preview=false;sentOK=false;returnFailures=0;deferredRestore=false;nextProbe=0;return true;
}

// A return probe only reads the panel after the waiting period.
constexpr UINT Prepare=WM_APP+31,Result=WM_APP+32;
static ULONGLONG warning=0, quietUntil=0;
static bool checkingReturn=false, autoJob=false, announcing=false;
static DWORD inputStamp=0;
static bool mediaExe(const wstring &exe){
    if(BrowserExe(exe))return true;
    for(auto app:{L"vlc.exe",L"mpc-hc.exe",
                  L"mpc-hc64.exe",L"mpc-be64.exe",L"potplayermini64.exe",L"wmplayer.exe",
                  L"video.ui.exe",L"microsoft.media.player.exe",L"zoom.exe",L"ms-teams.exe"})
        if(exe==app)return true;
    return false;
}
static bool mediaForeground(){
    wstring exe=Lower(ForegroundExe());
    return exe==L"?"||mediaExe(exe);
}
static bool occupied(){return gameSession()||IsFullscreenApp();}
static bool protectedDisplay(){
    ULONG state=0;
    return CallNtPowerInformation(SystemExecutionState,nullptr,0,&state,sizeof state)!=0
        || (state&(ES_DISPLAY_REQUIRED))!=0;
}
static bool stillIdle(DWORD stamp){
    LASTINPUTINFO li={sizeof(li)};
    return GetLastInputInfo(&li)&&li.dwTime==stamp && GetTickCount()-stamp>=120000;
}
// Active render sessions on any output, including muted sessions. Fail closed.
template<class T> struct Com {
    T *p=nullptr;
    ~Com(){if(p)p->Release();}
};
static bool soundBusy(){
    Com<IMMDeviceEnumerator> devices;Com<IMMDeviceCollection> list;UINT count=0;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices.p)))||
       FAILED(devices.p->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&list.p))||
       FAILED(list.p->GetCount(&count)))return true;
    for(UINT i=0;i<count;++i){
        Com<IMMDevice> d;Com<IAudioSessionManager2> mgr;Com<IAudioSessionEnumerator> sessions;int n=0;
        if(FAILED(list.p->Item(i,&d.p))||
           FAILED(d.p->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,nullptr,(void**)&mgr.p))||
           FAILED(mgr.p->GetSessionEnumerator(&sessions.p))||FAILED(sessions.p->GetCount(&n)))return true;
        for(int j=0;j<n;++j){
            Com<IAudioSessionControl> sc;AudioSessionState st;
            if(FAILED(sessions.p->GetSession(j,&sc.p))||FAILED(sc.p->GetState(&st))||st==AudioSessionStateActive)return true;
        }
    }
    return false;
}
enum Outcome { Invalid, Cancelled, Sent, Uncertain, Back, Missing, Quiet };
enum Job { CheckSound, Manual, Idle, Return };
struct Work { HWND main;Job job;DWORD input;ULONGLONG start; };
static bool allow(Work &w){
    DWORD_PTR ok=0;
    return GetTickCount64()-w.start<15000 &&
        SendMessageTimeoutW(w.main,Prepare,w.job,w.input,SMTO_ABORTIFHUNG|SMTO_BLOCK,3000,&ok)&&ok;
}
static Outcome execute(Work &w){
    bool unattended=w.job==Idle||w.job==CheckSound;
    if(unattended && (!stillIdle(w.input)||protectedDisplay()||soundBusy()))return Cancelled;
    if(w.job==CheckSound)return Quiet;
    if(!allow(w))return Cancelled;
    Target t={};DWORD val=0,bright=0;
    bool valid=readPanel(&t,&val,&bright);
    Outcome result=Invalid;
    if(w.job==Return)result=valid?Back:Missing;
    else if(valid){
        result=Cancelled;
        DWORD current=0,limit=0;MC_VCP_CODE_TYPE type;
        Sleep(100);
        if((!unattended||(!soundBusy()&&stillIdle(w.input)&&!protectedDisplay())) &&
           GetVCPFeatureAndVCPFeatureReply(t.panel.hPhysicalMonitor,0xfd,&type,&current,&limit)&&
           limit==0x7879&&current==val&&GetTickCount64()-w.start<15000){
            DWORD_PTR accepted=0;
            Sleep(80);
            // Transfer first, then issue exactly one request. Never retry a write on timeout.
            if(SendMessageTimeoutW(w.main,Prepare,(WPARAM)t.screen,-1,SMTO_ABORTIFHUNG|SMTO_BLOCK,3000,&accepted)&&accepted &&
               (!unattended||(stillIdle(w.input)&&!protectedDisplay())))
                result=SetVCPFeature(t.panel.hPhysicalMonitor,0xfd,val|0x10)?Sent:Uncertain;
        }
    }
    releaseTarget(&t);return result;
}
static DWORD WINAPI worker(void *ptr){
    Work w=*(Work*)ptr;delete (Work*)ptr;
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    Outcome result=FAILED(hr)?Cancelled:execute(w);
    if(SUCCEEDED(hr))CoUninitialize();
    PostMessageW(w.main,Result,result,w.job);return 0;
}
static void launch(Job job,DWORD input=0){
    if(busy)return;
    busy=true;checkingReturn=job==Return;autoJob=job==Idle||job==CheckSound;inputStamp=input;
    Work *w=new Work{hMain,job,input,GetTickCount64()};
    HANDLE th=CreateThread(nullptr,0,worker,w,0,nullptr);
    if(th)CloseHandle(th);
    else {delete w;busy=false;quietUntil=GetTickCount64()+60000;Log(L"OLED: не удалось запустить проверку");}
}
static bool eligible(){
    return !blackTransfer&&enabled&&connected&&lit&&!requested&&!finish&&elapsed>=interval*3600&&snooze<=time(NULL);
}
static bool autoAllowed(){
    return eligible()&&automatic&&power&&!workout::inUse()&&!updBusy&&!manualBlack()&&GetTickCount64()>=quietUntil&&stillIdle(inputStamp)&&!protectedDisplay()&&!occupied()&&!mediaForeground();
}
static bool prepare(WPARAM wp,LPARAM lp){
    if(blackTransfer||!busy||testMode||!lit||!connected)return false;
    if(checkingReturn)return lp!=-1&&finish&&requested&&!preview&&GetTickCount64()>=finish;
    // autoAllowed rechecks game and media state before both read and write.
    if(requested||finish||(autoJob&&!autoAllowed()))return false;
    if(lp!=-1)return true;
    Pair p=screens();
    if(!p.asus||p.asus!=(HMONITOR)wp||updBusy)return false;
    if(moving&&p.count>1&&!shift(p))return false;
    // Persist the interlock before authorizing the only DDC write. A restart
    // between the write and Result must never silently start a second cycle.
    submitting=true;requested=time(NULL);reason=Waiting;save();
    if(GetCfg(L"OledRequested",0)!=(DWORD)requested)return false;
    if(blackAuto&&hBlack)ShowWindow(hBlack,SW_MINIMIZE);
    return true;
}
static void probeFailed(ULONGLONG now){
    nextProbe=now+60000;
    if(++returnFailures<3){
        record(connected?L"Проверка возврата не прошла, повтор через минуту":L"ASUS недоступен, повтор проверки через минуту");
        return;
    }
    if(reason==Waiting)reason=connected?NoReturn:Disconnected;
    save();
    // End the wait without erasing the pending request. Do not block other reminders.
    if(!restore()){
        deferredRestore=true;finish=0;sentOK=false;
    }
    lastNotice=0;
    record(pauseReason()+L". Проверьте счётчик ASUS. "+pendingLine());
}
static void result(Outcome r,Job job){
    busy=false;checkingReturn=false;
    ULONGLONG now=GetTickCount64();
    if(job==Return){
        if(!finish||preview||!requested||now<finish)return;
        const bool accepted=sentOK;
        if(r==Back&&lit&&connected&&restore()){
            lastNotice=0;
            if(accepted)confirm(true);
            else {save();record(pauseReason()+L". Требуется проверка результата");}
        }else probeFailed(now);
        return;
    }
    if(job==CheckSound){
        if(r==Quiet&&autoAllowed()&&(!cur||cur->kind==P_OLED)){
            warning=now+20000;
            if(cur)DismissAnimated();
            ShowPopup(P_OLED);
        }else quietUntil=now+30000;
        return;
    }
    if(r==Sent||r==Uncertain){
        const bool interrupted=submitting&&reason==SleepInterrupted;
        submitting=false;sentOK=r==Sent&&!interrupted;
        returnFailures=0;nextProbe=0;finish=now+390000;
        if(!requested)requested=time(NULL);
        if(!interrupted)reason=sentOK?Waiting:LostReply;
        save();
        record(wstring(job==Manual?L"Ручная очистка. ":L"Автоочистка. ")+
               (interrupted?pauseReason():(sentOK?L"Команда отправлена":L"Нет ответа на команду, повтор заблокирован")));
    }else{
        // Cancelled before SetVCPFeature. A negative DDC reply is Uncertain above.
        if(submitting){submitting=false;requested=0;reason=Unknown;save();}
        if(!restore()){preview=true;finish=now+10000;}
        quietUntil=now+120000;
        if(r==Invalid)later();
        record(wstring(job==Manual?L"Ручной запуск. ":L"Автозапуск. ")+
               (r==Invalid?L"Проверка DDC/CI не пройдена":L"Условия изменились до отправки")+L". Команда не отправлена");
        if(job==Manual)note(r==Invalid?
            L"ASUS обнаружен, но не прошёл проверку DDC/CI. Команда не отправлена. Проверьте вход DisplayPort и DDC/CI в меню монитора. Если открыт DisplayWidget Center, закройте его.":
            L"Запуск отменён до отправки команды. Проверьте, что дисплей включён, конфигурация экранов не менялась и обновление завершено.");
    }
}
static void blockedStart(const wstring &message){
    record(L"Ручная очистка не запущена. "+message);note(message);
}
static void command(int c,bool fromShortcut=false){
    if(c==History){
        wstring path=LogPath(true);
        if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES){
            note(L"История пока пуста. Новые события сохраняются с версии 3.14. Более ранние записи могут быть в общем журнале.");return;
        }
        if((INT_PTR)ShellExecuteW(hMain,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
            note(L"Откройте файл вручную\n"+path);
        return;
    }
    if(testMode||busy||announcing)return;
    if(c==Shortcut){setShortcut(!shortcut,true);return;}
    if(deferredRestore&&(c==Preview||c==Start)&&!restore()){
        note(L"Ожидается подключение ASUS для возврата окон.");return;
    }
    if(blackTransfer && (c==Preview||c==Start)){
        note(L"Сначала сверните чёрный экран, чтобы вернуть окна.");return;
    }
    announcing=true;
    if(c==Restore && finish){
        // Early window return must not skip the scheduled check or reset the counter.
        if(!(preview?restore():restoreWindows(screens().asus)))
            note(L"ASUS пока недоступен. Повторите после включения экрана.");
    }else if(!finish){
        if(c==Toggle){enabled=!enabled;if(!enabled){automatic=false;SetCfg(L"OledAuto",0);}SetCfg(L"OledEnabled",enabled);previous=0;refresh();}
        if(c==Transfer){moving=!moving;SetCfg(L"OledMove",moving);}
        if(c==Auto){
            if(automatic)automatic=false;
            else if(ask(L"Разрешить очистку без нажатия кнопки?\n\nТолько по истечении интервала и после 2 минут без ввода. Ещё 20 секунд на отмену мышью или клавиатурой. Экран погаснет примерно на 6 минут.\n\nИгры, звук и запросы видео блокируют запуск. Некоторые беззвучные видео могут не распознаться.")){
                automatic=true;enabled=true;SetCfg(L"OledEnabled",1);refresh();
            }
            SetCfg(L"OledAuto",automatic);
        }
        if(c>=Interval&&c<Shortcut){interval=hours[c-Interval];SetCfg(L"OledHours",interval);}
        if(c==Later)later(warning?1800:repeatSeconds);
        if(c==Done){
            int answer=MessageBoxW(nullptr,requested?
                L"Очистка завершилась и счётчик ASUS увеличился?\n\n«Да» — начать отсчёт заново.\n«Нет» — оставить накопленное время и отложить на 30 минут.\n«Отмена» — проверить позже.":
                L"Отметить выполненную очистку и начать отсчёт заново?",caption,
                (requested?MB_YESNOCANCEL|MB_DEFBUTTON3:MB_YESNO|MB_DEFBUTTON2)|MB_TOPMOST|MB_ICONQUESTION);
            if(answer==IDYES)confirm();
            else if(requested&&answer==IDNO){record(L"Очистка отклонена пользователем, автоочистка отключена. "+pendingLine());reason=Unknown;requested=0;later();automatic=false;SetCfg(L"OledAuto",0);}
            else if(requested)lastNotice=GetTickCount64();
        }
        if(c==Preview){
            if(occupied())note(L"Закройте игру или полноэкранное приложение перед проверкой.");
            else if(shift(screens())){preview=true;finish=GetTickCount64()+10000;}
            else note(L"Для проверки подключите XG27AQDPG через DisplayPort и второй экран в режиме расширения.");
        }
        if(c==Start&&!requested){
            Pair p=screens();rememberPanel(p.asus);
            if(p.matches>1)blockedStart(L"Обнаружено несколько XG27AQDPG. Для очистки оставьте активным только один монитор этой модели.");
            else if(!connected)blockedStart(L"Windows не обнаружила отдельный XG27AQDPG через DisplayPort. Проверьте подключение и вход монитора. При двух экранах выберите «Расширить» в Win + P.");
            else if(!lit)blockedStart(L"Windows сообщает, что экран выключен. Включите дисплей и повторите запуск.");
            else if(updBusy)blockedStart(L"Дождитесь окончания проверки или установки обновления.");
            else if(!fromShortcut||ask(L"Запустить очистку пикселей ASUS XG27AQDPG?\n\nЭкран погаснет примерно на 6 минут. Игра продолжится. Полноэкранное окно может остаться на погасшем мониторе.\n\nНе отключайте питание. Команда проверена на одном экземпляре этой модели.")){
                launch(Manual);
            }else {record(L"Ручной запуск отменён");later();}
        }
    }
    warning=0;announcing=false;
}

// Only the ordinary notice may bypass the guard for background games and video.
static ULONGLONG outsideSince=0;
static bool noticeBlocked(bool fullscreen){
    static DWORD cachedPid=0;
    static HWND cachedWindow=nullptr;
    static wstring exe;
    HWND fg=GetForegroundWindow();
    DWORD pid=0;
    if(!fg||!GetWindowThreadProcessId(fg,&pid)){outsideSince=0;return true;}
    if(fg!=cachedWindow||pid!=cachedPid){
        cachedWindow=fg;cachedPid=pid;
        exe=Lower(ForegroundExe());
        if(GetForegroundWindow()!=fg){cachedWindow=nullptr;outsideSince=0;return true;}
    }
    auto it=pidCache.find(pid);
    bool game=gameName(exe.c_str())||(it!=pidCache.end()&&knownGames.count(it->second.path));
    if(game||(fullscreen&&!mediaExe(exe))||(gameSession()&&exe==L"?")){
        outsideSince=0;
        return true;
    }
    return false;
}
static bool noticeReady(bool ready,bool blocked,ULONGLONG now){
    // ShouldDefer also covers GSI matches and allows the Dota menu.
    bool session=gameSession();
    bool fullscreen=GsiActive()?IsFullscreenApp():blocked;
    if(noticeBlocked(fullscreen)){
        delivery=session?L"Срок наступил · игра на экране":L"Ждём выхода из полного экрана";
        return false;
    }
    if(!session){outsideSince=0;return ready||fullscreen;}
    if(!outsideSince)outsideSince=now;
    if(now-outsideSince>=15000)return true;
    delivery=L"Ждём 15 секунд вне игры";
    return false;
}
static void tick(bool ready,bool away,bool blocked=false){
    if(testMode||(!enabled&&!finish&&!requested&&!deferredRestore))return;
    ULONGLONG now=GetTickCount64();
    if(deferredRestore&&now>=nextProbe&&!busy&&!blackTransfer){
        nextProbe=now+60000;
        refresh();
        if(connected)restore();
    }
    accountTime(now);
    if(blackTransfer)delivery=blackVisible()?L"Напоминание после закрытия чёрного экрана":L"Ждём возврата окон с чёрного экрана";
    if(busy||announcing||blackTransfer)return;
    if(finish){
        if(now<finish||now<nextProbe)return;
        if(preview){if(!restore())nextProbe=now+10000;}
        else if(lit){
            refresh();nextProbe=now+60000;
            if(connected){
                launch(Return);
                if(!busy)probeFailed(now);
            }else probeFailed(now);
        }
        return;
    }
    if(requested){
        if(ready&&!occupied()&&!away&&lit&&!cur&&!blackVisible()&&(!lastNotice||now-lastNotice>1800000)){
            lastNotice=now;ShowPopup(P_OLED);
        }
        return;
    }
    if(warning){
        delivery=L"Предупреждение об автоочистке";
        if(!ready||!autoAllowed()||!cur||cur->kind!=P_OLED||now>warning+3000){
            warning=0;quietUntil=now+120000;
            if(cur&&cur->kind==P_OLED)DismissAnimated();
        }else if(now>=warning){
            warning=0;DismissAnimated();launch(Idle,inputStamp);
        }
        return;
    }
    delivery=L"";
    if(elapsed<interval*3600){outsideSince=0;return;}
    if(deferredRestore){delivery=L"Ждём возврата окон";return;}
    if(!eligible())return;
    if(!noticeReady(ready,blocked,now)){
        if(!*delivery)delivery=L"Пауза после полного экрана";
        return;
    }
    if(updBusy){delivery=L"Идёт проверка обновлений";return;}
    if(now<quietUntil){delivery=L"Пауза перед повторной проверкой";return;}
    if(manualBlack()){delivery=L"Напоминание после закрытия чёрного экрана";return;}
    if(workout::inUse()){delivery=L"Пауза на время тренировки";return;}
    if(automatic&&power&&ready&&!gameSession()&&(!cur||cur->kind==P_OLED)){
        LASTINPUTINFO li={sizeof(li)};
        if(GetLastInputInfo(&li)&&GetTickCount()-li.dwTime>=120000&&!occupied()&&!mediaForeground()&&!protectedDisplay()){launch(CheckSound,li.dwTime);return;}
    }
    if(cur)delivery=cur->kind==P_OLED?L"Открыто напоминание об очистке":L"Ждём закрытия другого уведомления";
    else if(blackVisible())delivery=L"Напоминание после закрытия чёрного экрана";
    else if(away)delivery=L"Напоминание ждёт возвращения к ПК";
    else if(repeatDue(now)){
        missedNotice=false;lastNotice=now;
        ShowPopup(P_OLED);
        delivery=L"Открыто напоминание об очистке";
    }
}
static HMENU menu(){
    HMENU m=CreatePopupMenu();
    AppendMenuW(m,MF_GRAYED,0,remaining().c_str());
    AppendMenuW(m,MF_GRAYED,0,status().c_str());
    AppendMenuW(m,MF_GRAYED,0,lastLine().c_str());
    if(requested)AppendMenuW(m,MF_GRAYED,0,pendingLine().c_str());
    AppendMenuW(m,MF_STRING,History,L"История очисток OLED…");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    if(finish){if(preview||!moved.empty())AppendMenuW(m,MF_STRING,Restore,L"Вернуть окна сейчас");return m;}
    if(requested)AppendMenuW(m,MF_STRING,Done,L"Подтвердить результат…");
    else AppendMenuW(m,MF_STRING,Start,L"Начать очистку (≈ 6 мин)");
    AppendMenuW(m,MF_STRING|(shortcut?MF_CHECKED:0),Shortcut,L"Ctrl + Alt + O для ручной очистки");
    AppendMenuW(m,MF_STRING|(enabled?MF_CHECKED:0),Toggle,L"Напоминать об очистке");
    HMENU choices=CreatePopupMenu();
    for(int i=0;i<4;i++)AppendMenuW(choices,MF_STRING|(interval==hours[i]?MF_CHECKED:0),Interval+i,(std::to_wstring(hours[i])+L" ч").c_str());
    AppendMenuW(m,MF_POPUP,(UINT_PTR)choices,L"Интервал");
    AppendMenuW(m,MF_STRING|(automatic?MF_CHECKED:0),Auto,L"Автоочистка после 2 мин бездействия");
    AppendMenuW(m,MF_STRING|(moving?MF_CHECKED:0),Transfer,L"Переносить окна на второй экран");
    AppendMenuW(m,MF_STRING,Preview,L"Проверить перенос на 10 секунд");
    if(!requested)AppendMenuW(m,MF_STRING,Done,L"Я уже выполнил очистку…");
    return m;
}
} // namespace oled
