# XenoMusicFlow 1.0.2: Solar / SolUtilities

## Solar music API (1.0.2)

The proposed SolEngine patch `0.2-interop2` exports a play filter
(`solar_music_interop.h`):

- `SolEngine_SetMusicFilterV1(owner, filter, context)`: Solar's
  `PlanetMusic.PlayCategory` hook calls the filter with the category it
  resolved; 1 plays it now, 0 leaves the request to the client.
- `SolEngine_PlayMusicOriginalV1(control, category)`: the vanilla
  PlayCategory without substitution or filter, for a held request.

When the entry belongs to SolEngine (checked as below) and both exports exist,
1.0.2 registers `XenoMusicFlow` as the filter and does not patch PlayCategory
at all; held requests are replayed through `SolEngine_PlayMusicOriginalV1`
with the category Solar resolved. A refusal (another owner holds the filter)
rolls back the other three hooks. Log:

```
bridge=SolEngineApi music_filter=registered entry=preserved
```

An official Solar without these exports gets the 1.0.1 body bridge below. Its
SolHook replacement is now a five-byte jump in private memory: SolHook switches
a hook off after an access violation inside the module of its replacement, and
the sampler thread catches expected faults on freed stream fields itself. The
relay keeps such a handled fault from silently turning the music hook off.

## SolHook body bridge (1.0.1)

Solar DevRelease 2026-11-01 installs `PlanetMusic.PlayCategory` at
`TMusicControl.PlayCategory`. It substitutes planet/station faction categories,
then calls its original trampoline. SolHook's public API exposes symbol lookup,
ownership and hook installation, but this release has no exported music
selection callback or original-music-function getter.

XenoMusicFlow chooses its route automatically:

- Pristine PlayCategory signature: the original standalone entry hook.
- Entry replaced by E9: require the full remaining profile signature,
  `SolHook.Resolve("TMusicControl.PlayCategory")` at that exact entry and
  `SolHook.Owner(entry) == "SolEngine"`. Register
  `XenoMusicFlow.PlayCategoryBody` through `SolHook.Install` at entry +5.
- Unknown/missing ownership, mismatching symbol/body, or unsupported API:
  decline initialization rather than accepting an arbitrary detour.

The Solar entry, guard thunk and category substitution remain in the call path.
The additional hook runs after Solar calls its original trampoline, so Xeno sees
the resolved category (e.g. `Nation.<custom faction>`), not its vanilla input.
There is still an additional hook; merely calling Solar cannot notify Xeno about
future category changes. This does not use private Solar globals or a hardcoded
function address. SolHook's own conflict/fingerprint policy is respected.

Both supported Delphi profiles begin with the same five bytes:
`55 8B EC 33 C9` (`push ebp; mov ebp,esp; xor ecx,ecx`). The next five bytes are
five `push ecx` instructions. Solar's relocated prologue has already established
EBP when the body hook runs. A suppressed call must restore ESP/EBP before
returning to Solar; a delayed replay must recreate that prologue. The replay uses
the category Xeno stored after Solar's substitution, avoiding a second lookup
against a possibly different current planet/station.

This works with the current Solar trampoline whether its entry guard is enabled
or disabled; Xeno does not parse or rewrite that guard. A changed prologue or
additional overwritten bytes in a future Solar release will fail signature
validation. Solar must have installed its music hook before Xeno initializes,
as in the investigated active mod set (XenoMusicFlow Priority=99).

`tests/sol_hook_tests.cpp` uses synthetic SolHook API functions and includes the
plugin implementation in a test EXE. It loads no plugin DLL, calls no Query,
and never executes game image code. It checks standalone/Solar scanning,
ownership and body rejection, public API registration, preservation of Solar's
five-byte entry, rollback on registration refusal, and real x86 stub calls for
forwarding, deferral and delayed replay with stack/register/category checks.

Expected successful compatibility log:

```
bridge=SolHook owner=SolEngine category=after_solar entry=preserved
runtime=installed version=1.0.2 profile=...
```

Without a Solar music detour the route is logged as
`bridge=none mode=standalone`. Offline tests do not replace listening to actual
planet/station transitions and crossfades in a game session.
