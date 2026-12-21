#pragma once
// UI thread only. A temporary, non-activating primary display cover.
// No capture, input hooks, monitor commands, or permanent shell changes.
namespace protection {
static bool dim=false, side=false, desktop=false;
static const wchar_t *keys[]={L"GamePerformance",L"IdleDim",L"SecondOnly",L"HideDesktop"};
static const wchar_t *labels[]={
    L"Максимальная производительность в играх",
    L"Ступенчатое затемнение",
    L"Гасить основной при работе на втором",
    L"Скрывать рабочий стол при простое"};
static const wchar_t *tips[]={
    L"Пауза фоновых задач до закрытия игры",
    L"Через 1 и 3 мин, чёрный экран через 5 мин",
    L"Через 3 мин. Окна остаются на месте",
    L"Чёрный экран через минуту на рабочем столе"};
static bool &on(int id){
    switch(id){
    case M_PERF:return performance;
    case M_DIM:return dim;
    case M_SIDE:return side;
    default:return desktop;
    }
}
static void load(){
    for(int id=M_PERF;id<=M_DESKTOP;++id)on(id)=GetCfg(keys[id-M_PERF],id==M_PERF)!=0;
}
static HWND cover=nullptr;
static BYTE opacity=0;
static ULONGLONG secondSince=0;
static void clear(){
    if(cover)DestroyWindow(cover);
    cover=nullptr;opacity=0;
}
static void reset(){clear();secondSince=0;}
static void toggle(int id){
    on(id)=!on(id);SetCfg(keys[id-M_PERF],on(id));reset();
    if(blackAuto&&hBlack)ShowWindow(hBlack,SW_MINIMIZE);
}
static void show(BYTE alpha){
    if(!alpha){clear();return;}
    if(cover&&alpha==opacity)return;
    MONITORINFO mi={sizeof(mi)};
    if(!GetMonitorInfoW(BlackPrimary(),&mi)){reset();return;}
    RECT r=mi.rcMonitor;
    if(!cover){
        WNDCLASSW wc={};
        wc.lpfnWndProc=DefWindowProcW;wc.hInstance=hInst;
        wc.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
        wc.lpszClassName=L"StandPrimaryCover";
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
        cover=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,
            wc.lpszClassName,L"",WS_POPUP,r.left,r.top,r.right-r.left,r.bottom-r.top,
            nullptr,nullptr,hInst,nullptr);
    }
    if(!cover||!SetLayeredWindowAttributes(cover,0,alpha,LWA_ALPHA)||
       !SetWindowPos(cover,HWND_TOPMOST,0,0,0,0,SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE)){
        reset();return;
    }
    opacity=alpha;
}
static BYTE level(DWORD idle,bool shell,bool onSecond){
    if(onSecond||(desktop&&shell&&idle>=60))return 255;
    if(!dim||idle<60)return 0;
    return idle>=300?255:idle>=180?198:113;
}
static void tick(){
    if(gameSession()){
        if(cover||secondSince)reset();
        if(blackAuto&&hBlack)ShowWindow(hBlack,SW_MINIMIZE);
        return;
    }
    if(workout::inUse()){
        if(cover||secondSince)reset();
        if(blackAuto&&hBlack)ShowWindow(hBlack,SW_MINIMIZE);
        return;
    }
    if(!dim&&!side&&!desktop){BlackAutoCheck();return;}
    if(!oled::lit||oled::busy||oled::finish||oled::warning||oled::blackVisible()||cur){
        reset();return;
    }
    LASTINPUTINFO li={sizeof(li)};
    if(!GetLastInputInfo(&li)){reset();return;}
    DWORD idle=(GetTickCount()-li.dwTime)/1000;
    HWND fg=GetForegroundWindow();
    if(!fg){reset();return;}
    bool other=false;
    if(side){
        POINT pt;
        HMONITOR primary=BlackPrimary();
        HMONITOR dest=MonitorFromWindow(fg,MONITOR_DEFAULTTONULL);
        if(dest&&dest!=primary&&GetCursorPos(&pt)&&MonitorFromPoint(pt,MONITOR_DEFAULTTONULL)==dest){
            ULONGLONG now=GetTickCount64();
            if(!secondSince)secondSince=now;
            other=now-secondSince>=180000;
        }else secondSince=0;
    }
    bool shell=false;
    if(desktop&&idle>=60){
        wchar_t cls[64]={};GetClassNameW(fg,cls,64);
        shell=fg==GetShellWindow()||!wcscmp(cls,L"Progman")||!wcscmp(cls,L"WorkerW");
    }
    BYTE alpha=level(idle,shell,other);
    if(!alpha){
        clear();
        if(!dim&&idle>=60&&!secondSince&&!oled::mediaForeground())BlackAutoCheck();
        return;
    }
    // A fullscreen player on the secondary display can keep playing there.
    bool secondary=other&&MonitorFromWindow(fg,MONITOR_DEFAULTTONULL)!=BlackPrimary();
    if(oled::protectedDisplay()||(!secondary&&(IsFullscreenApp()||oled::mediaForeground()))){
        clear();return;
    }
    show(alpha);
}
}
