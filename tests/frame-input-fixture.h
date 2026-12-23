// Model queued hardware input without injecting keys/mouse events into the
// user's desktop. Low word stays zero: input already examined is still pending.
#include <windows.h>
#include <atomic>
#include <stdexcept>
namespace FrameInputFixture {
inline thread_local bool enabled=false;
inline thread_local UINT pending=0;
inline std::atomic<HWND> heldWindow=nullptr;
inline std::atomic<UINT> heldMessage=0;
inline BOOL WINAPI Post(HWND hwnd,UINT message,WPARAM wp,LPARAM lp) {
    if (hwnd && hwnd==heldWindow.load(std::memory_order_acquire) &&
        message==heldMessage.load(std::memory_order_relaxed)) return FALSE;
    return ::PostMessageW(hwnd,message,wp,lp);
}
struct HoldFramePosts {
    HoldFramePosts(HWND hwnd,UINT message) {
        heldMessage.store(message,std::memory_order_relaxed);
        heldWindow.store(hwnd,std::memory_order_release);
    }
    ~HoldFramePosts() { heldWindow.store(nullptr,std::memory_order_release); }
};
inline DWORD WINAPI QueueStatus(UINT flags) {
    return enabled ? MAKELONG(0,pending & flags) : ::GetQueueStatus(flags);
}
struct Session {
    bool previous=enabled;
    UINT previousPending=pending;
    Session() { enabled=true; pending=0; }
    ~Session() { enabled=previous; pending=previousPending; }
};
}
#define GetQueueStatus FrameInputFixture::QueueStatus
#define PostMessageW FrameInputFixture::Post

// Explicit test modifiers must survive nested Shell/window message pumps.
// SetKeyboardState changes the thread's live queue snapshot, which subsequent
// messages can replace. Substitute only production calls in a scoped fixture.
// Every thread starts with a private state with no key held, so a key held on
// the real keyboard while the tests run (Ctrl turns a wheel turn into a zoom)
// never reaches the mod. A Session gives a test its own keys to press.
namespace ModifierFixture {
inline thread_local BYTE released[256]{};
inline thread_local BYTE* active=released;
inline SHORT WINAPI Key(int key) {
    if(!active || key<0 || key>=256) return ::GetKeyState(key);
    return SHORT((active[key]&0x80 ? 0x8000 : 0) | (active[key]&1));
}
inline BOOL WINAPI Translate(const MSG* message) {
    if(!active) return ::TranslateMessage(message);
    BYTE saved[256]{};
    if(!GetKeyboardState(saved) || !SetKeyboardState(active))
        throw std::runtime_error("private keyboard translation state");
    const BOOL result=::TranslateMessage(message);
    if(!SetKeyboardState(saved)) throw std::runtime_error("restore keyboard translation state");
    return result;
}
struct Session {
    BYTE keys[256]{};
    BYTE* previous=active;
    Session() {active=keys;}
    ~Session() {active=previous;}
};
}
#define GetKeyState ModifierFixture::Key
#define TranslateMessage ModifierFixture::Translate

// TrackMouseEvent for the overlay's hover/leave requests, answered from a
// private record of what is armed (TME_QUERY included) instead of the real
// pointer: the arming calls are counted and Windows' own cancels emulated.
namespace HoverTrackFixture {
inline thread_local bool enabled=false;
inline thread_local HWND window=nullptr;
inline thread_local DWORD armed=0;
inline thread_local unsigned hoverArms=0;
inline BOOL WINAPI Track(LPTRACKMOUSEEVENT event) {
    if(!enabled || !event || event->cbSize!=sizeof(*event)) return ::TrackMouseEvent(event);
    if(event->dwFlags & TME_QUERY) {
        event->hwndTrack=armed ? window : nullptr; event->dwFlags=armed; event->dwHoverTime=HOVER_DEFAULT;
        return TRUE;
    }
    if(event->dwFlags & TME_CANCEL) {
        if(event->hwndTrack==window) armed&=~(event->dwFlags&(TME_HOVER|TME_LEAVE));
        return TRUE;
    }
    if(window!=event->hwndTrack) armed=0;
    window=event->hwndTrack;
    if(event->dwFlags & TME_HOVER) ++hoverArms;
    armed|=event->dwFlags&(TME_HOVER|TME_LEAVE);
    return TRUE;
}
// Windows ends hover tracking once it posts WM_MOUSEHOVER.
inline void Fired() { armed&=~DWORD(TME_HOVER); }
struct Session {
    Session() { enabled=true; window=nullptr; armed=0; hoverArms=0; }
    ~Session() { enabled=false; }
};
}
#define TrackMouseEvent HoverTrackFixture::Track
