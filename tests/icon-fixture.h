// Substitute only explicit synthetic icon paths. Real EXE profiling and all
// other Shell requests use the system API; HICON decoding/rendering stay real.
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <atomic>
#include <string>
#include <string_view>
#include <algorithm>
#include <cstring>
#include <propvarutil.h>
#include <propkey.h>

// One explicitly enabled synthetic volume. Its Shell store deliberately has
// old free space; the volume query supplies a newer value and can be blocked.
// No real volume, notification broadcast or user file is modified.
namespace CapacityFixture {
inline std::atomic<bool> enabled{false};
inline std::atomic<unsigned> calls{0}, uiCalls{0};
inline std::atomic<ULONGLONG> freeBytes{600};
// The synthetic volume's drive type (a mapped network drive is DRIVE_REMOTE).
inline std::atomic<UINT> driveType{DRIVE_FIXED};
// Read-only This PC enumeration can exercise mappings on a machine without shares.
inline std::atomic<bool> mapFixedRoots{false};
inline DWORD owner = 0;
inline HANDLE gate = nullptr;
inline bool Matches(PCWSTR path) { return enabled && path && wcscmp(path,L"Z:\\")==0; }
inline void Observe() { if (GetCurrentThreadId()==owner) ++uiCalls; }
inline HRESULT Store(REFIID iid,void** output) {
    Observe(); IPropertyStore* store=nullptr;
    HRESULT hr=PSCreateMemoryPropertyStore(IID_PPV_ARGS(&store));
    if (FAILED(hr)) return hr;
    PROPVARIANT value{};
    InitPropVariantFromUInt64(1000,&value); store->SetValue(PKEY_Capacity,value); PropVariantClear(&value);
    InitPropVariantFromUInt64(800,&value); store->SetValue(PKEY_FreeSpace,value); PropVariantClear(&value);
    InitPropVariantFromString(L"Synthetic volume",&value); store->SetValue(PKEY_ItemNameDisplay,value); PropVariantClear(&value);
    InitPropVariantFromString(L"Local Disk",&value); store->SetValue(PKEY_ItemTypeText,value); PropVariantClear(&value);
    hr=store->QueryInterface(iid,output); store->Release(); return hr;
}
inline UINT WINAPI DriveType(PCWSTR path) {
    if (!Matches(path)) {
        const UINT type=::GetDriveTypeW(path);
        return type==DRIVE_FIXED && mapFixedRoots ? DRIVE_REMOTE : type;
    }
    Observe(); return driveType.load();
}
inline BOOL WINAPI Space(PCWSTR path,PULARGE_INTEGER available,PULARGE_INTEGER total,PULARGE_INTEGER remaining) {
    if (!Matches(path)) return ::GetDiskFreeSpaceExW(path,available,total,remaining);
    Observe(); ++calls;
    WaitForSingleObject(gate,INFINITE);
    available->QuadPart=remaining->QuadPart=freeBytes.load(); total->QuadPart=1000; return TRUE;
}
struct Session {
    Session() { gate=CreateEventW(nullptr,TRUE,TRUE,nullptr); owner=GetCurrentThreadId(); calls=uiCalls=0; freeBytes=600; driveType=DRIVE_FIXED; enabled=true; }
    ~Session() { enabled=false; if(gate) { SetEvent(gate); CloseHandle(gate); gate=nullptr; } }
};
}
#define GetDriveTypeW CapacityFixture::DriveType
#define GetDiskFreeSpaceExW CapacityFixture::Space

namespace AdaptiveImageFixture {
inline std::atomic<bool> enabled{false};
inline std::atomic<UINT> sourceLimit{UINT_MAX},maximumRequest{0};
inline std::atomic<unsigned> requests{0},blocked{0};
inline HANDLE gate=nullptr;
class Factory final : public IShellItemImageFactory {
    std::atomic<ULONG> refs{1};
    bool slow;
public:
    explicit Factory(bool wait) : slow(wait) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out) return E_POINTER; *out=nullptr;
        if(iid!=IID_IUnknown && iid!=IID_IShellItemImageFactory) return E_NOINTERFACE;
        *out=static_cast<IShellItemImageFactory*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override {const auto n=--refs; if(!n) delete this; return n;}
    HRESULT STDMETHODCALLTYPE GetImage(SIZE size,SIIGBF,HBITMAP* out) override {
        if(!out) return E_POINTER; *out=nullptr;
        if(size.cx<=0 || size.cy<=0) return E_INVALIDARG;
        ++requests; UINT before=maximumRequest.load();
        while(before<UINT(size.cx) && !maximumRequest.compare_exchange_weak(before,UINT(size.cx))) {}
        if(slow) {++blocked; WaitForSingleObject(gate,INFINITE); --blocked;}
        const UINT side=std::min({UINT(size.cx),sourceLimit.load(),2048u});
        BITMAPINFO info{}; info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=LONG(side); info.bmiHeader.biHeight=-LONG(std::max(1u,side/2));
        info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32; info.bmiHeader.biCompression=BI_RGB;
        void* bits=nullptr; *out=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!*out || !bits) return E_OUTOFMEMORY;
        memset(bits,255,size_t(side)*std::max(1u,side/2)*4); return S_OK;
    }
};
struct Session {
    Session() {gate=CreateEventW(nullptr,TRUE,FALSE,nullptr); sourceLimit=UINT_MAX; requests=blocked=maximumRequest=0; enabled=true;}
    ~Session() {enabled=false; if(gate) SetEvent(gate);}
};
}

// Only the private ICO used by the sizing regression is intercepted. Real
// image-list extraction remains intact; the factory emulates a framed icon.
namespace FramedIconFixture {
inline std::wstring path;
inline std::atomic<unsigned> icons{0},thumbnails{0};
// The provider answers with a bitmap that has no visible pixel.
inline std::atomic<bool> transparent{false};
// The provider has a thumbnail of its own: solid red, unlike its icon.
inline std::atomic<bool> redThumbnail{false};
class Factory final : public IShellItemImageFactory {
    std::atomic<ULONG> refs{1};
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** output) override {
        if(!output) return E_POINTER; *output=nullptr;
        if(iid!=IID_IUnknown && iid!=IID_IShellItemImageFactory) return E_NOINTERFACE;
        *output=static_cast<IShellItemImageFactory*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override {const auto n=--refs; if(!n) delete this; return n;}
    HRESULT STDMETHODCALLTYPE GetImage(SIZE size,SIIGBF flags,HBITMAP* output) override {
        if(!output) return E_POINTER; *output=nullptr;
        const bool thumbnail=(flags&SIIGBF_THUMBNAILONLY)!=0;
        if(thumbnail) {++thumbnails; if(!transparent && !redThumbnail) return E_FAIL;}
        if(!thumbnail || !redThumbnail) ++icons; // As before: a transparent thumbnail counts as an icon too.
        if(size.cx<=0 || size.cy<=0) return E_INVALIDARG;
        BITMAPINFO info{}; info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=size.cx; info.bmiHeader.biHeight=-size.cy;
        info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32;
        void* bits=nullptr; *output=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!*output || !bits) return E_OUTOFMEMORY;
        auto* pixels=static_cast<DWORD*>(bits); std::fill_n(pixels,size_t(size.cx)*size.cy,0);
        if(thumbnail && redThumbnail) { std::fill_n(pixels,size_t(size.cx)*size.cy,0xFFE02020u); return S_OK; }
        if(transparent) return S_OK;
        for(int y=0;y<size.cy;++y) for(int x=0;x<size.cx;++x)
            if(x==0 || y==0 || x==size.cx-1 || y==size.cy-1 ||
                (abs(x-size.cx/2)<8 && abs(y-size.cy/2)<6)) pixels[size_t(y)*size.cx+x]=0xFF7090C0;
        return S_OK;
    }
};
}

namespace IconFixture {
inline HANDLE gate = nullptr;
inline std::atomic<unsigned> blocked{0}, slowCalls{0};
inline std::atomic<unsigned> transientCalls{0}, permanentCalls{0};
inline std::atomic<bool> enabled{false}, blockAll{false};
// System image-list index returned for "emptylist" items (-1: none).
inline int emptyImage = -1;
inline DWORD_PTR WINAPI FileInfo(LPCWSTR path, DWORD attributes, SHFILEINFOW* info, UINT size, UINT flags) {
    const bool synthetic = !(flags & SHGFI_PIDL) && path && std::wstring_view(path).starts_with(L"wh-icon-test:");
    if (enabled.load() && (flags & SHGFI_ICON) &&
        (synthetic || ((flags & SHGFI_USEFILEATTRIBUTES) && path &&
            std::wstring_view(path).starts_with(L"C:\\wh_icon_probe")))) {
        const std::wstring_view name(path);
        if (synthetic && name.find(L"transient") != name.npos && ++transientCalls == 1) return 0;
        if (synthetic && name.find(L"permanent") != name.npos) { ++permanentCalls; return 0; }
        if (synthetic && (blockAll.load() || name.find(L"slow") != name.npos)) {
            ++blocked; ++slowCalls;
            WaitForSingleObject(gate, INFINITE);
            --blocked;
        }
        if (synthetic && emptyImage >= 0 && name.find(L"emptylist") != name.npos) info->iIcon = emptyImage;
        info->hIcon = CopyIcon(LoadIconW(nullptr, IDI_APPLICATION));
        return info->hIcon ? 1 : 0;
    }
    return ::SHGetFileInfoW(path, attributes, info, size, flags);
}
struct Session {
    Session() {
        gate = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        enabled = true; blockAll = false; transientCalls = permanentCalls = slowCalls = 0;
    }
    ~Session() { enabled = false; if (gate) SetEvent(gate); }
};
inline HRESULT WINAPI CreateItem(PCWSTR path, IBindCtx* context, REFIID iid, void** output) {
    if(path && !FramedIconFixture::path.empty() && FramedIconFixture::path==path) {
        auto* factory=new FramedIconFixture::Factory;
        const auto hr=factory->QueryInterface(iid,output); factory->Release(); return hr;
    }
    if(AdaptiveImageFixture::enabled && path && std::wstring_view(path).starts_with(L"wh-adaptive-image:")) {
        auto* factory=new AdaptiveImageFixture::Factory(std::wstring_view(path).find(L"slow")!=std::wstring_view::npos);
        const HRESULT hr=factory->QueryInterface(iid,output); factory->Release(); return hr;
    }
    if (enabled.load() && path && std::wstring_view(path).starts_with(L"wh-icon-test:")) {
        *output = nullptr;
        return E_INVALIDARG;
    }
    return ::SHCreateItemFromParsingName(path, context, iid, output);
}
}
#define SHGetFileInfoW IconFixture::FileInfo
#define SHCreateItemFromParsingName IconFixture::CreateItem

// Delays only explicit synthetic property paths. Real stores and all COM,
// dispatch, generation checks and result delivery remain the production path.
namespace PropertyFixture {
// Observe real property-store requests without replacing the Shell provider.
inline thread_local PCWSTR observedPath=nullptr;
inline thread_local unsigned observedCalls=0,observedSlowCalls=0;
inline thread_local const PROPVARIANT* sortVariant=nullptr;
inline HANDLE gate = nullptr;
inline std::atomic<unsigned> blocked{0};
inline std::atomic<bool> enabled{false};
// One real file whose provider read waits for `gate` (set before any worker
// reads it): the read is in flight on the tab's details lane while the test
// changes the rows. Released and counted by the test.
inline std::wstring gatedPath;
inline std::atomic<unsigned> gatedReturned{0};
inline HRESULT WINAPI Store(PCWSTR path, IBindCtx* context, GETPROPERTYSTOREFLAGS flags,
                            REFIID iid, void** output) {
    if(observedPath && path && wcscmp(path,observedPath)==0) {
        ++observedCalls;
        if(!(flags&GPS_FASTPROPERTIESONLY)) ++observedSlowCalls;
    }
    if (sortVariant && path && std::wstring_view(path)==L"wh-property-test:nan") {
        IPropertyStore* store=nullptr;
        HRESULT hr=PSCreateMemoryPropertyStore(IID_PPV_ARGS(&store));
        if (FAILED(hr)) return hr;
        hr=store->SetValue(PKEY_Rating,*sortVariant);
        if (SUCCEEDED(hr)) hr=store->QueryInterface(iid,output);
        store->Release(); return hr;
    }
    if (CapacityFixture::Matches(path)) return CapacityFixture::Store(iid,output);
    if (enabled.load() && path && !gatedPath.empty() && _wcsicmp(path, gatedPath.c_str()) == 0) {
        ++blocked; WaitForSingleObject(gate, INFINITE); --blocked;
        const HRESULT hr = ::SHGetPropertyStoreFromParsingName(path, context, flags, iid, output);
        ++gatedReturned;
        return hr;
    }
    if (enabled.load() && path && std::wstring_view(path).starts_with(L"wh-property-test:")) {
        if (std::wstring_view(path).find(L"slow") != std::wstring_view::npos) {
            ++blocked; WaitForSingleObject(gate, INFINITE); --blocked;
        }
        *output = nullptr;
        return E_NOTIMPL;
    }
    return ::SHGetPropertyStoreFromParsingName(path, context, flags, iid, output);
}
struct Session {
    Session() { gate = CreateEventW(nullptr, TRUE, FALSE, nullptr); enabled = true; }
    ~Session() { enabled = false; if (gate) SetEvent(gate); }
};
}
#define SHGetPropertyStoreFromParsingName PropertyFixture::Store

namespace NamespaceFixture {
inline thread_local bool countBindings = false;
inline thread_local unsigned bindings = 0;
inline HRESULT WINAPI CreateItem(PCIDLIST_ABSOLUTE pidl, REFIID iid, void** output) {
    if (countBindings) ++bindings;
    return ::SHCreateItemFromIDList(pidl, iid, output);
}
}
#define SHCreateItemFromIDList NamespaceFixture::CreateItem
