#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "xeno_plugin_api.h"
#include <cstring>
#include "module_text.h"

extern "C" BOOL WINAPI XenoPlugin_Query(XenoPluginInfoV1* info) {
    if (!info || info->size < XENO_PLUGIN_INFO_V1_BASE_SIZE) return FALSE;
    info->requiredHostApi = XENO_NATIVE_HOST_API_V1;
    lstrcpynW(info->id, L"XenoModTabs", 64);
    lstrcpynW(info->version, L"1.1.0", 32);
    lstrcpynW(info->description, L"Прокручиваемый список категорий в окне «Модификации».", 160);
    if (info->size >= sizeof(XenoPluginInfoV1)) info->exclusiveCapabilities = 0;
    return TRUE;
}

extern "C" DWORD WINAPI XenoPlugin_Initialize(const XenoPluginHostV1* host) {
    if (!host || host->size < XENO_PLUGIN_HOST_V1_BASE_SIZE || host->apiVersion < XENO_NATIVE_HOST_API_V1) return 1;
    if (host->gameRoot && *host->gameRoot)
        module_text::modsPath=std::wstring(host->gameRoot)+L"\\Mods";
    module_text::logger=host->log;
    if (host->log) host->log(L"XenoModTabs", L"version=1.1.0 waiting for the category renderer");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(instance);
    return TRUE;
}

#include "mod_tabs_api.h"

namespace {
using namespace modtabs;
struct Profile
{
    DWORD main,manager,lookup,find,panel,makePanel,button,makeButton,click,rank,modClass;
};
constexpr Profile builds[]={
    {0x52e92c,0x529344,0x52a382,0x4c5a08,0x4be3e0,0x4be528,0x4ac720,0x4ac898,0x52b558,0x52ab32,0x527124},
    {0x51efbc,0x5199d4,0x51aa12,0x4b6098,0x4aea70,0x4aebb8,0x49cdb0,0x49cf28,0x51bbe8,0x51b1c2,0x5177b4}
};
Profile game{};
DWORD findChild=0, listGet=0x416368;
template<class T> T at(DWORD p,int offset=0) { return *reinterpret_cast<T*>(p+offset); }

DWORD CreateChild(DWORD classRef,DWORD ctor,DWORD parent)
{
    DWORD child;
    __asm {
        mov eax,classRef
        mov eax,[eax]
        mov dl,1
        mov ecx,parent
        call ctor
        mov child,eax
    }
    return child;
}
void Hide(DWORD panel)
{
    __asm {
        mov eax,panel
        xor edx,edx
        mov ecx,[eax]
        call dword ptr [ecx+28h]
    }
}

// Called on the game thread while it enumerates the group buttons,
// before it creates the Section index. No file or global codepage changes.
DWORD CatalogList()
{
    if (!game.modClass) return 0;
    // Both profiles load the manager's TList through the same global slot.
    const DWORD call=game.lookup+0x22a;
    if (at<BYTE>(call)!=0xa1 || at<DWORD>(call,1)!=0x813edc ||
        at<DWORD>(call,5)!=0x408b008b || at<BYTE>(call,9)!=8 ||
        at<DWORD>(game.modClass,-0x4c)!=game.modClass || at<DWORD>(game.modClass,-0x28)!=0x48) return 0;
    const DWORD catalogSlot=at<DWORD>(0x813edc);
    if (!catalogSlot) return 0;
    return at<DWORD>(catalogSlot);
}
void RestoreTextImpl()
{
    const DWORD catalog=CatalogList();
    if (!catalog) return;
    try { module_text::Restore(catalog,game.modClass); }
    catch (...) { if (module_text::logger) module_text::logger(L"XenoModTabs",L"module_info=skipped"); }
}
void RestoreText()
{
    __try { RestoreTextImpl(); }
    __except(EXCEPTION_EXECUTE_HANDLER) {
        if (module_text::logger) module_text::logger(L"XenoModTabs",L"module_info=unavailable");
    }
}

// The stock builder looks up ButGroup0, ButGroup1, ... until the first
// miss, then sizes all of its parallel arrays from that count. Give it
// real, form-owned controls before it allocates any group content.
// Keep them under a hidden panel: the renderer supplies their faces.
DWORD __stdcall Extra(DWORD form,const wchar_t* name)
{
    __try
    {
        if (!form || at<DWORD>(form)!=game.manager || !name || wcsncmp(name,L"ButGroup",8)) return 0;
        int i=at<int>(form,0xd4);
        if (i<11 || i>=capacity || _wtoi(name+8)!=i) return 0;
        if (i==11) RestoreText();
        DWORD buttons=at<DWORD>(form,0xd8);
        DWORD first=at<DWORD>(buttons), prev=at<DWORD>(buttons,(i-1)*4);
        if (!first || !prev || at<DWORD>(first)!=at<DWORD>(game.button)) return 0;
        DWORD owner=at<DWORD>(first,0x14), parent=at<DWORD>(prev,0x14);
        if (!owner || !parent) return 0;
        if (parent==owner)
        {
            parent=CreateChild(game.panel,game.makePanel,owner);
            if (!parent) return 0;
            Hide(parent);
        }
        DWORD button=CreateChild(game.button,game.makeButton,parent);
        if (!button) return 0;
        BSTR key=SysAllocString(name);
        if (!key) return 0;
        *reinterpret_cast<BSTR*>(button+0x78)=key;
        return button;
    }
    __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
__declspec(naked) void Lookup()
{
    __asm {
        push edx
        push eax
        call dword ptr [findChild]
        test eax,eax
        jz missing
        add esp,8
        ret
    missing:
        call Extra
        ret
    }
}
// Preserve named singletons. The manager otherwise moves them into Misc
// before sorting. This call is solely the threshold check, not the sort.
__declspec(naked) void Rank()
{
    __asm {
        call dword ptr [listGet]
        cmp eax,1
        jne done
        inc eax
    done:
        ret
    }
}
// Keep the native button index attached to its label and counters. Only
// the renderer's snapshot is reordered, never the game's mod or group arrays.
int DisplayRank(const wchar_t* name)
{
    struct Group { int rank; const wchar_t* title; const wchar_t* alias; };
    static constexpr Group groups[]={
        {0,L"Экспансия",L"Expansion"},
        {1,L"Shu's Rangers",L"Shu’s Rangers"},
        {2,L"Эволюция",L"Evolution"},
        {3,L"Революция",L"Revolution"},
        {4,L"XenoMods",nullptr},
        {5,L"Твики",L"Tweaks"},
        // Keep their relative order from the game, ahead of Other Mods.
        {6,L"Планетарные бои",L"Planetary Battles"},
        {6,L"Солянка",L"Solyanka"},
        {7,L"Прочие моды",L"Other Mods"}
    };
    for (const auto& group:groups)
        if (CompareStringOrdinal(name,-1,group.title,-1,TRUE)==CSTR_EQUAL ||
            (group.alias && CompareStringOrdinal(name,-1,group.alias,-1,TRUE)==CSTR_EQUAL))
            return group.rank;
    return 8;
}
void OrderTabs(View& view)
{
    // Stable insertion without per-frame heap allocations. Only move
    // existing rows, so missing categories do not leave gaps.
    int ranks[capacity];
    for (int i=0;i<view.count;++i)
    {
        const int rank=DisplayRank(view.rows[i].name);
        int pos=i;
        while (pos && ranks[pos-1]>rank)
        {
            ranks[pos]=ranks[pos-1];
            --pos;
        }
        ranks[pos]=rank;
        if (i!=pos)
        {
            Row saved=view.rows[i];
            std::memmove(view.rows+pos+1,view.rows+pos,(i-pos)*sizeof(Row));
            view.rows[pos]=saved;
        }
    }
}
BOOL WINAPI Read(DWORD form,View* out)
{
    __try
    {
        if (!form || !out || at<DWORD>(form)!=game.manager) return FALSE;
        int count=at<int>(form,0xd4);
        if (count<1 || count>capacity) return FALSE;
        DWORD buttons=at<DWORD>(form,0xd8), panel=at<DWORD>(at<DWORD>(buttons),0x14);
        if (!panel || at<int>(panel,0x28)!=903 || at<int>(panel,0x2c)!=629) return FALSE;
        out->x=at<int>(panel,0x20); out->y=at<int>(panel,0x24);
        out->selected=at<int>(form,0xd0);out->count=0;
        bool active=false;
        for (int i=0;i<count;++i)
        {
            DWORD button=at<DWORD>(buttons,4*i);
            if (!button || !at<BYTE>(button,0x41)) continue;
            auto title=at<const wchar_t*>(button,0x7c);
            if (!title || !*title || at<DWORD>(button,0x130)!=game.click) continue;
            Row& row=out->rows[out->count++];
            row.index=i;row.enabled=at<int>(at<DWORD>(form,0xe4),4*i);
            row.problem=at<int>(at<DWORD>(form,0xe8),4*i)>0 ||
                at<int>(at<DWORD>(form,0xec),4*i)>0 || at<BYTE>(at<DWORD>(form,0xf0),i);
            lstrcpynW(row.name,title,128);
            if (i==out->selected) active=true;
        }
        if (active) OrderTabs(*out);
        return active;
    }
    __except(EXCEPTION_EXECUTE_HANDLER) { return FALSE; }
}
BOOL WINAPI Select(DWORD form,int index)
{
    __try
    {
        if (!form || at<DWORD>(form)!=game.manager || index<0 || index>=at<int>(form,0xd4) || index>=capacity) return FALSE;
        DWORD button=at<DWORD>(at<DWORD>(form,0xd8),4*index), handler=game.click;
        if (!button || !at<BYTE>(button,0x41) || at<DWORD>(button,0x130)!=handler ||
            at<DWORD>(button,0x134)!=form || !at<DWORD>(button,0x7c)) return FALSE;
        __asm {
            mov eax,form
            mov edx,button
            call handler
        }
        return at<int>(form,0xd0)==index;
    }
    __except(EXCEPTION_EXECUTE_HANDLER) { return FALSE; }
}
bool IsCall(DWORD site,DWORD target)
{
    return at<BYTE>(site)==0xe8 && site+5+at<DWORD>(site,1)==target;
}
}
extern "C" BOOL WINAPI XenoModTabs_ConnectV1(DWORD mainClass,modtabs::Binding* binding,DWORD bytes)
{
    if (!binding || bytes!=sizeof(*binding)) return FALSE;
    for (const auto& p:builds) if (p.main==mainClass)
    {
        if (!IsCall(p.lookup,p.find) || !IsCall(p.rank,listGet) ||
            at<DWORD>(p.lookup,7)!=p.button || at<DWORD>(p.rank,5)!=0x8b397f48 ||
            at<DWORD>(p.click)!=0xc4835653 || at<DWORD>(p.manager,0x30)!=p.lookup-0x33e ||
            at<DWORD>(p.button)!=p.button+0x4c || at<DWORD>(p.panel)!=p.panel+0x4c) return FALSE;
        game=p;findChild=p.find;
        *binding={p.manager,p.lookup,p.rank,reinterpret_cast<void*>(&Lookup),reinterpret_cast<void*>(&Rank),Read,Select};
        return TRUE;
    }
    return FALSE;
}

// Optional extension for XenoCore's order editor. Before the first visit to
// Modifications, take a read-only snapshot of the installed sections. After
// that visit the renderer already has the exact names and counts from Read.
namespace {
bool BuildPreview(modtabs::View& out,DWORD list)
{
    if (!list) return false;
    int total=at<int>(list,8);
    DWORD records=at<DWORD>(list,4);
    if (!records || total<1 || total>16384) return false;
    int sizes[capacity]{};
    for (int i=0;i<total;++i)
    {
        DWORD obj=at<DWORD>(records,4*i);
        if (!obj || at<DWORD>(obj)!=game.modClass) continue;
        BSTR section=at<BSTR>(obj,0x14);
        std::wstring title=section?section:L"";
        if (at<BYTE>(obj,0x41)) title=L"Не найдено";
        else if (module_text::Broken(section))
        {
            BSTR token=at<BSTR>(obj,4);
            std::string data;
            if (token && module_text::ReadInfo(token,data))
            {
                struct Copy { BSTR text; ~Copy(){SysFreeString(text);} } copy{SysAllocString(section)};
                if (module_text::Repair(copy.text,"Section",data)) title=copy.text;
            }
        }
        if (title.empty()) title=L"Разное";
        int j=0;
        while (j<out.count && title!=out.rows[j].name) ++j;
        if (j==capacity) continue;
        if (j==out.count)
        {
            Row& row=out.rows[out.count++];
            row={};
            row.index=j;
            lstrcpynW(row.name,title.c_str(),128);
        }
        ++sizes[j];
        if (at<BYTE>(obj,0x47)) ++out.rows[j].enabled;
    }
    // Match the stock size order as an estimate for unpinned groups.
    for (int i=1;i<out.count;++i)
    {
        Row row=out.rows[i];
        int j=i;
        while (j && sizes[out.rows[j-1].index]<sizes[row.index]) { out.rows[j]=out.rows[j-1]; --j; }
        out.rows[j]=row;
    }
    return out.count>0;
}
bool TryPreview(modtabs::View& out)
{
    try { return BuildPreview(out,CatalogList()); } catch (...) { return false; }
}
}
extern "C" BOOL WINAPI XenoModTabs_PreviewV1(modtabs::View* out,DWORD bytes)
{
    if (!out || bytes!=sizeof(*out) || out->count<0 || out->count>modtabs::capacity) return FALSE;
    __try
    {
        if (!out->count && !TryPreview(*out)) return FALSE;
        OrderTabs(*out);
        return TRUE;
    }
    __except(EXCEPTION_EXECUTE_HANDLER) { return FALSE; }
}
