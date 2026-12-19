// Compile this file as an x86 console program with the same /Iinclude as rangers.cpp.
#include "../src/rangers.cpp"
#include <cassert>
#include <cstdio>
#include <string>

using S = XenoSettingsV1;
static DWORD Call(S::Operation op,const wchar_t* section=nullptr,
                  const wchar_t* key=nullptr,int n=0) {
    S r;
    r.op=op;
    r.section=section;
    r.key=key;
    auto value=std::to_wstring(n);
    r.value=value.c_str();
    return XenoPlugin_SettingsV1(&r);
}

int main() {
    assert(XenoRangers_GetConfigInt(-1)==-1 && XenoRangers_GetConfigInt(xr::count)==-1);
    for(int bank=0; bank<2; ++bank) {
        assert(Call(S::Begin));
        assert(Call(S::Set,L"Balance",L"OriginalBalance",bank));
        assert(Call(S::Check) && Call(S::Publish));
        for (int i=0; i<xr::count; ++i) {
            const auto& s=xr::settings[i];
            const auto group=bank?s.classic:s.modern;
            const int initial=bank?s.classicValue:s.modernValue;
            assert(XenoRangers_GetConfigInt(i)==initial);
            S q;
            q.section=group; q.key=s.key;
            assert(XenoPlugin_SettingsV1(&q)==S::Live && q.minimum==s.lo && q.maximum==s.hi);
            for(int n:{s.lo-1,s.lo,s.hi,s.hi+1}) {
                assert(Call(S::Begin));
                DWORD result=Call(S::Set,group,s.key,n);
                if(n<s.lo || n>s.hi) {
                    assert(result==S::Restart && !Call(S::Check) && !Call(S::Publish));
                    continue;
                }
                assert(result==S::Live && Call(S::Check));
                assert(XenoRangers_GetConfigInt(i)==initial);
                assert(Call(S::Publish));
                int expected=n;
                if(i>=14 && i<=22 && !(i%2) && n<XenoRangers_GetConfigInt(i-1))
                    expected=XenoRangers_GetConfigInt(i-1);
                assert(XenoRangers_GetConfigInt(i)==expected);
                assert(Call(S::Rollback) && XenoRangers_GetConfigInt(i)==initial);
            }
        }
    }
    printf("PASS %d parameters in each profile, bounds, publication and rollback\n",xr::count);
}