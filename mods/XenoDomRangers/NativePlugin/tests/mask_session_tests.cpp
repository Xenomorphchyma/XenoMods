// Isolated native state. No game process, injection or installed hooks.
#include "xeno_dom_rangers.cpp"
#include <cassert>
#include <cstdio>

int main()
{
    g_gameModule = GetModuleHandleW(nullptr);
    g_gameImageSize = 0x1000;
    g_ready = 1;
    alignas(8) unsigned char ships[10][4096]{};
    auto address = [&](int i) { return reinterpret_cast<DWORD>(ships[i]); };
    auto init = [&](int i) {
        std::memset(ships[i], 0, sizeof(ships[i]));
        std::memcpy(ships[i], &g_gameModule, sizeof(void*));
        ships[i][kShipTypeOffset] = 4;
    };
    auto apply = [&](int i, int id) {
        assert(XenoDomRangers_SetNpcChameleon(address(i), id, 1, 4, 2, 0) == 1);
    };
    for (int i=0; i<10; ++i) init(i);
    assert(XenoDomRangers_WorldTick(42,50,300) == 1);
    for (int i=0; i<7; ++i) apply(i,100+i);
    for (int i=0; i<7; ++i) assert(ships[i][kChameleonOffset] == 1);
    assert(XenoDomRangers_WorldTick(42,50,301) == 1);
    assert(XenoDomRangers_WorldTick(42,50,250) == 2);
    assert(!FindSession(ships[0]));

    // An older script omitted the death notification. The address is now
    // occupied by a different ranger when the slot is finally evicted.
    for (int i=0; i<10; ++i) init(i);
    apply(0,100);
    init(0);
    ships[0][kChameleonOffset] = 1;
    ships[0][kChameleonSeriesOffset] = 2;
    ships[0][kChameleonLogicOffset+2] = 2;
    unsigned char saved[sizeof(ships[0])];
    std::memcpy(saved, ships[0], sizeof(saved));
    for (int i=1; i<=8; ++i) apply(i,100+i);
    assert(!FindSessionById(100));
    assert(std::memcmp(saved,ships[0],sizeof(saved)) == 0);

    // The current script unregisters a destroyed object by ID. A second
    // clear for a dead ID must never affect the new occupant.
    XenoDomRangers_ResetSessions();
    apply(0,105);
    std::memcpy(ships[0],saved,sizeof(saved));
    assert(!XenoDomRangers_ClearNpcChameleon(0,105,3));
    assert(XenoDomRangers_ClearNpcChameleon(0,105,4));
    assert(!FindSessionById(105));
    assert(!XenoDomRangers_ClearNpcChameleon(0,105,4));
    assert(std::memcmp(saved,ships[0],sizeof(saved)) == 0);

    // A mismatched ID must not fall through to persisted-mask cleanup.
    apply(0,106);
    std::memcpy(ships[0],saved,sizeof(saved));
    assert(!XenoDomRangers_ClearNpcChameleon(address(0),107,4));
    assert(!FindSession(ships[0]));
    assert(std::memcmp(saved,ships[0],sizeof(saved)) == 0);

    // A real active registration must still restore all original fields.
    apply(0,108);
    assert(XenoDomRangers_ClearNpcChameleon(address(0),108,4));
    assert(std::memcmp(saved,ships[0],sizeof(saved)) == 0);
    init(1);
    apply(1,109);
    XenoDomRangers_ResetSessions();
    assert(XenoDomRangers_ClearNpcChameleon(address(1),109,4));
    assert(!ships[1][kChameleonOffset] && !ships[1][kChameleonLogicOffset+1]);
    puts("mask_session_tests=ok");
}