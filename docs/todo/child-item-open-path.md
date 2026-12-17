# Opening items in expanded folders and Miller columns

Reported on 2026-12-17: a picture opened from an expanded folder (Details) or
from a Miller column past the first does not show the folder's other pictures
in Photos. Opened from the open folder's own rows, it does.

This was never covered by the earlier Photos fix, which routes the open
folder's own rows through Explorer's view. Child rows have their own open
paths, and there are two of them.

## Open paths (1.2.4)

| Where | Path | Photos sees siblings |
|---|---|---|
| Open folder's own rows (every view, Miller's first column) | `Open` checks the native selection, then `IFolderView::InvokeVerbOnSelection` on Explorer's view (`FinishEarlyOpen` for folders, the deferred `VK_RETURN` key for files) | yes |
| Inline child row, one file (double-click, Enter) | `OpenInlineTreeRow`: `ShellExecuteExW` with `SEE_MASK_INVOKEIDLIST` on the absolute PIDL, no view. Called from `Open` and from the `WM_LBUTTONDBLCLK` child-row branch. | no |
| Inline child row, one folder | `OpenInlineTreeRow`: `IShellBrowser::BrowseObject` | n/a |
| Miller column past the first, several items, a mixed selection | `InvokeInlineSelectionCommand(nullptr)` → `InlineSelectionMenu` (parent folder's `GetUIObjectOf`, or `SHCreateDefaultContextMenu` on the desktop for items from several folders) → `InvokeShellMenuVerb` with `CMF_DEFAULTONLY`; `InlineMenuInvocation` sets the site to the tab's `IShellBrowser` | no |
| Middle-click on a child folder | the same menu path with `"opennewtab"` | n/a |

Explorer's view holds only the open folder's items, so neither child path can
go through it. Both start the file without that file's own folder view, which
is the likely source of the sibling list (unverified). Merging the two child
paths into one is needed anyway, but on its own it is not expected to fix
Photos: the Miller path already uses the menu and a site and fails too.

## Plan

1. Read-only probe in `tests/` with a private picture fixture. Open one
   picture by (a) `ShellExecuteExW`, (b) its Shell menu sited on the tab's
   browser, (c) its Shell menu sited on an object that offers `SID_SFolderView`
   for the picture's own folder. Record what Windows passes to the started
   app, to find the mechanism that carries the neighbouring files. Findings go
   to `docs/probes/shell/`.
2. One open entry point for every row, shared with `Open`: Explorer's view
   for its own rows, the mechanism found in step 1 for child rows. Remove the
   `ShellExecuteExW` branch of `OpenInlineTreeRow`; folders keep
   `BrowseObject`.
3. Regression from the probe's observable (no manufactured activation).
