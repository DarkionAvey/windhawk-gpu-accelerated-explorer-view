// Counts this thread's requests for Explorer's process-wide ShellWindows
// registry (CLSID_ShellWindows). Its entries are proxies to other windows'
// threads, so reaching it from inside a paint or show can wait on a thread
// that waits on this one. Every creation passes through unchanged.
#include <windows.h>
#include <objbase.h>
#include <exdisp.h>
namespace ShellWindowsFixture {
inline thread_local unsigned requests = 0;
inline HRESULT WINAPI Create(REFCLSID clsid, LPUNKNOWN outer, DWORD context, REFIID iid, LPVOID* out) {
    if (IsEqualCLSID(clsid, CLSID_ShellWindows)) ++requests;
    return ::CoCreateInstance(clsid, outer, context, iid, out);
}
}
#define CoCreateInstance ShellWindowsFixture::Create
