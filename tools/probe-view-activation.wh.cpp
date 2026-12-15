// ==WindhawkMod==
// @id              probe-view-activation
// @name            Probe: Explorer view activation and command bar calls
// @description     Diagnostic only. Logs the calls by which Explorer's view, its browser and its command bar become active and ready.
// @version         0.3
// @include         explorer.exe
// @architecture    x86-64
// ==/WindhawkMod==

// Logs, with thread, object and focus window, each call into:
// - shell32 CDefView / CExplorerBrowser (the folder view: focus, UI
//   activation, delayed activation, "Explorer window ready", view events);
// - ExplorerFrame CShellBrowser (the tab's browser: view-window-active,
//   UI activation, ready state, command-set invalidation);
// - Windows.UI.FileExplorer command bar adapters and selection source.
// Generic hooks pass eight argument words through unchanged.

#include <windhawk_utils.h>
#include <utility>

using Fn = UINT_PTR (*)(void*, void*, void*, void*, void*, void*, void*, void*);
struct Target { const wchar_t* module; const wchar_t* name; };
constexpr int kCount = 95;
const Target kTargets[kCount] = {
    {L"shell32.dll", L"public: virtual long __cdecl CDefView::CancelDelayActivation(void)"},
    {L"shell32.dll", L"public: virtual long __cdecl CDefView::DelayActivation(void)"},
    {L"shell32.dll", L"public: long __cdecl CDefView::NotifyDispatchEvent(long,struct tagVARIANT *)"},
    {L"shell32.dll", L"public: virtual long __cdecl CDefView::OnActivateSelection(unsigned long)"},
    {L"shell32.dll", L"public: virtual long __cdecl CDefView::OnExplorerWindowReady(void)"},
    {L"shell32.dll", L"public: virtual long __cdecl CDefView::OnFocusChange(int)"},
    {L"shell32.dll", L"public: virtual long __cdecl CDefView::OnSetFocus(void)"},
    {L"shell32.dll", L"public: virtual long __cdecl CExplorerBrowser::OnStateChange(struct IShellView *,unsigned long)"},
    {L"shell32.dll", L"public: virtual long __cdecl CExplorerBrowser::OnViewWindowActive(struct IShellView *)"},
    {L"shell32.dll", L"public: virtual long __cdecl CDefView::ProcessDelayActivation(void)"},
    {L"shell32.dll", L"public: virtual long __cdecl CDefView::SetEnumReadyCallback(struct IEnumReadyCallback *)"},
    {L"shell32.dll", L"public: virtual void __cdecl CDefView::SetFocus(void)"},
    {L"shell32.dll", L"public: virtual long __cdecl CDefView::UIActivate(unsigned int)"},
    {L"shell32.dll", L"public: virtual long __cdecl CDefView::UIActivateIO(int,struct tagMSG *)"},
    {L"shell32.dll", L"public: virtual long __cdecl CExplorerBrowser::UIActivateIO(int,struct tagMSG *)"},
    {L"shell32.dll", L"private: void __cdecl CDefView::_ClearCachedSelection(void)"},
    {L"shell32.dll", L"private: void __cdecl CDefView::_ClearSelectionIfChangePending(void)"},
    {L"shell32.dll", L"private: long __cdecl CDefView::_FireEvent(long,struct tagVARIANT *)"},
    {L"shell32.dll", L"private: int __cdecl CDefView::_OnActivate(unsigned int)"},
    {L"shell32.dll", L"private: void __cdecl CDefView::_OnDelayedSelectionChange(void)"},
    {L"shell32.dll", L"private: void __cdecl CDefView::_OnSelectionOrFocusChanged(void)"},
    {L"shell32.dll", L"private: long __cdecl CDefView::_OnStateChange(unsigned int)"},
    {L"shell32.dll", L"private: void __cdecl CDefView::_ProcessDelayActivationWorker(void)"},
    {L"shell32.dll", L"private: void __cdecl CDefView::_SetFocus(void)"},
    {L"shell32.dll", L"private: void __cdecl CDefView::_ViewWindowSetFocus(void)"},
    {L"ExplorerFrame.dll", L"public: virtual long __cdecl CShellBrowser::OnFocusChangeIS(struct IUnknown *,int)"},
    {L"ExplorerFrame.dll", L"public: virtual long __cdecl CShellBrowser::OnReadyStateChange(struct IShellView *,unsigned long)"},
    {L"ExplorerFrame.dll", L"public: virtual long __cdecl CShellBrowser::OnViewWindowActive(struct IShellView *)"},
    {L"ExplorerFrame.dll", L"public: virtual void __cdecl CShellBrowser::SetFocus(void)"},
    {L"ExplorerFrame.dll", L"public: virtual long __cdecl CShellBrowser::UIActivateIO(int,struct tagMSG *)"},
    {L"ExplorerFrame.dll", L"private: long __cdecl CShellBrowser::_ActivateNavigation(struct NAVIGATIONSTATE *)"},
    {L"ExplorerFrame.dll", L"private: long __cdecl CShellBrowser::_FixToolbarFocus(void)"},
    {L"ExplorerFrame.dll", L"private: void __cdecl CShellBrowser::_InvalidateRibbonCommandSet(enum COMMAND_SET)"},
    {L"ExplorerFrame.dll", L"private: void __cdecl CShellBrowser::_NotifyCommandStateChange(void)"},
    {L"ExplorerFrame.dll", L"private: void __cdecl CShellBrowser::_OnBrowserFrameActivate(unsigned __int64,__int64)"},
    {L"ExplorerFrame.dll", L"private: long __cdecl CShellBrowser::_OnFocusChange(unsigned int)"},
    {L"ExplorerFrame.dll", L"private: long __cdecl CShellBrowser::_OnFrameWindowActivateBS(int)"},
    {L"ExplorerFrame.dll", L"private: long __cdecl CShellBrowser::_OnSetFocus(void)"},
    {L"ExplorerFrame.dll", L"private: void __cdecl CShellBrowser::_OnUIActivate(int,int,int)"},
    {L"ExplorerFrame.dll", L"private: long __cdecl CShellBrowser::_SetFocus(struct SToolbarItem *,struct HWND__ *,struct tagMSG *)"},
    {L"ExplorerFrame.dll", L"private: void __cdecl CShellBrowser::_SetReadyState(unsigned long)"},
    {L"ExplorerFrame.dll", L"private: long __cdecl CShellBrowser::_UIActivateView(unsigned int,enum VIEWREASONTOACTIVATE)"},
    {L"Windows.UI.FileExplorer.dll", L"private: void __cdecl CommandBarViewAdapter::AddEventHandlers(void)"},
    {L"Windows.UI.FileExplorer.dll", L"private: void __cdecl CommandBarViewAdapter::ApplyBackground(void)"},
    {L"Windows.UI.FileExplorer.dll", L"private: struct winrt::Windows::Foundation::IAsyncAction __cdecl CommandBarViewAdapter::CalculateSelectionCmdSetAndNotifyAsync(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: long __cdecl CommandBarViewAdapter::Cleanup(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: long __cdecl NavBarViewAdapter::Close(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: struct winrt::WindowsUdk::UI::Shell::FileExplorerCommandBarController __cdecl CommandBarViewAdapter::CommandBarController(void)"},
    {L"Windows.UI.FileExplorer.dll", L"private: long __cdecl CommandBarViewAdapter::ConnectToView(bool)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::ContextSensitiveHelp(int)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::CreateRibbonUI(struct HWND__ *,struct IShellItem *)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::DestroyRibbonUI(int)"},
    {L"Windows.UI.FileExplorer.dll", L"private: void __cdecl CommandBarViewAdapter::EscKeyDownEventHandler(struct winrt::Windows::Foundation::IInspectable const &,struct winrt::Microsoft::UI::Xaml::Input::KeyRoutedEventArgs const &)"},
    {L"Windows.UI.FileExplorer.dll", L"private: enum CmdSet __cdecl CommandBarViewAdapter::GetCurrentSet(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::GetRibbonAppMode(unsigned int *)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::GetRibbonBackgroundColor(unsigned long *)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::GetRibbonMinimized(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::GetRibbonVisible(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::GetSearchControl(struct IShellSearchControl * *)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::HasFocusIO(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: struct winrt::Microsoft::UI::Xaml::FrameworkElement __cdecl NavBarViewAdapter::InitializeAdapter(struct HWND__ *,struct IUnknown *,struct winrt::WindowsUdk::UI::Shell::IFileExplorerNavigationContentExtensionStatics const &,struct winrt::WindowsUdk::UI::Shell::FileExplorerCommandBarController const &,struct winrt::Windows::Internal::Shell::XamlExplorerHost::XamlExplorerHostChildWindow_WASDK)"},
    {L"Windows.UI.FileExplorer.dll", L"public: struct winrt::Microsoft::UI::Xaml::FrameworkElement __cdecl CommandBarViewAdapter::InitializeCommandBar(struct HWND__ *,struct IUnknown *,struct winrt::WindowsUdk::UI::Shell::IFileExplorerCommandBarExtensionStatics,struct winrt::Windows::Internal::Shell::XamlExplorerHost::XamlExplorerHostChildWindow_WASDK)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::InvalidateCommands(enum COMMAND_SET)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::Invoke(long,struct _GUID const &,unsigned long,unsigned short,struct tagDISPPARAMS *,struct tagVARIANT *,struct tagEXCEPINFO *,unsigned int *)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::IsSearchBoxFocused(int *)"},
    {L"Windows.UI.FileExplorer.dll", L"private: void __cdecl CommandBarViewAdapter::KeyEventHandler(struct winrt::Windows::Foundation::IInspectable const &,struct winrt::Microsoft::UI::Xaml::Input::KeyRoutedEventArgs const &)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::OnBrowserNavigated(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::OnCommandStateInvalidated(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::OnShellViewChanged(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::OnTabletModeChanged(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::OnThemeChanged(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: void __cdecl CommandBarViewAdapter::ProfferToFrame(bool)"},
    {L"Windows.UI.FileExplorer.dll", L"private: void __cdecl CommandBarViewAdapter::ReQueueAsyncCalculation(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::SetAddressBarToEditMode(void)"},
    {L"Windows.UI.FileExplorer.dll", L"private: void __cdecl CommandBarViewAdapter::SetFocusOnKeyboardNavigation(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::SetNavigationState(unsigned long)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::SetNavigationState(unsigned long)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::SetNavigationTarget(struct IShellNavigationTarget *)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::SetNavigationTarget(struct IShellNavigationTarget *)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::SetProgress(enum SHELL_NAVIGATION_BAND_PROGRESS_STATE,long,long)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::SetProgress(enum SHELL_NAVIGATION_BAND_PROGRESS_STATE,long,long)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::SetRibbonVisible(int)"},
    {L"Windows.UI.FileExplorer.dll", L"private: void __cdecl CommandBarViewAdapter::SetRibbonVisibleOnPropBag(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::SetSearchFocus(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::SetSearchState(enum SHELL_SEARCH_BAND_SEARCH_STATE)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::SetSearchTarget(struct IShellSearchTarget *)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::SetSearchText(unsigned short const *,enum tagSBSST_FLAGS)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::TranslateAcceleratorIO(struct tagMSG *)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl NavBarViewAdapter::UIActivateIO(int,struct tagMSG *)"},
    {L"Windows.UI.FileExplorer.dll", L"private: long __cdecl CommandBarViewAdapter::UpdateCommands(void)"},
    {L"Windows.UI.FileExplorer.dll", L"private: long __cdecl CommandBarViewAdapter::UpdateLocation(struct IBindCtx *,struct IShellItem *)"},
    {L"Windows.UI.FileExplorer.dll", L"private: long __cdecl CommandBarViewAdapter::UpdateLocation(struct IShellItem *)"},
    {L"Windows.UI.FileExplorer.dll", L"public: virtual long __cdecl CommandBarViewAdapter::UpdateQuickAccessToolbar(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: void __cdecl winrt::WindowsUdk::UI::Shell::implementation::FileExplorerSelectionSource::FireChangedEvent(void)"},
    {L"Windows.UI.FileExplorer.dll", L"public: bool __cdecl winrt::WindowsUdk::UI::Shell::implementation::FileExplorerSelectionSource::Update(void)"},

};
Fn g_orig[kCount] = {};
thread_local int t_depth = 0;

const wchar_t* ShortName(const wchar_t* s, wchar_t (&buf)[96]) {
    // "public: virtual long __cdecl Class::Method(args)": keep Class::Method.
    const wchar_t* open = wcschr(s, L'(');
    const wchar_t* start = open;
    while (start && start > s && start[-1] != L' ') --start;
    if (!open || !start) return s;
    _snwprintf_s(buf, _TRUNCATE, L"%.*s", int(open - start), start);
    return buf;
}


template <int I>
UINT_PTR Hook(void* self, void* a, void* b, void* c, void* d, void* e, void* f, void* g) {
    wchar_t buf[96];
    const wchar_t* name = ShortName(kTargets[I].name, buf);
    const int depth = t_depth++;
    Wh_Log(L"[probe] %*s> %s this=%p a=%p b=%p focus=%p", depth * 2, L"", name, self, a, b, GetFocus());
    const UINT_PTR r = g_orig[I](self, a, b, c, d, e, f, g);
    t_depth = depth;
    Wh_Log(L"[probe] %*s< %s ret=%p", depth * 2, L"", name, (void*)r);
    return r;
}

template <int... I>
void Install(std::integer_sequence<int, I...>) {
    const wchar_t* modules[] = {L"shell32.dll", L"ExplorerFrame.dll", L"Windows.UI.FileExplorer.dll"};
    for (const wchar_t* module : modules) {
        HMODULE h = LoadLibraryExW(module, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!h) { Wh_Log(L"[probe] cannot load %s", module); continue; }
        WindhawkUtils::SYMBOL_HOOK hooks[kCount];
        int n = 0;
        ((_wcsicmp(kTargets[I].module, module) ? void()
            : void(hooks[n++] = {{kTargets[I].name}, (void**)&g_orig[I], (void*)&Hook<I>, true})), ...);
        if (!WindhawkUtils::HookSymbols(h, hooks, n)) Wh_Log(L"[probe] HookSymbols failed for %s", module);
    }
    for (int i = 0; i < kCount; ++i)
        if (!g_orig[i]) Wh_Log(L"[probe] not found: %s", kTargets[i].name);
}

BOOL Wh_ModInit() {
    Install(std::make_integer_sequence<int, kCount>{});
    Wh_Log(L"[probe] ready: %d functions", kCount);
    return TRUE;
}
