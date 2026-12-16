# Recover from background worker failures

Deferred since 1.1.40 (decision D3 in 1.2.2). Found while fixing audit claim
#11 in 1.1.39, which covers only the folder-expand path: when no lane can
start, the folder stays closed and the next click tries again.

## 1. Opening a folder when a lane cannot start

`RequestDirectory` (the `EnsureDirectoryFolderIdentity || EnsureDirectoryWorker
|| StartTabWorker(layout)` branch) calls `ShowNativeAfterWorkerFailure`: that
navigation shows Explorer's own view, and the next navigation tries again.
Keep this (it never shows an empty view), but check that a temporary
`CreateThread` failure does not leave the tab native longer than that one
folder, and that returning to the folder with the mod's view toggle retries.

## 2. A stopped tab background never recovers

`TabBackground::Stop` runs when a C++ exception (in practice `std::bad_alloc`)
escapes a lane thread (`TabWorkerEntry`, `TabPoolEntry`), or when the
presenter cannot start COM. It posts `kMsgWorkerFailed`, which calls
`SetActive(false)`. The tab's `TabBackground` is made only with its
`ViewState`, so every later folder in that tab stays in Explorer's view
until the tab closes, without a notice.

Proposed: hand the stopped background to the lifetime regulator (it already
retires stopped groups), make a new `TabBackground` for the tab, and list the
current folder again on its next activation or navigation. Recover at most
once per navigation, so low memory cannot cause a loop; a second failure
stays native until the next navigation. Check cancellation generations,
callback draining and DLL-unload order. Test through the real `Stop()` path.
