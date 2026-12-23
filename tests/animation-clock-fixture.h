// Hold one animation instant while checking retarget continuity. GPU timing,
// waits and worker threads continue to use real time. Only explicitly scoped
// calls on the test thread substitute production QPC reads.
#include <windows.h>
namespace AnimationClockFixture {
inline thread_local bool held=false;
inline thread_local LARGE_INTEGER instant{};
inline BOOL WINAPI Counter(LARGE_INTEGER* value) {
    if (!held) return ::QueryPerformanceCounter(value);
    *value=instant; return TRUE;
}
struct Freeze {
    bool previous=held;
    LARGE_INTEGER saved=instant;
    Freeze() {if (!held) ::QueryPerformanceCounter(&instant); held=true;}
    ~Freeze() {held=previous; instant=saved;}
};
}
#define QueryPerformanceCounter AnimationClockFixture::Counter

// Hold the mod's millisecond clock (GetTickCount64): what it times in real
// milliseconds, such as the typed prefix's expiry, stays at the held instant
// on every thread of the mod (it reads the clock while painting, off the
// input thread). Each test is its own process. Test code after the mod's
// source reads the real clock.
namespace TickClockFixture {
inline std::atomic<bool> held{false};
inline std::atomic<ULONGLONG> instant{0};
inline ULONGLONG WINAPI Ticks() { return held.load() ? instant.load() : ::GetTickCount64(); }
struct Hold {
    bool previous=held.load();
    ULONGLONG saved=instant.load();
    Hold() {if (!previous) instant=::GetTickCount64(); held=true;}
    ~Hold() {held=previous; instant=saved;}
};
}
#define GetTickCount64 TickClockFixture::Ticks
