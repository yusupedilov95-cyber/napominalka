// Windows x64. Single experimental request for ASUS XG27AQDPG.
// x86_64-w64-mingw32-gcc -std=c11 -Wall -O2 -static -municode -mwindows -s OLED-Clean-Test.c -ldxva2 -o OLED-Clean-Test.exe
// Hypothesis based on https://github.com/Reznov6896/asus-xg27aqwmg-ddc
// and https://github.com/ReverendRick/pixel-clean-gui (different models).
#define _WIN32_WINNT 0x0a00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
static const WCHAR title[]=L"OLED Cleaning Test 1.0   |   XG27AQDPG";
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
    char *caps=calloc(n+1,1);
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
static int runTest(void){
    Target a={0},b={0};DWORD old=0,brightness=0,now=0,level=0;
    BOOL ok=readPanel(&a,&old,&brightness);
    releaseTarget(&a);
    if(!ok){
        MessageBoxW(NULL,L"Проверка не пройдена. Требуется один ASUS XG27AQDPG на DisplayPort с параметрами из отчётов.\n\nКоманда не отправлена. Проверьте подключение и запустите OLED Check.",title,MB_ICONWARNING);
        return 1;
    }
    WCHAR msg[1024];
    swprintf(msg,1024,L"ASUS XG27AQDPG  •  DisplayPort\nЯркость %lu из 100. Uniform Brightness %ls.\nVCP FD   0x%04lX → 0x%04lX\n\n"
        L"Отправить экспериментальную команду Pixel Cleaning один раз?\nНа этой модели назначение бита не подтверждено. Возможны изменение настроек или отсутствие эффекта.\n\n"
        L"Продолжайте только если пришло время очистки. Сохраните работу. Экран может погаснуть примерно на 6 минут. Не отключайте питание и не включайте монитор до завершения.\n\n"
        L"«Нет» — закрыть без изменений.",brightness,(old&0x40)?L"вкл.":L"выкл.",old,old|0x10UL);
    if(MessageBoxW(NULL,msg,title,MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING|MB_SETFOREGROUND)!=IDYES)return 0;
    if(!readPanel(&b,&now,&level)||a.screen!=b.screen||now!=old||level!=brightness){
        releaseTarget(&b);
        MessageBoxW(NULL,L"Повторная проверка не пройдена. Команда не отправлена.",title,MB_ICONWARNING);
        return 1;
    }
    Sleep(80);
    BOOL sent=SetVCPFeature(b.panel.hPhysicalMonitor,0xfd,now|0x0010UL);
    DWORD err=GetLastError();
    releaseTarget(&b);
    if(!sent)swprintf(msg,1024,L"Ответ не получен (0x%08lX). Монитор мог принять запрос. Не повторяйте его. Проверьте счётчик очисток после возвращения изображения.",err);
    MessageBoxW(NULL,sent?L"Запрос отправлен. Это не подтверждает очистку. Дождитесь возврата изображения и проверьте счётчик в меню OLED. Не повторяйте запрос.":msg,title,MB_ICONINFORMATION);
    return sent?0:2;
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE prev,PWSTR args,int show){
    (void)h;(void)prev;(void)args;(void)show;
    HANDLE lock=CreateMutexW(NULL,FALSE,L"Local\\XG27AQDPG-OLED-Test");
    if(!lock||GetLastError()==ERROR_ALREADY_EXISTS){if(lock)CloseHandle(lock);return 1;}
    int rc=runTest();CloseHandle(lock);return rc;
}
