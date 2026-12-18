#pragma once
#include <oleauto.h>
#include <string>
#include <string_view>
#include <vector>
#include <cstring>
#include <cwchar>
#pragma comment(lib,"oleaut32.lib")

namespace module_text
{
    // Delphi WideString slots owned by the game. The identity, flags and
    // dependency strings are deliberately outside this set.
    struct Labels { BSTR section, summary, description, author; };
    static_assert(sizeof(Labels)==16,"x86 required");
    inline std::wstring modsPath;
    inline XenoHostLogFn logger=nullptr;

    inline bool ReadInfo(std::wstring_view token,std::string& data)
    {
        if (modsPath.empty() || token.empty() || token.size()>1024) return false;
        std::wstring path=modsPath;
        while (!token.empty())
        {
            size_t end=token.find_first_of(L"\\/");
            auto part=token.substr(0,end);
            if (part.empty() || part==L"." || part.back()=='.' || part.back()==' ' ||
                part.find_first_of(L":*?<>\"|")!=part.npos) return false;
            path+=L'\\';path+=part;
            DWORD flags=GetFileAttributesW(path.c_str());
            if (flags==INVALID_FILE_ATTRIBUTES || (flags&FILE_ATTRIBUTE_REPARSE_POINT) ||
                !(flags&FILE_ATTRIBUTE_DIRECTORY)) return false;
            if (end==token.npos) break;
            token.remove_prefix(end+1);
        }
        path+=L"\\ModuleInfo.txt";
        struct File {
            HANDLE h;
            ~File() { if (h!=INVALID_HANDLE_VALUE) CloseHandle(h); }
        } file{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
            nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        BY_HANDLE_FILE_INFORMATION info{};
        if (file.h==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file.h,&info) ||
            info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY) ||
            info.nFileSizeHigh || !info.nFileSizeLow || info.nFileSizeLow>1024*1024) return false;
        data.resize(info.nFileSizeLow);
        DWORD n=0;
        return ReadFile(file.h,data.data(),info.nFileSizeLow,&n,nullptr) && n==info.nFileSizeLow;
    }
    inline std::wstring Decode(std::string_view text,UINT cp)
    {
        if (text.empty()) return {};
        std::wstring value(text.size(),0);
        const int n=MultiByteToWideChar(cp,0,text.data(),int(text.size()),value.data(),int(value.size()));
        value.resize(n);
        return value;
    }
    inline std::string_view Trim(std::string_view text)
    {
        auto i=text.find_first_not_of(" \t\r");
        if (i==text.npos) return {};
        return text.substr(i,text.find_last_not_of(" \t\r")-i+1);
    }
    inline bool Broken(BSTR s) { return s && std::wcschr(s,L'\ufffd')!=nullptr; }

    // Respect whichever language the manager picked. Only replace an exact
    // match for the UTF-8 decoder's damaged result, and never guess between
    // different localized values that collapse to the same replacement chars.
    inline bool Repair(BSTR& slot,const char* field,std::string_view raw)
    {
        if (!Broken(slot)) return false;
        struct Variant { std::string key,bytes; };
        std::vector<Variant> variants;
        size_t prefix=std::strlen(field);
        while (!raw.empty())
        {
            size_t end=raw.find_first_of("\r\n");
            auto line=Trim(raw.substr(0,end));
            if (end==raw.npos) raw={}; else raw.remove_prefix(end+1);
            auto eq=line.find('=');
            if (eq==line.npos) continue;
            auto key=Trim(line.substr(0,eq));
            if (key.size()<prefix || key.size()>prefix+12 || _strnicmp(key.data(),field,prefix)) continue;
            if (key.substr(prefix).find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")!=key.npos) continue;
            auto value=Trim(line.substr(eq+1));
            std::string k(key);
            size_t i=0;
            while (i<variants.size() && _stricmp(k.c_str(),variants[i].key.c_str())) ++i;
            if (i==variants.size())
            {
                if (i>=32) return false;
                variants.push_back({k,{}});
            }
            else variants[i].bytes+="\r\n";
            variants[i].bytes+=value;
        }
        std::wstring recovered;
        for (auto& candidate:variants)
        {
            if (Decode(candidate.bytes,CP_UTF8)!=slot) continue;
            auto value=Decode(candidate.bytes,1251);
            if (value.empty() || value.find(L'\ufffd')!=value.npos ||
                value.find_first_of(L"АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдеёжзийклмнопрстуфхцчшщъыьэюя")==value.npos)
                continue;
            if (!recovered.empty() && value!=recovered) return false;
            recovered=std::move(value);
        }
        if (recovered.empty()) return false;
        return SysReAllocStringLen(&slot,recovered.data(),UINT(recovered.size()))!=FALSE;
    }
    inline unsigned Correct(Labels& item,const std::string& bytes)
    {
        if (bytes.empty() || bytes.find('\0')!=bytes.npos || bytes.compare(0,2,"\xff\xfe")==0 ||
            bytes.compare(0,2,"\xfe\xff")==0 || bytes.compare(0,3,"\xef\xbb\xbf")==0 ||
            MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),nullptr,0)) return 0;
        unsigned count=Repair(item.section,"Section",bytes);
        count+=Repair(item.summary,"SmallDescription",bytes);
        count+=Repair(item.description,"FullDescription",bytes);
        count+=Repair(item.author,"Author",bytes);
        return count;
    }
    inline void Restore(DWORD list,DWORD itemClass)
    {
        if (!list || !itemClass || modsPath.empty()) return;
        int total=*reinterpret_cast<int*>(list+8);
        auto records=*reinterpret_cast<DWORD**>(list+4);
        if (!records || total<=0 || total>16384) return;
        unsigned files=0,fields=0,sections=0,unresolved=0;
        for (int i=0;i<total;++i)
        {
            DWORD obj=records[i];
            if (!obj || *reinterpret_cast<DWORD*>(obj)!=itemClass || *reinterpret_cast<BYTE*>(obj+0x41)) continue;
            auto& labels=*reinterpret_cast<Labels*>(obj+0x14);
            if (!Broken(labels.section) && !Broken(labels.summary) &&
                !Broken(labels.description) && !Broken(labels.author)) continue;
            BSTR token=*reinterpret_cast<BSTR*>(obj+4);
            std::string data;
            const bool wasBroken=Broken(labels.section);
            if (token && ReadInfo(token,data))
            {
                unsigned changes=Correct(labels,data);
                if (changes) { ++files;fields+=changes; }
                if (wasBroken && !Broken(labels.section)) ++sections;
            }
            if (Broken(labels.section) || Broken(labels.summary) ||
                Broken(labels.description) || Broken(labels.author)) ++unresolved;
        }
        if (logger)
        {
            wchar_t message[180];
            swprintf_s(message,L"module_info cp1251_files=%u sections=%u fields=%u unresolved=%u",
                files,sections,fields,unresolved);
            logger(L"XenoModTabs",message);
        }
    }
}
