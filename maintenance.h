#pragma once
#include <bcrypt.h>
namespace maintenance {
enum { Work=2000, Break, Snooze, Ignore, Keys, KeyList, Folder, Changes, Rollback };
static bool shortcuts=false,rollback=false,news=false;
static const UINT keys[]={'N','R','T','B'};
static const wchar_t *history=
    L"3.28\nИсправлен перенос окон Opera при ручном включении чёрного экрана. В первые секунды программа проверяет монитор браузера и повторяет перенос при необходимости.\n\n"
    L"3.27\nЧёрный экран на одном мониторе больше не блокирует напоминания о перерыве на втором. После сворачивания игры отложенное окно появится на свободном экране. «Напомнить сейчас» работает сразу.\n\n"
    L"3.26\n«Напомнить сейчас» и Ctrl+Alt+R работают даже во время матча. Автоматические напоминания учитывают победу команды в Dota 2 и выход из игры.\n\n"
    L"3.25\nПосле отдыха появляется уведомление с номером подхода и звучит встроенный сигнал. Окно видно и поверх тренировки, и в полноэкранном браузере.\n\n"
    L"3.24\nВ тренировках A и B по умолчанию отмечается каждый подход. Между подходами запускается отдых. Номер подхода виден в окне, уведомлении и меню возле часов.\n\n"
    L"3.23\nПерерывы видны поверх полноэкранного браузера. Журнал показывает причину задержки каждого напоминания. Ручной чёрный экран на ASUS приостанавливает отсчёт до очистки OLED.\n\n"
    L"3.22\nДомашние тренировки A и B. Старт с любого упражнения, отдых от 60 до 180 секунд, сигнал и ручная отметка за упражнение или подход.\n\n"
    L"3.21\nСкрытие уведомлений в игре, приём данных Dota 2 без ожидания, защита очистки OLED при перезапуске, проверка обновлений и импорта, исправления статистики и дат.\n\n"
    L"3.20\nПовтор уведомления OLED через 10 минут, показ пропущенного напоминания при возвращении и повтор возврата окон после чёрного экрана.\n\n"
    L"3.19\nРучной чёрный экран оставляет распознанные игры на основном мониторе. Очистка OLED по кнопке без дополнительного вопроса. Повтор установки при временной блокировке файла.\n\n"
    L"3.18\nПеренос развёрнутого окна Opera на второй экран и диагностика в журнале событий.\n\n"
    L"3.17\nПовторная проверка перекрытия окон после ручного включения чёрного экрана. Учитывается активное окно перед кликом по луне.\n\n"
    L"3.16\nПри ручном включении чёрного экрана переднее окно основного монитора поднимается поверх обычных окон второго экрана.\n\n"
    L"3.15\nНапоминание OLED через 15 секунд вне игры и при просмотре стрима. Повтор через 30 минут. Автоочистка по-прежнему ждёт окончания игры и видео.\n\n"
    L"3.14\nТаймер OLED, причина паузы, дата последней очистки и журнал запусков и результатов.\n\n"
    L"3.13\nПроверка переноса окон при ручном открытии чёрного экрана. Повторная попытка для окон, оставшихся на основном мониторе.\n\n"
    L"3.12\nАвтоматический возврат окон и новый отсчёт после штатного цикла OLED. Ручная проверка при неопределённом результате.\n\n"
    L"3.11\nРучная очистка OLED доступна во время игры и в полноэкранном режиме. Уточнены сообщения о подключении монитора.\n\n"
    L"3.10\nИсправлено сворачивание чёрного экрана при удержании Shift или Ctrl и автоповторе клавиш.\n\n"
    L"3.9\nИсправлены свойства ярлыка луны. Дополнительно доступны Ctrl + клик и команда для всех мониторов в меню возле часов.\n\n"
    L"3.8\nShift + клик по луне закрывает все экраны без переноса окон. Клик по любому экрану возвращает изображение.\n\n"
    L"3.7\nИгровой режим, ступенчатое затемнение, защита рабочего стола и основного экрана. Возврат к 3.6.\n\n"
    L"3.6\nЧёрный экран при ручном включении переносит окна на второй монитор и возвращает их при сворачивании. Автоматическое затемнение окна не перемещает.\n\n"
    L"3.5\n"
    L"• Очистка OLED для ASUS XG27AQDPG, перенос окон и проверка на 10 секунд. Автоочистка включается отдельно.\n"
    L"• Интервалы работы и отдыха, горячие клавиши, очередь уведомлений.\n"
    L"• Ежедневные копии данных, история версий и возврат к 3.4.\n\n"
    L"3.4\nПовторные переключения Alt+Tab больше не вызывают одно и то же напоминание. Исправлены повторы после таймера и переноса напоминаний.\n\n"
    L"3.3\nПовторяющиеся напоминания по дням.";
static wstring folder(){
    wchar_t root[MAX_PATH]={};
    if(FAILED(SHGetFolderPathW(NULL,CSIDL_LOCAL_APPDATA,NULL,0,root)))return {};
    wstring s=wstring(root)+L"\\Napominalka";CreateDirectoryW(s.c_str(),NULL);
    s+=L"\\Backups";CreateDirectoryW(s.c_str(),NULL);return s;
}
static volatile LONG exporting=0;
static DWORD WINAPI backupProc(LPVOID){
    wstring dir=folder(), dest=dir+L"\\StandReminder-"+DayKey(time(NULL))+L".reg",tmp=dest+L".tmp";
    wchar_t system[MAX_PATH]={};bool ok=false;
    if(!dir.empty()&&GetSystemDirectoryW(system,MAX_PATH)){
        wstring exe=wstring(system)+L"\\reg.exe";
        wstring cmd=L"\""+exe+L"\" export HKCU\\Software\\StandReminder \""+tmp+L"\" /y";
        STARTUPINFOW si={sizeof(si)};PROCESS_INFORMATION pi={};
        if(CreateProcessW(exe.c_str(),cmd.data(),NULL,NULL,FALSE,CREATE_NO_WINDOW|BELOW_NORMAL_PRIORITY_CLASS,NULL,NULL,&si,&pi)){
            DWORD rc=1;
            if(WaitForSingleObject(pi.hProcess,60000)==WAIT_OBJECT_0&&GetExitCodeProcess(pi.hProcess,&rc)&&!rc)
                ok=MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
            CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
        }
    }
    if(ok){
        WIN32_FIND_DATAW f={};HANDLE scan=FindFirstFileW((dir+L"\\StandReminder-????" L"-??" L"-??.reg").c_str(),&f);
        std::vector<wstring> files;
        if(scan!=INVALID_HANDLE_VALUE){
            do{if(!(f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))files.push_back(f.cFileName);}while(FindNextFileW(scan,&f));
            FindClose(scan);
            std::sort(files.begin(),files.end());
            for(size_t i=7;i<files.size();i++)DeleteFileW((dir+L"\\"+files[i-7]).c_str());
        }
    }
    InterlockedExchange(&exporting,0);return ok?0:1;
}
static void backup(){
    if(testMode||InterlockedCompareExchange(&exporting,1,0))return;
    HANDLE t=CreateThread(NULL,0,backupProc,NULL,0,NULL);
    if(t)CloseHandle(t);else InterlockedExchange(&exporting,0);
}
static bool matchesFile(const wstring &path,const std::string &expected,DWORD expectedSize=0){
    if(expected.size()!=64)return false;
    HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(f==INVALID_HANDLE_VALUE)return false;
    LARGE_INTEGER size={};
    if(!GetFileSizeEx(f,&size)||size.QuadPart<1||size.QuadPart>64*1024*1024||
       (expectedSize&&size.QuadPart!=expectedSize)){CloseHandle(f);return false;}
    DWORD n=0;std::vector<BYTE> bytes((size_t)size.QuadPart);
    bool ok=ReadFile(f,bytes.data(),(DWORD)bytes.size(),&n,NULL)&&n==bytes.size();
    CloseHandle(f);if(!ok)return false;
    BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;BYTE digest[32]={};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,0)!=0)return false;
    ok=BCryptCreateHash(alg,&hash,NULL,0,NULL,0,0)==0&&BCryptHashData(hash,bytes.data(),n,0)==0&&
       BCryptFinishHash(hash,digest,sizeof digest,0)==0;
    if(hash)BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg,0);
    static constexpr char hex[]="0123456789abcdef";
    for(size_t i=0;i<sizeof digest;i++)
        if(expected[2*i]!=hex[digest[i]>>4]||expected[2*i+1]!=hex[digest[i]&15])return false;
    return ok;
}
static bool version327(const wstring &path){
    return matchesFile(path,"ea9115835acc84282ccf365863019f3b52c680a1c3b02f37f4f3c7ad5c5c5b1a",3719168);
}
static wstring previous(){wstring dir=folder();return dir.empty()?wstring():dir+L"\\Napominalka-3.27.exe";}
static void retain(){
    auto old=ExePath()+L".old",dest=previous();
    if(!dest.empty()&&version327(old))CopyFileW(old.c_str(),dest.c_str(),FALSE);
}
static void disableKeys(){
    for(int i=0;i<4;i++)UnregisterHotKey(hMain,400+i);
    shortcuts=false;
}
static bool enableKeys(){
    for(int i=0;i<4;i++)if(!RegisterHotKey(hMain,400+i,MOD_NOREPEAT|MOD_CONTROL|MOD_ALT,keys[i])){
        for(int j=0;j<i;j++)UnregisterHotKey(hMain,400+j);
        return false;
    }
    shortcuts=true;return true;
}
static int minutes(const wchar_t *key,int def,int limit){
    DWORD v=GetCfg(key,def);return v>=1&&v<=(DWORD)limit?(int)v:def;
}
static void load(){
    WORK_MIN=minutes(L"WorkMinutes",60,480);
    STAND_MIN=minutes(L"BreakMinutes",5,60);
    SNOOZE_MIN=minutes(L"SnoozeMinutes",5,120);
    IGNORE_MIN=minutes(L"RepeatMinutes",15,240);
}
}
