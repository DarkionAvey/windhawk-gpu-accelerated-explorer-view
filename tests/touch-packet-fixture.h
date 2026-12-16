// Observe native recognition and substitute desktop side effects only. Windows Ninput
// performs gesture recognition and owns the thresholds; no fabricated outputs.
#include <windows.h>
#include <uxtheme.h>
#include <shlobj.h>
#include <interactioncontext.h>
#include <wrl/client.h>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <cstring>
#include <cstdio>
#include <algorithm>
namespace TouchFixture {
inline thread_local bool enabled=false;
inline thread_local bool failCreate=false, rejectPackets=false, promotionSucceeds=true, promoted=false;
inline thread_local std::vector<INTERACTION_CONTEXT_OUTPUT2> recognized;
inline thread_local std::vector<INTERACTION_CONTEXT_OUTPUT2> tapRecognized;
inline thread_local unsigned begins=0,updates=0,ends=0,processCalls=0,promotions=0,drags=0;
inline thread_local DWORD owner=0,callbackThread=0;
inline thread_local LONG overX=0,overY=0;
inline thread_local BOOL inertia=FALSE,animatedEnd=FALSE;
inline thread_local std::function<void()> duringDrag;
// The drag loop's data object while duringDrag runs, and the effect the
// drop it performs reports back (OLE's DoDragDrop result). No drop: cancel.
inline thread_local IDataObject* dragData=nullptr;
inline thread_local IDropSource* dragSource=nullptr; // The drag's source while duringDrag runs.
inline thread_local DWORD dropEffect=DROPEFFECT_NONE;
inline thread_local std::vector<std::wstring> dragPaths;
struct Binding {INTERACTION_CONTEXT_OUTPUT_CALLBACK2 callback=nullptr; void* client=nullptr; float deceleration=0.f; bool tapsOnly=false;};
inline thread_local std::map<HINTERACTIONCONTEXT,std::unique_ptr<Binding>> bindings;
inline void CALLBACK Observe(void* value,const INTERACTION_CONTEXT_OUTPUT2* output) {
    auto& binding=*static_cast<Binding*>(value);
    callbackThread=GetCurrentThreadId();
    (binding.tapsOnly ? tapRecognized : recognized).push_back(*output);
    if(binding.callback) binding.callback(binding.client,output);
}
inline HRESULT WINAPI Register(HINTERACTIONCONTEXT context,INTERACTION_CONTEXT_OUTPUT_CALLBACK2 callback,void* client) {
    if(!enabled) return ::RegisterOutputCallbackInteractionContext2(context,callback,client);
    auto& binding=bindings[context]; if(!binding) binding=std::make_unique<Binding>();
    *binding={callback,client};
    INTERACTION_CONTEXT_CONFIGURATION manipulation{INTERACTION_ID_MANIPULATION};
    if(SUCCEEDED(::GetInteractionConfigurationInteractionContext(context,1,&manipulation)))
        binding->tapsOnly=!(manipulation.enable & INTERACTION_CONFIGURATION_FLAG_MANIPULATION);
    return ::RegisterOutputCallbackInteractionContext2(context,Observe,binding.get());
}
inline HRESULT WINAPI Destroy(HINTERACTIONCONTEXT context) {
    const auto result=::DestroyInteractionContext(context); bindings.erase(context); return result;
}
inline HRESULT WINAPI Create(HINTERACTIONCONTEXT* context) {
    if(enabled && failCreate) {*context=nullptr; return E_OUTOFMEMORY;}
    return ::CreateInteractionContext(context);
}
inline HRESULT WINAPI Process(HINTERACTIONCONTEXT context,UINT32 rows,UINT32 columns,const POINTER_INFO* info) {
    if(enabled) {
        const auto found=bindings.find(context);
        if(found==bindings.end() || !found->second->tapsOnly) ++processCalls;
        if(rejectPackets) return E_INVALIDARG;
    }
    const auto hr=::ProcessPointerFramesInteractionContext(context,rows,columns,info);
    // Snapshot the effective native value after processing returns and before
    // production can stop the recognizer. Stop resets this per-interaction value.
    if(enabled && SUCCEEDED(hr)) if(const auto found=bindings.find(context); found!=bindings.end())
        ::GetInertiaParameterInteractionContext(context,INERTIA_PARAMETER_TRANSLATION_DECELERATION,&found->second->deceleration);
    if(enabled && FAILED(hr)) std::fprintf(stderr,"NINPUT failure hr=%08lx flags=%u columns=%u\n",hr,info[0].pointerFlags,columns);
    return hr;
}
inline BOOL WINAPI Promote() {
    if(!enabled) {
        using Fn=BOOL(WINAPI*)();
        const auto fn=reinterpret_cast<Fn>(::GetProcAddress(GetModuleHandleW(L"user32.dll"),"ConvertPrimaryPointerToMouseDrag"));
        return fn ? fn() : FALSE;
    }
    ++promotions; promoted=promotionSucceeds; return promoted;
}
inline FARPROC WINAPI Procedure(HMODULE module,LPCSTR name) {
    if(!IS_INTRESOURCE(name) && std::strcmp(name,"DCompositionWaitForCompositorClock")==0) {
        const auto clock=::GetProcAddress(module,name);
        return clock ? reinterpret_cast<FARPROC>(AuditFixture::CompositorClock) : nullptr;
    }
    if(enabled && !IS_INTRESOURCE(name) && std::strcmp(name,"ConvertPrimaryPointerToMouseDrag")==0)
        return reinterpret_cast<FARPROC>(Promote);
    return ::GetProcAddress(module,name);
}
inline HRESULT WINAPI Drag(HWND hwnd,IDataObject* data,IDropSource* source,DWORD allowed,DWORD* effect) {
    if(!enabled) return ::SHDoDragDrop(hwnd,data,source,allowed,effect);
    if(!promoted) return E_UNEXPECTED;
    Microsoft::WRL::ComPtr<IShellItemArray> items;
    if(SUCCEEDED(SHCreateShellItemArrayFromDataObject(data,IID_PPV_ARGS(&items)))) {
        DWORD count=0; items->GetCount(&count); dragPaths.clear();
        for(DWORD i=0;i<count;++i) {
            Microsoft::WRL::ComPtr<IShellItem> item; PWSTR path=nullptr;
            if(SUCCEEDED(items->GetItemAt(i,&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING,&path))) {
                dragPaths.emplace_back(path); CoTaskMemFree(path);
            }
        }
    }
    ++drags; dragData=data; dragSource=source; dropEffect=DROPEFFECT_NONE;
    if(duringDrag) duringDrag();
    dragData=nullptr; dragSource=nullptr; *effect=dropEffect; promoted=false;
    return dropEffect ? DRAGDROP_S_DROP : DRAGDROP_S_CANCEL;
}
inline HRESULT WINAPI OleDrag(IDataObject* data,IDropSource* source,DWORD allowed,DWORD* effect) {
    return enabled ? Drag(nullptr,data,source,allowed,effect) : ::DoDragDrop(data,source,allowed,effect);
}
inline BOOL WINAPI Begin(HWND hwnd) {if(!enabled) return ::BeginPanningFeedback(hwnd); ++begins; return TRUE;}
inline BOOL WINAPI Update(HWND hwnd,LONG x,LONG y,BOOL inertial) {
    if(!enabled) return ::UpdatePanningFeedback(hwnd,x,y,inertial);
    ++updates; overX=x; overY=y; inertia=inertial; return TRUE;
}
inline BOOL WINAPI End(HWND hwnd,BOOL animate) {
    if(!enabled) return ::EndPanningFeedback(hwnd,animate);
    ++ends; animatedEnd=animate; return TRUE;
}
// Windows' pointer queries for a test contact delivered as WM_POINTER
// messages: its latest packet (and contact area, when the digitizer would
// report one). Other ids, and every query off this thread, reach USER.
struct Contact {POINTER_INFO info{}; bool area=false; RECT contact{};};
inline thread_local std::map<UINT32,Contact> contacts;
inline const Contact* Known(UINT32 id) {
    const auto found=contacts.find(id);
    return enabled && found!=contacts.end() ? &found->second : nullptr;
}
inline BOOL WINAPI PointerType(UINT32 id,POINTER_INPUT_TYPE* type) {
    if(const auto c=Known(id)) {*type=c->info.pointerType; return TRUE;}
    return ::GetPointerType(id,type);
}
inline BOOL WINAPI PointerInfo(UINT32 id,POINTER_INFO* info) {
    if(const auto c=Known(id)) {*info=c->info; return TRUE;}
    return ::GetPointerInfo(id,info);
}
inline BOOL WINAPI PointerTouchInfo(UINT32 id,POINTER_TOUCH_INFO* info) {
    if(const auto c=Known(id)) {
        *info={}; info->pointerInfo=c->info;
        info->touchMask=c->area ? TOUCH_MASK_CONTACTAREA : TOUCH_MASK_NONE;
        info->rcContact=c->contact;
        return TRUE;
    }
    return ::GetPointerTouchInfo(id,info);
}
inline BOOL WINAPI PointerHistory(UINT32 id,UINT32* entries,UINT32* count,POINTER_INFO* info) {
    if(const auto c=Known(id)) {
        if(info) *info=c->info;
        *entries=1; *count=1;
        return TRUE;
    }
    return ::GetPointerFrameInfoHistory(id,entries,count,info);
}
// Windows reports a contact's frame: every touch contact of its digitizer
// down at that moment (here: the test contacts in contact).
inline BOOL WINAPI PointerFrameTouchInfo(UINT32 id,UINT32* count,POINTER_TOUCH_INFO* info) {
    if(Known(id)) {
        UINT32 n=0;
        for(const auto& [other,c] : contacts) if(c.info.pointerFlags&POINTER_FLAG_INCONTACT) ++n;
        if(info) {
            if(*count<n) {SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE;}
            UINT32 i=0;
            for(const auto& [other,c] : contacts) if(c.info.pointerFlags&POINTER_FLAG_INCONTACT) PointerTouchInfo(other,&info[i++]);
        }
        *count=n;
        return TRUE;
    }
    return ::GetPointerFrameTouchInfo(id,count,info);
}
struct Session {
    bool previous=enabled;
    Session() {
        enabled=promotionSucceeds=true; failCreate=rejectPackets=promoted=false;
        begins=updates=ends=processCalls=promotions=drags=0; owner=GetCurrentThreadId();
        recognized.clear(); tapRecognized.clear(); dragPaths.clear(); duringDrag={};
    }
    ~Session() {enabled=previous; contacts.clear(); recognized.clear(); tapRecognized.clear(); duringDrag={};}
};
}
#define CreateInteractionContext TouchFixture::Create
#define GetPointerType TouchFixture::PointerType
#define GetPointerInfo TouchFixture::PointerInfo
#define GetPointerTouchInfo TouchFixture::PointerTouchInfo
#define GetPointerFrameTouchInfo TouchFixture::PointerFrameTouchInfo
#define GetPointerFrameInfoHistory TouchFixture::PointerHistory
#define RegisterOutputCallbackInteractionContext2 TouchFixture::Register
#define DestroyInteractionContext TouchFixture::Destroy
#define ProcessPointerFramesInteractionContext TouchFixture::Process
#define GetProcAddress TouchFixture::Procedure
#define SHDoDragDrop TouchFixture::Drag
#define DoDragDrop TouchFixture::OleDrag
#define BeginPanningFeedback TouchFixture::Begin
#define UpdatePanningFeedback TouchFixture::Update
#define EndPanningFeedback TouchFixture::End
