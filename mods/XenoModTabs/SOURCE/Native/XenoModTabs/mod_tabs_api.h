#pragma once
// Private x86 bridge. XenoCore owns rendering/input, the mod supplies the
// game's existing group selection and data. No INI or ModCFG writes.
namespace modtabs
{
    constexpr int capacity=64;
    struct Row { int index,enabled; BOOL problem; wchar_t name[128]; };
    struct View { int x,y,selected,count; Row rows[capacity]; };
    struct Binding
    {
        DWORD formClass,lookupSite,rankSite;
        void* lookup;
        void* rank;
        BOOL (WINAPI *read)(DWORD form,View* out);
        BOOL (WINAPI *select)(DWORD form,int index);
    };
    using Connect=BOOL (WINAPI*)(DWORD mainClass,Binding* binding,DWORD bytes);
}
