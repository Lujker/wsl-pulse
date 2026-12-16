#pragma once
#include "metrics.hpp"
#include <shlobj.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.UI.Notifications.h>
#include <propkey.h>
#include <propsys.h>
#pragma comment(lib,"windowsapp.lib")

namespace pulse::messages {
inline constexpr wchar_t appId[]=L"WSLPulse.Desktop.Monitor";
enum class Delivery { Sent, Muted, Fallback };

// Only the installed application may use its Start menu notification identity.
inline bool registered() noexcept {
    try {
        PWSTR folder{};
        if(FAILED(SHGetKnownFolderPath(FOLDERID_Programs,0,nullptr,&folder)))return false;
        std::wstring path(folder);CoTaskMemFree(folder);
        path+=L"\\WSL Pulse.lnk";
        auto link=winrt::create_instance<IShellLinkW>(CLSID_ShellLink);
        auto file=link.as<IPersistFile>();
        wchar_t self[MAX_PATH]{},target[MAX_PATH]{};
        auto n=GetModuleFileNameW(nullptr,self,MAX_PATH);
        if(!n||n>=MAX_PATH||FAILED(file->Load(path.c_str(),STGM_READ))||
           FAILED(link->GetPath(target,MAX_PATH,nullptr,SLGP_RAWPATH))||_wcsicmp(self,target))return false;
        auto props=link.as<IPropertyStore>();
        PROPVARIANT value{};
        if(FAILED(props->GetValue(PKEY_AppUserModel_ID,&value)))return false;
        bool match=value.vt==VT_LPWSTR&&value.pwszVal&&!wcscmp(value.pwszVal,appId);
        PropVariantClear(&value);
        return match;
    } catch(...) {return false;}
}
inline winrt::Windows::Data::Xml::Dom::XmlDocument payload(const std::wstring& title,const std::wstring& body,bool silent){
    winrt::Windows::Data::Xml::Dom::XmlDocument xml;
    xml.LoadXml(silent?
        LR"(<toast><visual><binding template="ToastGeneric"><text/><text/></binding></visual><audio silent="true"/></toast>)":
        LR"(<toast><visual><binding template="ToastGeneric"><text/><text/></binding></visual></toast>)");
    auto lines=xml.GetElementsByTagName(L"text");
    lines.Item(0).InnerText(title);
    lines.Item(1).InnerText(body);
    return xml;
}
inline Delivery show(const std::wstring& title,const std::wstring& body,bool silent) noexcept {
    try {
        using namespace winrt::Windows::UI::Notifications;
        if(!registered())return Delivery::Fallback;
        auto notifier=ToastNotificationManager::CreateToastNotifier(appId);
        if(notifier.Setting()!=NotificationSetting::Enabled)return Delivery::Muted;
        ToastNotification toast(payload(title,body,silent));
        notifier.Show(toast);
        return Delivery::Sent;
    } catch(...) {return Delivery::Fallback;}
}
}
