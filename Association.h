#pragma once
#include <shlobj.h>

// Explicit, per-user registration. Windows owns the user's default app choice.
inline int registerRPDF(){
    std::wstring path(32768,L'\0');
    DWORD len=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
    if(!len || len>=path.size()) return 1;
    path.resize(len);
    const auto exe=L"\""+path+L"\"";
    const auto command=exe+L" \"%1\"";
    auto put=[](const std::wstring& key, const wchar_t* name, const std::wstring& value){
        return RegSetKeyValueW(HKEY_CURRENT_USER,key.c_str(),name,REG_SZ,
            value.c_str(),DWORD((value.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
    };
    const std::wstring prog=LR"(Software\Classes\RPDF.Document)";
    const std::wstring app=LR"(Software\Classes\Applications\RPDF.exe)";
    const std::wstring cap=LR"(Software\RyabovDevelopment\RPDF\Capabilities)";
    bool ok=put(prog,nullptr,L"PDF — RPDF Viewer") &&
        put(prog+LR"(\DefaultIcon)",nullptr,exe+L",-102") &&
        put(prog+LR"(\shell\open\command)",nullptr,command) &&
        put(app,L"FriendlyAppName",L"RPDF Viewer") &&
        put(app+LR"(\DefaultIcon)",nullptr,exe+L",-102") &&
        put(app+LR"(\SupportedTypes)",L".pdf",L"") &&
        put(app+LR"(\shell\open\command)",nullptr,command) &&
        put(cap,L"ApplicationName",L"RPDF Viewer") &&
        put(cap,L"ApplicationDescription",L"Просмотр и печать PDF") &&
        put(cap,L"ApplicationIcon",exe+L",-101") &&
        put(cap+LR"(\FileAssociations)",L".pdf",L"RPDF.Document") &&
        put(LR"(Software\RegisteredApplications)",L"RPDF",cap) &&
        put(LR"(Software\Classes\.pdf\OpenWithProgids)",L"RPDF.Document",L"");
    if(!ok){
        MessageBoxW(nullptr,L"Ошибка регистрации RPDF Viewer для текущего пользователя.",L"RPDF Viewer",MB_ICONERROR);
        return 1;
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
    if(INT_PTR(ShellExecuteW(nullptr,L"open",L"ms-settings:defaultapps",nullptr,nullptr,SW_SHOW))<=32)
        MessageBoxW(nullptr,L"Выберите RPDF Viewer для .pdf в настройках приложений по умолчанию.",L"RPDF Viewer",MB_OK);
    return 0;
}
