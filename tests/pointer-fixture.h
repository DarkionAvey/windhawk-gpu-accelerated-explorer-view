// Replay physical cursor samples without moving the user's real mouse or
// injecting input. Outside a session the cursor is the real one, but no button
// or modifier key reads as held.
#include <windows.h>
#include <Unknwn.h>
#ifdef GetCurrentTime
#undef GetCurrentTime
#endif
// Projected CoreWindow also has a GetAsyncKeyState member. Parse it before
// substituting the Win32 call used by the mod.
#include <winrt/Windows.UI.Core.h>
namespace PointerFixture {
inline thread_local bool enabled = false, held = true;
inline thread_local int otherHeld = 0;
inline thread_local POINT screen{};
inline BOOL WINAPI Cursor(LPPOINT output) {
    if (!enabled) return ::GetCursorPos(output);
    *output = screen;
    return TRUE;
}
inline SHORT WINAPI Key(int key) {
    // Fixture buttons are logical; GetAsyncKeyState reports physical ones.
    // Keep results independent of the machine's swapped-button setting.
    if (enabled && GetSystemMetrics(SM_SWAPBUTTON))
        key = key == VK_LBUTTON ? VK_RBUTTON : key == VK_RBUTTON ? VK_LBUTTON : key;
    if (enabled && key == VK_LBUTTON) return held ? SHORT(0x8000) : 0;
    if (enabled && (key==VK_RBUTTON || key==VK_MBUTTON || key==VK_XBUTTON1 || key==VK_XBUTTON2))
        return key==otherHeld ? SHORT(0x8000) : 0;
    // Outside a session no button or modifier is held: the real mouse and
    // keyboard, in use while the tests run, never reach the mod.
    if (key==VK_LBUTTON || key==VK_RBUTTON || key==VK_MBUTTON || key==VK_XBUTTON1 || key==VK_XBUTTON2 ||
        key==VK_CONTROL || key==VK_LCONTROL || key==VK_RCONTROL || key==VK_SHIFT || key==VK_LSHIFT ||
        key==VK_RSHIFT || key==VK_MENU || key==VK_LMENU || key==VK_RMENU || key==VK_LWIN || key==VK_RWIN) return 0;
    return ::GetAsyncKeyState(key);
}
inline void At(HWND hwnd, POINT point) {
    screen = point;
    ClientToScreen(hwnd, &screen);
}
struct Session {
    bool previousEnabled=enabled, previousHeld=held;
    int previousOtherHeld=otherHeld;
    POINT previousScreen=screen;
    Session() { enabled=held=true; otherHeld=0; }
    ~Session() { enabled=previousEnabled; held=previousHeld; otherHeld=previousOtherHeld; screen=previousScreen; }
};
}
#define GetCursorPos PointerFixture::Cursor
#define GetAsyncKeyState PointerFixture::Key
