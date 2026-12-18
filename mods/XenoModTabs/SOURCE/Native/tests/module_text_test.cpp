#include <cassert>
#include <cstdio>
#include "../XenoModTabs/xeno_plugin_api.h"
#include "../XenoModTabs/module_text.h"
using namespace module_text;
int main()
{
    const char* legacy="Section=\xd2\xe2\xe8\xea\xe8\r\nSectionEng=Tweaks\r\n"
        "SmallDescription=\xcd\xe5\xe1\xee\r\nFullDescription=\xc0\r\nFullDescription=\xc1\r\n";
    auto damaged=[](const char* text){return SysAllocString(Decode(text,CP_UTF8).c_str());};
    Labels item{damaged("\xd2\xe2\xe8\xea\xe8"),damaged("\xcd\xe5\xe1\xee"),damaged("\xc0\r\n\xc1"),nullptr};
    assert(Correct(item,legacy)==3);
    assert(!wcscmp(item.section,L"Твики") && !wcscmp(item.summary,L"Небо") && !wcscmp(item.description,L"А\r\nБ"));
    assert(Correct(item,legacy)==0);
    SysFreeString(item.section);SysFreeString(item.summary);SysFreeString(item.description);
    item={SysAllocString(L"Tweaks"),nullptr,nullptr,nullptr};
    assert(!Correct(item,legacy) && !wcscmp(item.section,L"Tweaks"));
    SysFreeString(item.section);
    item={damaged("\xe0"),nullptr,nullptr,nullptr};
    for (auto text:{"Section=\xe0\nSectionRus=\xe1","Section=\xd0\x90","Section=\xef\xbf\xbd",
                    "\xef\xbb\xbfSection=\xe0","\xff\xfeSection=\xe0","\xfe\xffSection=\xe0","Section=\xe0\xe1"})
        assert(!Correct(item,text) && Broken(item.section));
    assert(Correct(item,"Section=Other\nSectionRus=\xe0")==1 && !wcscmp(item.section,L"а"));
    SysFreeString(item.section);
    modsPath=L".";
    std::string bytes;
    assert(!ReadInfo(L"..\\Other",bytes) && !ReadInfo(L"C:\\Other",bytes) && !ReadInfo(L"\\Other",bytes));
    puts("PASS CP1251, no BOM UTF-8, BOM, localized fields, duplicate lines, ambiguity, unchanged text and paths");
}
