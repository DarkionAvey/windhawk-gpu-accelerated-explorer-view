# Hosting Explorer's context menu over a hidden native view

Findings from the 0.9.287–0.9.301 investigations (Windows 11 26100,
shell32 10.0.26100.9278 public symbols, private ExplorerBrowser probes and
live mouse checks, October 2026). They explain why the mod forwards
`WM_CONTEXTMENU` instead of building menus itself.

## Opening the menu

- `GetUIObjectOf` + `TrackPopupMenuEx` bypasses Explorer's modern presenter
  and loses the native View/Sort by/Group by commands.
- `IContextMenuSite::DoContextMenuPopup` rejects an invisible view (and is
  documented as unavailable since Windows Server 2003).
- Calling DefView's later selection/background callbacks skips the
  input-origin setup: mouse clicks then show keyboard keytips.
- `CDefView::_OnContextMenu` validates a mouse point against its native list
  window, records the origin, then enters the list control's menu operation.
  The keyboard sentinel (-1,-1) skips the geometry check. A zero-size native
  viewport therefore allows keyboard menus and rejects mouse points.
- Working contract: let `DefWindowProc` generate `WM_CONTEXTMENU` and forward
  it to the active native Shell view. Native presentation children keep real
  geometry while the content host stays hidden. Explorer owns selection,
  presentation, extensions, Show more options and command execution.

## Selection feedback while the menu is open

- The Windows 11 (WinUI) menu returns from `WM_CONTEXTMENU` while its owned
  popup stays visible. Windows reports no Win32 menu-loop flags for it, so the
  classic menu-loop lifetime cannot describe both presenters.
- Focus moves to a separate `InputSiteWindowClass` host. On a second
  consecutive right-click, `WM_CONTEXTMENU` returns with frame focus first;
  Explorer transfers focus to the WinUI input host and shows the replacement
  popup later. Binding feedback at return time captures the wrong window.
- Working contract: feedback stays pending until the invocation has a visible
  enabled popup owned by the foreground frame (`GetWindow(GW_ENABLEDPOPUP)`)
  and delegated focus. Existing focus/visibility events complete it; no
  timeouts or WinUI class names.

## Where the chosen command goes

- The native menu sends View, Sort by and Group by as `WM_COMMAND` directly to
  `SHELLDLL_DefView`, not to the frame. The presenter can execute the choice
  after `WM_CONTEXTMENU` has returned.
- Refresh fires `EnumDone` on the folder automation object even when names,
  sizes and dates are unchanged; detail caches must be invalidated on it.
- Tests discover command offsets by canonical verb and `IColumnManager`
  labels and call `IContextMenu::InvokeCommand`; Windows itself delivers the
  command to DefView.

## Limits of the evidence

The private-desktop popup comparisons exercise classic popups, not live WinUI
presentation. An isolated This PC ExplorerBrowser could not return its first
native item with suppression disabled; real Explorer was used for This PC.
