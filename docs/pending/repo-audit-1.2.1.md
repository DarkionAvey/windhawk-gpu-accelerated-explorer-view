<!-- ai-review sha=e11fe7617b4befbc5ce9a2cd770f68547d4e1244 -->



\### Submission review



\_Note: This review was done by Claude. Due to the amount of submissions, doing a fully manual review for each pull request is no longer feasible. Thank you for understanding.\_



Remember: The AI reviewer can be wrong - it may misread code, flag correct code as broken, or suggest changes that make things worse. Treat its findings as suggestions to verify, not instructions to follow blindly. You're responsible for the code you submit, so if a finding doesn't hold up, say so instead of changing working code to satisfy it.



Please address the following issues. The items in the collapsed sections are optional, so it's your call whether to address them.



\---



This update adds many hooks into shell32/windows.storage and several new features. A few things need attention before merge:



\*\*1. A queued Paste can paste stale clipboard contents\*\* (lines 39063–39071)



When the selection includes inline or Miller rows whose Shell IDs are still resolving, Ctrl+C/Ctrl+X is queued (39464–39475). A following Ctrl+V is queued behind it (56200–56206) so that it "never pastes what the clipboard held before". However, the replay loop runs the Paste whatever happened to the command before it:

\- `replay` drops a queued Copy/Cut if the selection changed (39027–39031). That is the ordinary flow: select items, Ctrl+C, click the target, Ctrl+V.

\- `InvokeInlineSelectionCommand` can fail, or re-queue the command because the IDs aren't settled yet. The next iteration's `cache.commands.clear()` then discards the re-queued command.



On a slow share, the Paste then copies whatever was on the clipboard before into the folder. After an earlier abandoned Cut, it \*moves\* those files. To fix:

\- Record whether each Copy/Cut actually ran, and drop every queued Paste that follows one that was dropped or failed.

\- If a command is re-queued, put it and all remaining commands back in order and stop.

\- Don't call `clear()` inside the loop.



\*\*2. Possible use-after-free of PIDLs handed to shell32 for "New" in Miller columns\*\* (55702–55759)



`NewMenuInitializeHook`, `TargetReadOnlyHook` and `NewItemSubCommandsCreateHook` replace shell32's folder argument with a mod-owned PIDL. The mod's own comment (55702–55704) says shell32 keeps that pointer after the call returns ("crashed in NewMenuExtIterator"). The copies are therefore kept in `ViewState::newMenuFolders` and `g\_millerNewFolder`. Those are freed when the overlay's `ViewState` is disposed, which happens when the tab closes and on every mod disable or update while the window stays open. If a shell32 object still holds the pointer at that point (for example a New list the window's command bar keeps), it reads freed memory and Explorer crashes.



Make the lifetime independent of the mod: confirm where shell32 keeps the pointer and give it a PIDL it owns or clones. If it really keeps the raw pointer, deliberately never free those clones (a few bytes per distinct folder) instead of freeing them on unload. The same question applies to `NewItemInvokeHook` (55150–55158), which passes a stack-owned PIDL through `t\_newMenuFolder`. Also, `newMenuFolders` grows without limit for each tab.



\*\*3. `HookSymbols` is called repeatedly for the same modules\*\* (55101, 55383, 55397, 55798, 56045, 56055, 56067, 56105)



Each new `Install\*` function calls `HookSymbolsReported`, and so `WindhawkUtils::HookSymbols`, on its own. All of them run from `Wh\_ModInit`, which adds up to 7 calls for shell32.dll and 2 for windows.storage.dll. Each extra call for a module invalidates that module's symbol cache, so symbols are resolved again on every Explorer start, on the main thread before the taskbar appears.



Collect each module's symbols into one array, call `HookSymbols` once per module, and then let each feature check its own slots. Entries whose feature must be all-or-nothing can be resolve-only (null hook) and then installed with `SetFunctionHook`, as `InstallFolderNewMenu` already does for `\_DoContextMenuPopup`. Alternatively, their hooks can pass through while the feature flag is off.



While merging, give the `CViewSettings` lookups separate slots for each module. Today, if shell32 has only one of the two symbols, the windows.storage pass resolves and hooks the one already found again, and overwrites its original pointer.



\*\*4. Persistent writes to Explorer's saved folder views\*\* (17777–17841)



Choosing Sort by or Group by in a Miller column's menu (`ApplyMillerArrangement`, 40203–40216, called from 40255 and 55923) queues a save. The names-lane worker writes it with `SHGetViewStatePropertyBag(..., SHGVSPB\_FOLDERNODEFAULTS)` (`SaveQueuedArrangements`, 14825–14837). The same function also runs when a tab stops, including during unload.

\- \*\*What is written:\*\* under HKCU `Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\Shell\\Bags\\<n>\\Shell\\{FolderType}`:

&#x20; - `Sort` (REG\_BINARY in a layout the mod rebuilds itself: a 16-byte header copied from the existing value or zeroed, then a count and SORTCOLUMN records)

&#x20; - `GroupView`

&#x20; - `GroupByKey:FMTID`

&#x20; - `GroupByKey:PID`

&#x20; - `GroupByDirection`



&#x20; A new Bags slot is created if the folder had none.

\- \*\*Not reverted:\*\* the folder keeps that sort and grouping in native Explorer after the mod is disabled or removed. The README and settings don't mention this.



Explorer writes the same data when the user sorts a folder in the native view. It is still a persistent change made by the mod, with a binary value Explorer didn't produce, so whether to accept it is the maintainer's call.



The alternative is to keep column arrangements in Windhawk storage (`Wh\_SetStringValue`, or a file under `Wh\_GetModStoragePath`) and apply them to the column from there, for example through the `CViewSettings::GetSortColumns`/`GetGroupByProperty` hooks the mod already installs. If you keep the write, please:

\- justify it in the PR;

\- make it opt-in;

\- state in the README which values are written and that they stay after the mod is disabled.



\*\*5. "New" is added to folder context menus everywhere, with no setting\*\* (55308–55342)



`DefViewPopupHook` wraps every CDefView item menu whose selection is a single file-system folder in `FolderNewMenu`, which appends the Shell's New submenu. Nothing checks for a GPU view. It applies to:

\- tabs showing the native view;

\- tabs where the user switched the GPU view off;

\- the desktop.



It isn't mentioned in the changelog, README or settings. Each such right-click also creates and initializes a `CLSID\_NewMenu`, which scans the ShellNew registrations. Limit it to GPU-managed views (for example `NativeViewTab(self)`) and/or put it behind a setting, and document it.



\*\*6. `t\_columnMenu` keeps a COM reference on Explorer's UI threads after unload\*\* (55427–55455)



This `thread\_local` holds `ComPtr<IUnknown> popup` (Explorer's menu object), a `SharedPidl` and strings. Only menu events clear it (`EndColumnMenu`, 55519). A Windows 11 column menu dismissed without running a command keeps its record "until the next menu request", and overlay disposal never clears it. Its destructor doesn't run on Explorer window threads that are still alive at unload, so each disable or update leaks the menu object and whatever it references. Keep this state in `ViewState` so it's released with the tab, or call `EndColumnMenu()` from the overlay's dispose path on its own thread.



<details><summary>Optional improvements</summary>

<p>



Minor polish — none of this affects users, so it's your call.



\- \*\*Missing-symbols dialog\*\* (54967–54999, called at 57675 and 57688):

&#x20; - \*\*When it appears:\*\* at every Explorer start if Log verbosity ≠ 0 and any optional symbol is missing on that build. That is exactly the setup the README asks users to use for bug reports. The `Wh\_Log` lines already list the missing symbols.

&#x20; - \*\*Unload race, if you keep it:\*\* `CloseMissingSymbolsDialog` posts `WM\_CLOSE` only to windows that already exist. If unload happens before the box is created, `Wh\_ModBeforeUninit` blocks until the user clicks OK. Instead, post and wait about 50 ms in a loop until the thread exits.

\- \*\*Custom logging switch\*\* (189–191, 290–300, 10779–10793): Windhawk already has a logging switch for each mod, so "Log verbosity" is a second switch users have to find. If you keep it, note that its description says "0: off, 1: everything", while the code and README also use levels 2 and 3.

\- \*\*`Windows.UI.FileExplorer.dll`\*\* (55801–55802): it is loaded in `Wh\_ModInit` of every explorer.exe, before any File Explorer window exists, and the reference is never released. Either store the handle and `FreeLibrary` it in `Wh\_ModUninit`, or apply that hook when the DLL loads (`LoadLibraryExW` hooked in kernelbase.dll).

\- \*\*`t\_inlineMenuViews`\*\* (55022): a `thread\_local std::vector` whose heap buffer is left behind on the UI threads at each unload. It could live in `ViewState`.

\- \*\*Dead code:\*\*

&#x20; - `RefreshThemeColor` (10165–10173) has no callers, and `\[\[maybe\_unused]]` hides the warning.

&#x20; - In `CancelDepartedIconJobs` (11548–11569), the branches after the new early return can no longer run.

&#x20; - `ContrastInk` (10126–10138) uses `GetRValue(ink)` for all three channels. That's harmless with black and white today, but wrong for any coloured ink.

\- \*\*Dangling references:\*\* many comments cite `docs/\*.md` and `tests/\*.wh.cpp` files that aren't in this repo (for example 26193, 26223, 55002, 55071, 55112). Inline the facts they rely on, or drop the references.

\- \*\*Unload waits on open menus:\*\* disabling the mod while a right-drop menu (42696–42748) or another modal menu inside a hook is open makes unload wait until the user closes it. You could cancel such menus on each UI thread (`EndMenu` / `WM\_CANCELMODE`) before draining.

\- \*\*README:\*\* the feature list doesn't mention Miller columns, expandable folders or right-drag, which are now on by default.



</p>

</details>





