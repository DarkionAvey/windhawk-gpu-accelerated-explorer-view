# Explorer crash: null UI Automation array in the status button scan (1.2.4)

Status: **open**, cause found from the dump, fix not applied yet.

## What happened

- 2026-12-21 18:00:28, Explorer (PID 8484) crashed while the user pasted files
  from a zip file into a folder. Explorer restarted.
- The APU was throttled to 5 W at the time (deliberate, to expose timing and
  load bugs).
- Windows Application log: event 1000 (Application Error) at 18:00:28, and
  Windows Error Reporting events 1001 at 18:01:07 and 18:01:17. All three are
  APPCRASH with the same signature. No hang event (1002).
  - Faulting module: `local@gpu-accelerated-explorer-view_1.2.4_214426.dll`
    (path `C:\ProgramData\Windhawk\Engine\Mods\64\`), time stamp 0x6b27d96e.
  - Exception 0xc0000005 (access violation), fault offset 0xb1a48.
  - Explorer.EXE 10.0.26100.10248, report id 55be4f9e-962c-44d0-9904-7d9acfe4dd76.
- Dump: `C:\Users\rog\AppData\Local\CrashDumps\explorer.exe.8484.dmp` (51 MB,
  memory list stream, not a full dump). WER copy in
  `C:\ProgramData\Microsoft\Windows\WER\ReportArchive\AppCrash_Explorer.EXE_5bd83d60...`.
- Same window: several WER kernel reports `Kernel_141` (display driver timeout
  and recovery) and one `Kernel_193` in `C:\ProgramData\Microsoft\Windows\WER\ReportQueue`.
  Not shown to be related; likely the throttling, possibly the mod's GPU load.

## Dump analysis

No debugger was installed. The dump was read with a small minidump reader
(stream directory, exception stream, memory list, module list) and the DLL
offset was named with Visual Studio's `llvm-symbolizer`:

```
llvm-symbolizer --obj=<mod dll> --relative-address 0xb1a48
-> (anonymous namespace)::DirectoryWorkerProc(void*)   (no line info in the DLL)
```

Exception: thread 22968, code 0xc0000005 at mod+0xb1a48, read of address 0
(parameters 0x0 0x0).

Registers: rax=0 rcx=0 rdx=0 rbx=0x7f3534c0 rsp=0xa146e740 rbp=2 rsi=1
rdi=0x32445530 r8=0x114d0c0 r9=0x7fffffff r12=0x1fffffffffffffff r14=6
r15=0xe204ca00.

Code before and at the fault (`|` marks rip):

```
48 89 4c 24 20          mov [rsp+20h], rcx       ; 5th argument: &out (rsp+60h)
4c 89 f9                mov rcx, r15             ; this
ba 02 00 00 00          mov edx, 2               ; TreeScope_Children
ff d0                   call rax                 ; vtable call
89 84 24 50 0c 00 00    mov [rsp+0C50h], eax     ; hr
85 c0 / 0f 88 ...       test eax,eax / js        ; FAILED(hr) -> skip
c7 84 24 d0 00 00 00 00 mov dword [rsp+0D0h], 0  ; int count = 0
48 8b 4c 24 60          mov rcx, [rsp+60h]       ; out (null)
| 48 8b 01              mov rax, [rcx]           ; faults: reads the vtable of null
48 8d 94 24 d0 00 00 00 lea rdx, [rsp+0D0h]      ; &count
ff 50 18                call [rax+18h]           ; slot 3: get_Length
83 bc 24 d0 .. 00       cmp [rsp+0D0h], 0 / jle
```

So: a 4-argument COM method with `TreeScope_Children` succeeded, its out
array was null, and `get_Length` was called on it. The only matching call in
the source is in `ReadVirtualStatusButtons` (inlined into
`DirectoryWorkerProc`, Columns lane, the status bar button probe).

## Cause (1.2.4.cpp)

`ReadVirtualStatusButtons`, line 14929-14930:

```cpp
if(FAILED(found.result=node.element->FindAllBuildCache(TreeScope_Children,all.Get(),cache.Get(),&children))) continue;
int count=0; children->get_Length(&count);
```

UI Automation can return a success code with a null array, for example when
the element went away or its provider stopped answering mid-walk. A paste from
a zip shows a progress dialog and changes the status bar, and at 5 W the
accessibility calls are slow, which widens that window.

## Suggested fix

Null-check every out pointer in this loop (same class of bug, three places):

```cpp
// 14923
if(FAILED(found.result=automation->ElementFromHandle(host,&root)) || !root) continue;
// 14929
if(FAILED(found.result=node.element->FindAllBuildCache(TreeScope_Children,all.Get(),cache.Get(),&children)) || !children) continue;
// 14933
if(FAILED(children->GetElement(i,&child)) || !child || FAILED(child->get_CachedBoundingRectangle(&rect)) ||
```

Also check the rest of the mod's UI Automation and shell COM calls for the
same pattern (success with a null out pointer) before closing this item. A
regression test can substitute an `IUIAutomationElement` whose
`FindAllBuildCache` returns S_OK with a null array, and one whose `GetElement`
returns a null element, and check that the scan finishes without a crash.
