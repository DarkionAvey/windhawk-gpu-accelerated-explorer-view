# Probe: what decides the command bar's New (1.1.39)

Tool: `tools/explorer-new-button-trace.wh.cpp` (Windhawk mod "Explorer New button tracer").

## Result (confirmed with a fixed substitute folder, GPU mod off)

The command bar's New, whose list Windows 11's menu also shows, takes column 0's folder as an argument in two places in shell32:

- **Enabled state:** `CNewItemCommand::GetState` → `IUnknown_GetCommandTargetFromSite(site, &target)` → `IsIDListFolderTargetReadOnly(target)`. This PC's target is read-only, so New is disabled. With the substitute folder passed to `IsIDListFolderTargetReadOnly`, New is enabled at This PC (`readOnly=0`, `state=0x0`).
- **List:** `CNewItemCommand::EnumSubCommands` → `CEnumNewItemSubCommands::s_CreateInstance(folder, …)` → `CNewMenu::Initialize(folder)`. With the substitute folder, a restricted folder (Users) shows all items.

Not deciding (substituted, without effect on the state): `CanDoNewFolderInFolder`, `DoesTopViewSupportNewFolders`. `_CanNewFolder` returns 0 in every folder.

Measured signatures:

- `bool IsIDListFolderTargetReadOnly(PCIDLIST_ABSOLUTE)`
- `long IUnknown_GetCommandTargetFromSite(IUnknown*, PIDLIST_ABSOLUTE*)`
- `static long CEnumNewItemSubCommands::s_CreateInstance(PCIDLIST_ABSOLUTE, REFIID, void**)`

## Open for the fix

- Where to substitute: the two arguments above, or once at `IUnknown_GetCommandTargetFromSite`, which the list path may not use (the list gets its folder separately). That function may also serve other commands (Paste and others): to be traced before it is used.
- Why the first mod attempt (hooks on `CanDoNewFolderInFolder` and `s_CreateInstance`) did not work is not known. Its state hook was on a function that does not decide the state. Its list hook was on the right function, so its tab and column matching failed or the list was cached; logs are needed.

## Use

1. Install the tool as a local mod, turn on debug logging.
2. Setting "Substitute folder": a folder that all New calls get instead (empty: trace only).
3. Save the `[NewTracer]` lines. `STATE`, `SUBSTITUTE` and `INSIDE` lines carry the results.

## Call-stack trace (what starts a New evaluation)

The mod's SelectionChanged notice (DShellFolderViewEvents) reached a listener
but Explorer did not evaluate New again. The probe now logs the call stack of
each `CNewItemCommand::GetState` and `CEnumNewItemSubCommands::s_CreateInstance`
call (STACK lines). Capture with the GPU mod off: in a normal folder, click
between items and empty space so that New is evaluated again.

### Result (log-1208, GPU mod off)

- New is evaluated only on navigation. Three navigations gave, each time,
  two `CNewItemCommand::GetState` calls and one list build. Clicks on items
  and empty space (many input markers) gave none.
- State stacks: `CommandBarViewAdapter::UpdateCommands` →
  `FileExplorerCommandSource::HandleInvalidateMessage(InvalidateReason, CmdSet)`
  → `FileExplorerMenuItem::CalculateMembers` → `RegDataDrivenCommand::GetState`.
  `UpdateCommands` is called from `CommandBarViewAdapter::SetNavigationState`
  (`CExplorerFrame::FireNavigationStateChangedEvent`) and
  `CommandBarViewAdapter::OnBrowserNavigated` (`CShellBrowser::_NavigateRibbon`).
- List stack: built right after navigation from FileExplorerExtensions.dll
  (XAML), through `RegDataDrivenCommand::EnumSubCommands`.
- So SelectionChanged cannot refresh New: the command bar evaluates New only
  for a navigation. The mod's notice on a column change was the wrong event.

### Re-trigger test (log-1208, second run)

- F9, `CommandBarViewAdapter::OnBrowserNavigated` on the kept adapter, makes
  the command bar evaluate New again (GetState and the list) without a
  navigation. F8, `SetNavigationState` with the same state, does not.
- The substitute was empty in this run: a settings change reloads the probe,
  and only a new navigation asks again. F7 now toggles the substitute at run
  time (the setting's folder, else Downloads), so F7 then F9 tests both.

### F7 + F9 (log-1208, third run)

- With the substitute on (F7), F9 made Explorer compute New as enabled
  (`readOnly=0`, `state=0x0`) and build the Downloads list. The button showed
  it only after an item was selected; selection clicks cause no evaluation.
- So F9 computes the state but the command bar shows it at its next
  selection change. F6 now sends the view's SelectionChanged
  (DShellFolderViewEvents) to its listeners, as the mod's notice does, to
  test F9 then F6 as the pair the mod would use.

### F7 + F9 (log-1208, fourth run): confirmed

- F7 then F9: `IsIDListFolderTargetReadOnly` got Downloads, New `state=0x0`,
  and the button became enabled with no selection change.
- F7 again then F9: This PC, `state=0x1`, and the button greyed out again.
- F6 was not needed (no F6 line was logged). Calling
  `CommandBarViewAdapter::OnBrowserNavigated` on the window's adapter is the
  re-trigger the mod needs when the Miller column in use changes.

### Right-click and invoke paths (log-1208, 12:13, GPU mod + probe)

- Right-click in a Miller column: the window thread evaluates New with the
  column's folder (`source=menu`, enabled). Windows 11's menu then fetches
  New again on a thread-pool thread (`ContextMenuPresenter::
  FetchDetailsForSubCommandAsync`), where the mod finds no tab
  (`overlays=0`): This PC passes through and New is greyed out.
- Command-bar item: `CNewItemSubCommand::Invoke` → `CreateAndInitializeNewMenu`
  → `IUnknown_GetCommandTargetFromSite(site)` gives This PC →
  `CNewMenu::InvokeCommand` fails (0x80270000).
- `IUnknown_GetCommandTargetFromSite` feeds state, list and invoke on all
  threads, and the menu's site is the same object on both threads.
- F5 in the probe substitutes only that target (all threads), to confirm it
  alone fixes the menu's New and the invoke before the mod uses it.
