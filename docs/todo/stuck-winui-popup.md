# Stuck Windows 11 popup takes the clicks at the top of the view

Blocked. Reported with 1.2.1. Log:
`logs/stuck-popup-no-clicks.txt` (starts after the popup appeared).

The log: every click in the upper part of the
view lands on `hit=0000000001480888/Microsoft.UI.Content.PopupWindowSiteBridge`
(TraceViewInputRoute `pointer-focus ... hit=`), messages go to an
`MITMessageOnlyWindowClass` window on thread 16000; clicks lower down
(screen y=892) reach the overlay normally. Live inspection of that HWND:
visible, draws nothing, rect 190,70-1058,471, process 8632 (explorer),
thread 11016 (the Explorer window's thread), exstyle 0x08200000
(WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP), owner = the CabinetWClass
frame. It is a Windows 11 XAML popup host (new context menu / flyout) that
was hidden visually but left shown. User thinks it followed a right-click;
Esc does not remove it. The log starts after it appeared, so the origin is
not captured.

Suspects (mod involvement unproven):
- The mod's handling of Windows 11's menu for columns/inline items:
  `InvokeMenuPresenterHook` (line 55957), `EndColumnMenu` (55519),
  `ColumnMenuViewFolder` (55588), the presenter returning while the menu is
  still shown (audit #4, test `miller-column-menu-window`).
- The selection bridge feeding the menu (`DefViewSelectionMenuHook`,
  `DefViewGetItemsHook`, `ViewItemsHook`).
Needed: a log that starts before the right-click that leaves it, and whether
it was on an inline child / Miller column / plain row. Also check whether
native Explorer (mod disabled) ever leaves this popup.

## Related

- 1.2.2 changed the same menu code: open menus are cancelled at unload, the
  column menu is released with its tab, and the item menu that DefView holds
  is released through `CDefView::CleanupAfterContextMenu` when a tab ends.
  Why DefView did not see the menu's dismissal in the unload hang is not
  known; it may be the same cause. Test again on 1.2.3 before investigating.
- Line numbers above refer to 1.2.1; search the symbol names.
