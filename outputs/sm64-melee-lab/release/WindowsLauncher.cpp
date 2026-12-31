// Native launcher only. Game data is prepared locally; no network requests.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cwchar>
#include <string>
#include <vector>

static std::wstring quote(const std::wstring& value) {
    std::wstring result=L"\"";size_t slashes=0;
    for(wchar_t c:value) {
        if(c==L'\\'){slashes++;continue;}
        if(c==L'\"')result.append(slashes*2+1,L'\\');else result.append(slashes,L'\\');
        slashes=0;result+=c;
    }
    result.append(slashes*2,L'\\');return result+L"\"";
}
static void replace(std::wstring& value,const std::wstring& key,const std::wstring& replacement) {
    size_t at=0;while((at=value.find(key,at))!=std::wstring::npos){value.replace(at,key.size(),replacement);at+=replacement.size();}
}
static bool exists(const std::wstring& path){return GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES;}
static int fourKRate(const std::wstring& option){return option==L"--4k30"?30:option==L"--4k60"?60:0;}
static void fail(const std::wstring& message){MessageBoxW(nullptr,message.c_str(),L"Super Melee 64",MB_OK|MB_ICONERROR);}
static std::wstring folder(REFKNOWNFOLDERID id) {
    PWSTR path=nullptr;std::wstring value;
    if(SUCCEEDED(SHGetKnownFolderPath(id,0,nullptr,&path))){value=path;CoTaskMemFree(path);}return value;
}
static std::wstring continuation(const std::wstring& support) {
    std::wstring fallback=support+L"/Continue",latest=support+L"/Playthroughs/latest.txt";
    HANDLE file=CreateFileW(latest.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(file==INVALID_HANDLE_VALUE)return fallback;
    char bytes[32768];DWORD size=0;bool read=ReadFile(file,bytes,sizeof(bytes),&size,nullptr);CloseHandle(file);
    if(!read||!size||size==sizeof(bytes))return fallback;
    while(size&&(bytes[size-1]=='\n'||bytes[size-1]=='\r'))size--;
    int needed=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes,size,nullptr,0);
    if(!needed)return fallback;
    std::wstring path(needed,L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes,size,path.data(),needed);
    // A damaged latest.txt must never redirect game saves outside this profile.
    std::wstring prefix=support+L"/Playthroughs/";
    if(path.find(prefix)!=0||path.find(L"..")!=std::wstring::npos||!exists(path))return fallback;
    return path;
}
static std::wstring newProfile(const std::wstring& support) {
    SYSTEMTIME now{};GetLocalTime(&now);wchar_t stamp[80];
    swprintf(stamp,80,L"/%04u-%02u-%02u_%02u-%02u-%02u-%lu",now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond,GetCurrentProcessId());
    return support+L"/Playthroughs"+stamp;
}
static LRESULT CALLBACK displaySettingsProc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    auto config=reinterpret_cast<const std::wstring*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_CREATE) {
        config=static_cast<const std::wstring*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(config));
        auto control=[&](const wchar_t* kind,const wchar_t* text,DWORD style,int x,int y,int w,int h,int id) {
            HWND child=CreateWindowExW(0,kind,text,WS_CHILD|WS_VISIBLE|style,x,y,w,h,window,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
            SendMessageW(child,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);return child;
        };
        control(L"STATIC",L"Display settings apply the next time you launch the game.",0,20,16,470,20,0);
        control(L"STATIC",L"Frame rate",0,20,58,130,22,0);
        HWND fps=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP,160,54,330,180,10);
        for(const wchar_t* item:{L"60 FPS",L"120 FPS",L"30 FPS",L"Classic renderer (30 FPS)"})SendMessageW(fps,CB_ADDSTRING,0,(LPARAM)item);
        wchar_t engine[32];GetPrivateProfileStringW(L"Environment",L"SMB_RENDER_ENGINE",L"classic",engine,32,config->c_str());
        int rate=GetPrivateProfileIntW(L"Environment",L"SMB_PRESENT_FPS",60,config->c_str());
        SendMessageW(fps,CB_SETCURSEL,std::wstring(engine)==L"smooth"?(rate==120?1:rate==30?2:0):3,0);
        control(L"STATIC",L"Render quality",0,20,100,130,22,0);
        HWND quality=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP,160,96,330,180,11);
        for(const wchar_t* item:{L"720p (recommended)",L"480p (extra performance)",L"1080p",L"1440p",L"2160p / 4K height",L"Native display resolution"})SendMessageW(quality,CB_ADDSTRING,0,(LPARAM)item);
        int height=GetPrivateProfileIntW(L"Environment",L"SMB_RENDER_HEIGHT",720,config->c_str());
        SendMessageW(quality,CB_SETCURSEL,height==480?1:height==1080?2:height==1440?3:height==2160?4:height==0?5:0,0);
        HWND full=control(L"BUTTON",L"Fullscreen",BS_AUTOCHECKBOX|WS_TABSTOP,160,138,200,24,12);
        SendMessageW(full,BM_SETCHECK,GetPrivateProfileIntW(L"Environment",L"SMB_FULLSCREEN",0,config->c_str())?BST_CHECKED:BST_UNCHECKED,0);
        HWND menuQuit=control(L"BUTTON",L"Menu QUIT button and hold B (3 seconds) to exit",BS_AUTOCHECKBOX|WS_TABSTOP,20,174,470,24,13);
        SendMessageW(menuQuit,BM_SETCHECK,GetPrivateProfileIntW(L"Environment",L"SMB_MENU_QUIT",1,config->c_str())?BST_CHECKED:BST_UNCHECKED,0);
        control(L"STATIC",L"Native 4K options: 30 FPS for extra headroom or a 60 FPS target. Results vary with the scene. Smooth and Classic keep separate saves.",0,20,212,470,48,0);
        control(L"BUTTON",L"Save",BS_DEFPUSHBUTTON|WS_TABSTOP,280,274,100,30,20);
        control(L"BUTTON",L"Cancel",WS_TABSTOP,390,274,100,30,21);
        return 0;
    }
    if(message==WM_COMMAND&&LOWORD(wp)==20&&config) {
        int fps=(int)SendDlgItemMessageW(window,10,CB_GETCURSEL,0,0),quality=(int)SendDlgItemMessageW(window,11,CB_GETCURSEL,0,0);
        const wchar_t* heights[]={L"720",L"480",L"1080",L"1440",L"2160",L"0"};
        if(fps<0||fps>3||quality<0||quality>5)return 0;
        bool ok=WritePrivateProfileStringW(L"Environment",L"SMB_RENDER_ENGINE",fps==3?L"classic":L"smooth",config->c_str())&&
            WritePrivateProfileStringW(L"Environment",L"SMB_PRESENT_FPS",fps==1?L"120":fps==2||fps==3?L"30":L"60",config->c_str())&&
            WritePrivateProfileStringW(L"Environment",L"SMB_RENDER_HEIGHT",heights[quality],config->c_str())&&
            WritePrivateProfileStringW(L"Environment",L"SMB_RENDER_MAX_HEIGHT",L"0",config->c_str())&&
            WritePrivateProfileStringW(L"Environment",L"SMB_FULLSCREEN",SendDlgItemMessageW(window,12,BM_GETCHECK,0,0)==BST_CHECKED?L"1":L"0",config->c_str())&&
            WritePrivateProfileStringW(L"Environment",L"SMB_MENU_QUIT",SendDlgItemMessageW(window,13,BM_GETCHECK,0,0)==BST_CHECKED?L"1":L"0",config->c_str());
        if(!ok){fail(L"Windows could not save the display settings.");return 0;}
        DestroyWindow(window);return 0;
    }
    if(message==WM_COMMAND&&LOWORD(wp)==21){DestroyWindow(window);return 0;}
    if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
    return DefWindowProcW(window,message,wp,lp);
}
static int displaySettings(const std::wstring& config) {
    WNDCLASSW klass{};klass.lpfnWndProc=displaySettingsProc;klass.hInstance=GetModuleHandleW(nullptr);
    klass.lpszClassName=L"SuperMelee64DisplaySettings";klass.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);klass.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    RegisterClassW(&klass);
    HWND window=CreateWindowExW(WS_EX_DLGMODALFRAME,klass.lpszClassName,L"Super Melee 64 - Display settings",WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,530,362,nullptr,nullptr,klass.hInstance,(void*)&config);
    if(!window)return 1;ShowWindow(window,SW_SHOW);MSG message;
    while(GetMessageW(&message,nullptr,0,0)>0){if(!IsDialogMessageW(window,&message)){TranslateMessage(&message);DispatchMessageW(&message);}}
    return 0;
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
    int count=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&count);
    bool check=false,settings=false,classic=false;int fourK=0;
    if(count==2&&std::wstring(argv[1])==L"--self-test") {
        bool ok=quote(L"a b")==L"\"a b\""&&quote(L"x\\")==L"\"x\\\\\""&&quote(L"x\"y")==L"\"x\\\"y\"";
        std::wstring tokens=L"${ROOT}/x";replace(tokens,L"${ROOT}",L"C:/Game");
        LocalFree(argv);return ok&&tokens==L"C:/Game/x"&&fourKRate(L"--4k30")==30&&fourKRate(L"--4k60")==60&&fourKRate(L"--classic")==0?0:3;
    }
    if(count==2&&std::wstring(argv[1])==L"--check")check=true;
    else if(count==2&&std::wstring(argv[1])==L"--settings")settings=true;
    else if(count==2&&std::wstring(argv[1])==L"--classic")classic=true;
    else if(count==2&&(fourK=fourKRate(argv[1]))){}
    else if(count>1){LocalFree(argv);fail(L"Unknown launcher option. Use the game menus to choose a character or multiplayer session.");return 2;}
    LocalFree(argv);
    std::vector<wchar_t> path(32768);DWORD length=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
    if(!length||length>=path.size()){fail(L"Cannot locate this launcher.");return 1;}
    std::wstring root(path.data(),length);root.resize(root.find_last_of(L"\\/"));
    const std::wstring config=root+L"/SuperMelee64.ini";
    if(settings)return displaySettings(config);
    wchar_t engine[32];GetPrivateProfileStringW(L"Environment",L"SMB_RENDER_ENGINE",L"classic",engine,32,config.c_str());
    bool smooth=fourK||(!classic&&std::wstring(engine)==L"smooth");
    std::wstring support=folder(FOLDERID_RoamingAppData);
    if(support.empty()){fail(L"Windows could not locate your save folder.");return 1;}
    support+=L"/Super Melee 64 Community";
    if(smooth)support+=L"/Smooth";
    std::wstring movies=folder(FOLDERID_Videos);if(movies.empty())movies=support+L"/Recordings";
    const std::wstring fresh=newProfile(support),continued=continuation(support);
    const std::wstring game=root+(smooth?L"/work/SuperMelee64-Windows/SuperMelee64Coop.exe":L"/work/SuperMelee64-Windows/SuperMelee64.exe");
    if(!exists(config)||!exists(game)){fail(L"The local game build is incomplete. Open Set up or repair Super Melee 64 from the Start menu, choose your original game files, then Install / Resume.");return 1;}
    std::vector<wchar_t> data(65536);
    DWORD size=GetPrivateProfileSectionW(L"Environment",data.data(),DWORD(data.size()),config.c_str());
    if(!size||size>=data.size()-2){fail(L"The launcher configuration is missing or too large. Run setup again.");return 1;}
    for(wchar_t* row=data.data();*row;row+=wcslen(row)+1) {
        std::wstring entry(row);size_t split=entry.find(L'=');if(split==std::wstring::npos)return 1;
        std::wstring key=entry.substr(0,split),value=entry.substr(split+1);
        if(key.find(L"SMB_")!=0&&key.find(L"SM64_MELEE_")!=0&&key.find(L"MELEE_")!=0&&key.find(L"MELEE3D_")!=0){fail(L"Unexpected launcher setting. Run setup again.");return 1;}
        replace(value,L"${ROOT}",root);replace(value,L"${SUPPORT}",support);replace(value,L"${MOVIES}",movies);
        replace(value,L"${NEW_PROFILE}",fresh);replace(value,L"${CONTINUE_PROFILE}",continued);
        if(value.find(L"${")!=std::wstring::npos||!SetEnvironmentVariableW(key.c_str(),value.c_str())){fail(L"Cannot configure the local game.");return 1;}
    }
    if(classic)SetEnvironmentVariableW(L"SMB_PRESENT_FPS",L"30");
    if(fourK){SetEnvironmentVariableW(L"SMB_PRESENT_FPS",fourK==30?L"30":L"60");SetEnvironmentVariableW(L"SMB_RENDER_HEIGHT",L"2160");SetEnvironmentVariableW(L"SMB_RENDER_MAX_HEIGHT",L"0");}
    SetEnvironmentVariableW(L"SMB_OFFLINE",smooth?L"1":nullptr);
    // Test automation belongs to explicit diagnostic launches, never Play.
    for(const wchar_t* key:{L"SMB_SMOKE",L"SMB_SMOKE_FRAMES",L"SMB_SELECT_AUTOSTART",L"SMB_SCENARIO",L"SMB_COOP_TEST",L"SMB_GPU_TIMING"})SetEnvironmentVariableW(key,nullptr);
    for(const wchar_t* key:{L"SM64_MELEE_LIBRARY",L"SM64_MELEE_DISC",L"SM64_MELEE_RESOURCES",L"SMB_SM64_ROM",L"SMB_SELECTION_ART"}) {
        DWORD needed=GetEnvironmentVariableW(key,nullptr,0);std::vector<wchar_t> value(needed?needed:1);
        if(!needed||!GetEnvironmentVariableW(key,value.data(),needed)||!exists(value.data())){fail(L"A prepared game file is missing. Run setup again with the original game files. Existing saves will be kept.");return 1;}
    }
    if(check)return 0;
    const std::wstring profile=support+L"/Unlocked";
    for(const std::wstring& dir:{support,profile,support+L"/Native",support+L"/Coop",support+L"/Cache",support+L"/Continue",support+L"/Playthroughs",fresh,support+L"/Recommended"}) {
        int status=SHCreateDirectoryExW(nullptr,dir.c_str(),nullptr);
        if(status!=ERROR_SUCCESS&&status!=ERROR_ALREADY_EXISTS&&status!=ERROR_FILE_EXISTS){fail(L"Cannot create your save folder. Check permissions for your Windows account.");return 1;}
    }
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
    HANDLE output=CreateFileW((support+L"/latest-host.log").c_str(),GENERIC_WRITE,FILE_SHARE_READ,&inherit,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    HANDLE input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&inherit,OPEN_EXISTING,0,nullptr);
    if(output==INVALID_HANDLE_VALUE||input==INVALID_HANDLE_VALUE){fail(L"Cannot open the game log in your save folder.");return 1;}
    std::wstring command=quote(game)+(GetPrivateProfileIntW(L"Environment",L"SMB_FULLSCREEN",0,config.c_str())?L" --fullscreen --savepath ":L" --windowed --savepath ")+quote(profile);
    if(smooth)command+=L" --backend 0 --skip-intro --skip-update-check --no-discord --disable-mods --playercount 16";
    STARTUPINFOW startup{};startup.cb=sizeof(startup);startup.dwFlags=STARTF_USESTDHANDLES;startup.hStdOutput=output;startup.hStdError=output;startup.hStdInput=input;PROCESS_INFORMATION process{};
    if(!CreateProcessW(game.c_str(),command.data(),nullptr,nullptr,TRUE,0,nullptr,root.c_str(),&startup,&process)) {
        fail(L"Windows could not start the game (error "+std::to_wstring(GetLastError())+L"). Open Set up or repair Super Melee 64 from the Start menu and choose Repair / Resume. Keep any missing-DLL message and the setup log if the problem continues.");return 1;
    }
    CloseHandle(output);CloseHandle(input);
    CloseHandle(process.hThread);
    if(!check && !GetEnvironmentVariableW(L"SMB_DISABLE_UPDATE_CHECK",nullptr,0)){
        std::wstring python=root+L"/work/update-runtime/python.exe";
        std::wstring args=quote(python)+L" -I "+quote(root+L"/outputs/sm64-melee-lab/release/community_update.py")+L" "+std::to_wstring(process.dwProcessId);
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION child{};
        if(CreateProcessW(python.c_str(),args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,root.c_str(),&si,&child)){
            CloseHandle(child.hThread);CloseHandle(child.hProcess);
        }
    }
    WaitForSingleObject(process.hProcess,INFINITE);
    DWORD result=1;GetExitCodeProcess(process.hProcess,&result);CloseHandle(process.hProcess);return int(result);
}
