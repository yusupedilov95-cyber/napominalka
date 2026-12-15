// Windows 10/11 x64. Build with MinGW-w64:
// x86_64-w64-mingw32-gcc -std=c11 -O2 -Wall -municode -static -s OLED-Check.c -ldxva2 -lshell32 -o OLED-Check.exe
#define _WIN32_WINNT 0x0a00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <stdio.h>
#include <wchar.h>
#include <stdlib.h>
#include <stdarg.h>

static HANDLE report=INVALID_HANDLE_VALUE;
static WCHAR filename[MAX_PATH];
static int count,found;
static void writeText(const WCHAR *s,BOOL save) {
    DWORD n=0;
    HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
    BOOL console=GetConsoleMode(out,&n);
    if(console) WriteConsoleW(out,s,(DWORD)wcslen(s),&n,NULL);
    if(!console || (save && report!=INVALID_HANDLE_VALUE)){
        int bytes=WideCharToMultiByte(CP_UTF8,0,s,-1,NULL,0,NULL,NULL);
        char *buf=malloc(bytes);
        if(!buf || bytes<1) exit(2);
        WideCharToMultiByte(CP_UTF8,0,s,-1,buf,bytes,NULL,NULL);
        if(!console) WriteFile(out,buf,bytes-1,&n,NULL);
        if(save && report!=INVALID_HANDLE_VALUE &&
           (!WriteFile(report,buf,bytes-1,&n,NULL)||n!=(DWORD)bytes-1)){
            CloseHandle(report);report=INVALID_HANDLE_VALUE;
        }
        free(buf);
    }
}
static void line(const WCHAR *fmt,...){
    WCHAR buf[1024];
    va_list args;va_start(args,fmt);
    vswprintf(buf,1024,fmt,args);va_end(args);buf[1023]=0;
    writeText(buf,TRUE);writeText(L"\r\n",TRUE);
}
static BOOL startFile(const WCHAR *dir){
    if(wcslen(dir)>MAX_PATH-60) return FALSE;
    SYSTEMTIME t;GetLocalTime(&t);
    swprintf(filename,MAX_PATH,L"%ls\\OLED-report-%04u%02u%02u-%02u%02u%02u-%lu.txt",
        dir,t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,GetCurrentProcessId());
    report=CreateFileW(filename,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if(report==INVALID_HANDLE_VALUE) return FALSE;
    DWORD n;WriteFile(report,"\xef\xbb\xbf",3,&n,NULL);return TRUE;
}
static BOOL target(const WCHAR *s){
    for(;*s;s++)if(!_wcsnicmp(s,L"XG27AQDPG",9))return TRUE;
    return FALSE;
}
// Use only display names and connector type, never log paths or serial numbers.
static BOOL identify(const WCHAR *gdi){
    UINT32 np=0,nm=0;BOOL match=FALSE;unsigned hits=0;
    if(GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&np,&nm)!=ERROR_SUCCESS)return FALSE;
    DISPLAYCONFIG_PATH_INFO *paths=calloc(np,sizeof(*paths));
    DISPLAYCONFIG_MODE_INFO *modes=calloc(nm,sizeof(*modes));
    if(paths && modes && QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&np,paths,&nm,modes,NULL)==ERROR_SUCCESS){
        for(UINT32 i=0;i<np;i++){
            DISPLAYCONFIG_SOURCE_DEVICE_NAME src={0};
            DISPLAYCONFIG_TARGET_DEVICE_NAME dst={0};
            src.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            src.header.size=sizeof(src);src.header.adapterId=paths[i].sourceInfo.adapterId;
            src.header.id=paths[i].sourceInfo.id;
            if(DisplayConfigGetDeviceInfo(&src.header)!=ERROR_SUCCESS||_wcsicmp(src.viewGdiDeviceName,gdi))continue;
            hits++;
            dst.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
            dst.header.size=sizeof(dst);dst.header.adapterId=paths[i].targetInfo.adapterId;
            dst.header.id=paths[i].targetInfo.id;
            if(DisplayConfigGetDeviceInfo(&dst.header)!=ERROR_SUCCESS)continue;
            line(L"Модель Windows: %ls",dst.monitorFriendlyDeviceName);
            int port=paths[i].targetInfo.outputTechnology;
            line(L"Подключение: %ls (%d)",port==10?L"DisplayPort":port==5?L"HDMI":L"другое",port);
            if(target(dst.monitorFriendlyDeviceName))match=TRUE;
        }
    }
    free(paths);free(modes);return hits==1 && match;
}
static BOOL capabilities(HANDLE h,BOOL *asus){
    DWORD size=0;
    if(!GetCapabilitiesStringLength(h,&size)){
        line(L"Длина списка DDC/CI недоступна, ошибка 0x%08lX",GetLastError());return FALSE;
    }
    if(!size||size>65536){line(L"Некорректная длина списка: %lu",size);return FALSE;}
    char *s=calloc(size+1,1);WCHAR *w=calloc(size+1,sizeof(WCHAR));BOOL ok=FALSE;
    if(s && w){
        if(CapabilitiesRequestAndCapabilitiesReply(h,s,size) && *s){
            for(DWORD i=0;i<size && s[i];i++)w[i]=(s[i]>=32 && s[i]<=126)?s[i]:L' ';
            line(L"Список функций монитора (MCCS capabilities):");
            writeText(w,TRUE);line(L"");
            if(target(w))*asus=TRUE;
            ok=TRUE;
        }else line(L"Список функций недоступен, ошибка 0x%08lX",GetLastError());
    }
    free(s);free(w);return ok;
}
static BOOL feature(HANDLE h,BYTE code,const WCHAR *name){
    DWORD val=0,max=0;MC_VCP_CODE_TYPE type;
    Sleep(70);
    if(!GetVCPFeatureAndVCPFeatureReply(h,code,&type,&val,&max)){
        line(L"VCP %02X  %ls — нет ответа (0x%08lX)",code,name,GetLastError());return FALSE;
    }
    line(L"VCP %02X  %ls — %lu (0x%04lX), максимум %lu (0x%04lX)",code,name,val,val,max,max);
    return TRUE;
}
static void inspect(HANDLE h,BOOL asus){
    BOOL caps=capabilities(h,&asus);
    int reads=feature(h,0x10,L"Яркость");
    reads+=feature(h,0x12,L"Контрастность");
    reads+=feature(h,0x60,L"Вход");
    reads+=feature(h,0xD6,L"Режим питания");
    reads+=feature(h,0xDF,L"Версия MCCS");
    if(asus){
        found++;
        line(L"Обнаружен XG27AQDPG. Только чтение кода производителя.");
        reads+=feature(h,0xFD,L"Данные производителя, назначение не подтверждено");
    }
    line(L"DDC/CI: %ls. Прочитано параметров: %d.",reads?L"чтение работает":
         caps?L"получен только список функций":L"связь не подтверждена",reads);
}
static BOOL CALLBACK screen(HMONITOR hm,HDC dc,LPRECT r,LPARAM lp){
    (void)dc;(void)r;(void)lp;
    MONITORINFOEXW info={0};info.cbSize=sizeof(info);
    line(L"\r\nЭкран %d",++count);
    BOOL match=GetMonitorInfoW(hm,(MONITORINFO*)&info) && identify(info.szDevice);
    DWORD n=0;
    if(!GetNumberOfPhysicalMonitorsFromHMONITOR(hm,&n)||!n||n>128){
        line(L"Физические мониторы недоступны, код 0x%08lX",GetLastError());return TRUE;
    }
    PHYSICAL_MONITOR *mon=calloc(n,sizeof(*mon));
    if(!mon)return TRUE;
    if(GetPhysicalMonitorsFromHMONITOR(hm,n,mon)){
        for(DWORD i=0;i<n;i++){
            line(L"Описание: %ls",mon[i].szPhysicalMonitorDescription);
            inspect(mon[i].hPhysicalMonitor,(n==1 && match)||target(mon[i].szPhysicalMonitorDescription));
        }
        DestroyPhysicalMonitors(n,mon);
    }else line(L"Ошибка доступа к дисплеям 0x%08lX",GetLastError());
    free(mon);return TRUE;
}
int wmain(void){
    WCHAR dir[MAX_PATH]={0};
    DWORD len=GetModuleFileNameW(NULL,dir,MAX_PATH);
    WCHAR *end=(len && len<MAX_PATH)?wcsrchr(dir,L'\\'):NULL;
    if(end){*end=0;startFile(dir);}
    if(report==INVALID_HANDLE_VALUE && SUCCEEDED(SHGetFolderPathW(NULL,CSIDL_DESKTOPDIRECTORY,NULL,0,dir)))startFile(dir);
    line(L"OLED Check 1.0  |  Только чтение DDC/CI");
    line(L"Опрос мониторов. Дождитесь окончания проверки.");
    if(!EnumDisplayMonitors(NULL,NULL,screen,0)||!count)line(L"Не удалось получить список экранов.");
    if(!found)line(L"XG27AQDPG не удалось однозначно опознать при опросе DDC/CI.");
    line(L"Запись настроек и запуск очистки не выполнялись.");
    if(report!=INVALID_HANDLE_VALUE){
        CloseHandle(report);writeText(L"\r\nГотово. Отчёт сохранён в файле\r\n",FALSE);
        writeText(filename,FALSE);
    }else writeText(L"Файл сохранить не удалось. Скопируйте текст из окна.",FALSE);
    writeText(L"\r\nНажмите Enter, чтобы закрыть окно.\r\n",FALSE);
    WCHAR buf[4];DWORD n;ReadConsoleW(GetStdHandle(STD_INPUT_HANDLE),buf,4,&n,NULL);
    return 0;
}
