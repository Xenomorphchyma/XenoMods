#include <cassert>
#include <cstdio>
#include "../XenoModTabs/XenoModTabs.cpp"
// Simulated form and register callbacks. No game modules or plugin DLL loaded.
namespace {
DWORD form[100]{}, buttons[64]{}, rootPanel[160]{},hidden[160]{},buttonTable[32]{},panelTable[32]{};
DWORD controls[64][160]{},counts[64]{}, problems[64]{},errors[64]{};
BYTE issues[64]{};
DWORD original[2]{},hiddenArg=0;
int nextButton=11;
DWORD __stdcall spawn(DWORD owner)
{
    auto b=controls[nextButton++];
    b[0]=(DWORD)buttonTable;b[5]=owner;
    return (DWORD)b;
}
__declspec(naked) void fakeCreate()
{
    __asm {
        push ecx
        call spawn
        ret
    }
}
__declspec(naked) void fakeHide()
{
    __asm {
        mov hiddenArg,eax
        ret
    }
}
__declspec(naked) void makePanel()
{
    __asm {
        lea eax,hidden
        ret
    }
}
__declspec(naked) void find()
{
    __asm {
        mov eax,original
        ret
    }
}
__declspec(naked) void switchTo()
{
    __asm {
        mov ecx,[edx+8]
        mov [eax+0d0h],ecx
        ret
    }
}
DWORD get(const wchar_t* key)
{
    DWORD result;
    __asm {
        lea eax,form
        mov edx,key
        call Lookup
        mov result,eax
    }
    return result;
}
void build()
{
    game.manager=123;
    DWORD classPtr=DWORD(buttonTable), panelPtr=DWORD(panelTable);
    game.button=DWORD(&classPtr); game.panel=DWORD(&panelPtr);
    game.makeButton=DWORD(fakeCreate); game.makePanel=DWORD(makePanel);
    game.click=DWORD(switchTo);
    findChild=DWORD(find);
    panelTable[10]=DWORD(fakeHide);
    hidden[0]=panelPtr;
    form[0]=game.manager;form[0xd8/4]=DWORD(buttons);
    form[0xe4/4]=DWORD(counts);form[0xe8/4]=DWORD(problems);
    form[0xec/4]=DWORD(errors);form[0xf0/4]=DWORD(issues);
    rootPanel[8]=828;rootPanel[9]=405;rootPanel[10]=903;rootPanel[11]=629;
    for(int i=0;i<=64;++i)
    {
        wchar_t key[40];
        swprintf_s(key,L"ButGroup%d",i);
        form[0xd4/4]=i;
        original[0]=i<11?DWORD(controls[i]):0;
        DWORD b=get(key);
        if(i==64){assert(!b);break;}
        assert(b==DWORD(controls[i]));buttons[i]=b;
        if(i<11){controls[i][0]=classPtr;controls[i][5]=DWORD(rootPanel);}
        else {
            assert(hiddenArg==DWORD(hidden) && controls[i][5]==DWORD(hidden));
            auto name=at<BSTR>(b,0x78);assert(name && !wcscmp(name,key));SysFreeString(name);
        }
        controls[i][2]=i;controls[i][0x130/4]=game.click;controls[i][0x134/4]=DWORD(form);
        controls[i][0x7c/4]=DWORD(L"Example");
        ((BYTE*)b)[0x41]=i<20;
    }
    counts[19]=7;issues[16]=1;
    modtabs::View snapshot{};
    assert(Read(DWORD(form),&snapshot) && snapshot.count==20 && snapshot.x==828);
    assert(snapshot.rows[19].enabled==7 && snapshot.rows[16].problem && !snapshot.rows[19].problem);
    for(int i=0;i<20;++i)assert(Select(DWORD(form),i));
    assert(!Select(DWORD(form),20) && !Select(DWORD(form),-1));
    assert(Read(DWORD(form),&snapshot) && snapshot.selected==19);
    // The active native group and click targets must follow their names,
    // even when a mod pack moves XenoMods from the last native button.
    controls[0][0x7c/4]=DWORD(L"Твики");
    controls[2][0x7c/4]=DWORD(L"Солянка");
    controls[4][0x7c/4]=DWORD(L"Custom Group B");
    controls[5][0x7c/4]=DWORD(L"Экспансия");
    controls[6][0x7c/4]=DWORD(L"Эволюция");
    controls[7][0x7c/4]=DWORD(L"Shu's Rangers");
    controls[14][0x7c/4]=DWORD(L"Планетарные бои");
    controls[9][0x7c/4]=DWORD(L"Custom Group A");
    controls[10][0x7c/4]=DWORD(L"Прочие моды");
    controls[16][0x7c/4]=DWORD(L"Революция");
    controls[19][0x7c/4]=DWORD(L"XenoMods");
    assert(Read(DWORD(form),&snapshot) && snapshot.count==20 && snapshot.selected==19);
    int order[]={5,7,6,16,19,0,2,14,10,1,3,4,8,9,11,12,13,15,17,18};
    for (int i=0;i<20;++i) {
        auto row=snapshot.rows[i];
        assert(row.index==order[i] && row.problem==(order[i]==16));
        assert(row.enabled==(order[i]==19?7:0));
        assert(Select(DWORD(form),row.index) && form[0xd0/4]==DWORD(order[i]));
    }
    controls[2][0x7c/4]=DWORD(L"Solyanka");
    controls[5][0x7c/4]=DWORD(L"Expansion");
    controls[6][0x7c/4]=DWORD(L"Evolution");
    controls[14][0x7c/4]=DWORD(L"Planetary Battles");
    controls[16][0x7c/4]=DWORD(L"Revolution");
    controls[0][0x7c/4]=DWORD(L"Tweaks");
    controls[10][0x7c/4]=DWORD(L"Other Mods");
    counts[19]=0;counts[0]=50;
    assert(Read(DWORD(form),&snapshot));
    for (int i=0;i<20;++i) assert(snapshot.rows[i].index==order[i]);
    assert(snapshot.rows[4].enabled==0 && snapshot.rows[5].enabled==50);
    form[0]=0;assert(!Read(DWORD(form),&snapshot) && !Select(DWORD(form),1));
}
}
int main(){build();puts("PASS simulated native enumeration, parent, visibility, labels, counters, callbacks, invalid form");}
