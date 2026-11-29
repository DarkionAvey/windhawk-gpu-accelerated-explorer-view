# Process isolation is required: mod globals, COM apartments, fixture hooks and
# frame/background shutdown cannot be shared between concurrently running tests.

# Console color for a result: green passes, red failures, yellow pending.
function Write-StatusHost([string]$Text, [string]$Status) {
    $color = switch ($Status) { 'Pass' { 'Green' } 'Fail' { 'Red' } 'Pending' { 'Yellow' } default { $null } }
    if ($color) { Write-Host $Text -ForegroundColor $color } else { Write-Host $Text }
}

# Default parallelism for this machine: physical cores (all sockets) less four,
# left to Explorer, DWM and the GPU driver that every UI test shares, and at
# least two. Logical processors are not used: SMT siblings share the execution
# units these GPU/UI tests saturate. -Jobs N overrides it.
function Get-RegressionJobCount {
    $cores = 0
    try {
        $cores = [int](@(Get-CimInstance -ClassName Win32_Processor -ErrorAction Stop |
            Measure-Object -Property NumberOfCores -Sum).Sum)
    } catch {}
    if ($cores -lt 1) { $cores = [Math]::Max(1, [int][Math]::Floor([Environment]::ProcessorCount / 2)) }
    [Math]::Min(32, [Math]::Max(2, $cores - 4))
}
function ConvertTo-ProcessArgument([string]$Value) {
    # Windows argv quoting, with no command shell or expression evaluation.
    '"' + [regex]::Replace([regex]::Replace($Value, '(\\*)"', '$1$1\"'), '(\\+)$', '$1$1') + '"'
}

function Assert-RegressionExecutionContext {
    if (!('RegressionExecutionToken' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
public static class RegressionExecutionToken {
    [DllImport("advapi32.dll", SetLastError=true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool IsTokenRestricted(IntPtr token);
    [DllImport("advapi32.dll", SetLastError=true)]
    static extern bool GetTokenInformation(IntPtr token, int kind, out int value, int size, out int needed);
    public static bool IsAppContainer(IntPtr token) {
        int value, needed;
        if (!GetTokenInformation(token, 29, out value, sizeof(int), out needed))
            throw new Win32Exception(Marshal.GetLastWin32Error());
        return value != 0;
    }
}
'@
    }
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    try {
        if ([RegressionExecutionToken]::IsTokenRestricted($identity.Token) -or
            [RegressionExecutionToken]::IsAppContainer($identity.Token)) {
            throw 'PENDING: restricted Windows execution token detected. Run build.bat from an ordinary terminal, or request an unrestricted rerun from the execution host. The build cannot remove its own sandbox restrictions.'
        }
    } finally { $identity.Dispose() }
}

function New-RegressionResultDirectory([string]$Path) {
    if (Test-Path -LiteralPath $Path) {
        if (!(Test-Path -LiteralPath $Path -PathType Container) -or
            @(Get-ChildItem -LiteralPath $Path -Force | Select-Object -First 1).Count) {
            throw "Use a fresh, empty result directory to preserve earlier evidence: $Path"
        }
    }
    $null = New-Item -ItemType Directory -Path $Path -Force
}

# Runtime policy only. Compiler failures never enter this gate. One attempt per
# test. Diagnostic mode collects ordinary failures through the end of the run.
# Tests are deterministic, so the default limit is two minutes, not a buffer.
function Invoke-RegressionGate {
    param(
        [Parameter(Mandatory=$true)][object[]]$Tasks,
        [Parameter(Mandatory=$true)][string]$OutputDirectory,
        [ValidateRange(1,32)][int]$Jobs = 1,
        [ValidateRange(1,120)][int]$TimeoutSeconds = 120, # Fixed per-test ceiling; never raised.
        [switch]$ObserveInterference,
        [switch]$Diagnostic,
        [scriptblock]$ProgressAction
    )
    $results = @(Invoke-RegressionTasks -Tasks $Tasks -OutputDirectory $OutputDirectory -Jobs $Jobs `
        -Phase regression -TimeoutSeconds $TimeoutSeconds -CollectResults -StopOnFailure:(!$Diagnostic) -ObserveInterference:$ObserveInterference -ProgressAction $ProgressAction)
    if ($Diagnostic) {
        foreach ($result in $results | Where-Object Status -eq Pass) {
            foreach ($log in @($result.Stdout,$result.Stderr)) {
                if ($log -and (Test-Path -LiteralPath $log)) { Remove-Item -LiteralPath $log }
            }
        }
    }
    $summary = foreach ($task in $Tasks) {
        $result = $results | Where-Object Name -eq $task.Name | Select-Object -First 1
        [pscustomobject]@{ Name=$task.Name; Status=$(if ($result) { $result.Status } else { 'Pending' })
            Seconds=$(if ($result) { [Math]::Round($result.Seconds,2) } else { 0 })
            Reason=$(if ($result) { $result.Reason } else { 'Not started' }) }
    }
    $results | Export-Csv -LiteralPath (Join-Path $OutputDirectory 'regression-attempts.csv') -NoTypeInformation
    $summary | Export-Csv -LiteralPath (Join-Path $OutputDirectory 'regression-summary.csv') -NoTypeInformation
    $failedTests = @($summary | Where-Object Status -eq Fail)
    $pendingTests = @($summary | Where-Object Status -eq Pending)
    $status = if ($failedTests.Count) { 'Fail' } elseif ($pendingTests.Count) { 'Pending' } else { 'Pass' }
    $report = [pscustomobject]@{ Status=$status; Diagnostic=[bool]$Diagnostic; Failed=$failedTests.Count; Pending=$pendingTests.Count
        Passed=@($summary | Where-Object Status -eq Pass).Count; Tests=@($summary); Attempts=$results }
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $OutputDirectory 'regression-report.json') -Encoding UTF8
    $table = ($summary | Where-Object Status -ne Pass | Format-Table Name,Status,Seconds,Reason -AutoSize | Out-String).TrimEnd()
    if ($table) { Write-StatusHost $table $status }
    Write-StatusHost "RESULT: $status ($($report.Passed) passed, $($report.Failed) failed, $($report.Pending) pending or cancelled). Reports: $OutputDirectory" $status
    if ($status -ne 'Pass') {
        throw "$($status.ToUpperInvariant()): regression gate; failed: $($failedTests.Name -join ', '); pending: $($pendingTests.Name -join ', '). Reports: $OutputDirectory"
    }
}

# Fail fast on a machine that would invalidate every result: start a short-lived
# private probe and look for an injected mod engine before anything is compiled
# or run. The in-run observation remains as a backstop.
function Assert-ShellHookRegistration {
    # Explorer's in-place rename (CInplaceRename::_HookMouse) registers a
    # thread WH_MOUSE hook backed by explorerframe.dll and ends the edit when
    # that fails. When the session cannot register DLL-backed hooks, rename
    # fails in Explorer itself and every rename result would be meaningless.
    if (!('RegressionShellHook' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class RegressionShellHook {
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern IntPtr LoadLibraryW(string name);
    [DllImport("kernel32.dll", SetLastError=true)] static extern bool FreeLibrary(IntPtr module);
    [DllImport("kernel32.dll", CharSet=CharSet.Ansi, SetLastError=true)] static extern IntPtr GetProcAddress(IntPtr module, string name);
    [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
    [DllImport("user32.dll", SetLastError=true)] static extern IntPtr SetWindowsHookExW(int id, IntPtr proc, IntPtr module, uint thread);
    [DllImport("user32.dll", SetLastError=true)] static extern bool UnhookWindowsHookEx(IntPtr hook);
    // Returns 0 when the hook registers, otherwise the Win32 error.
    public static int Probe() {
        IntPtr module = LoadLibraryW("explorerframe.dll");
        if (module == IntPtr.Zero) return Marshal.GetLastWin32Error();
        try {
            // Registered and removed at once on this thread, which owns no
            // windows, so the procedure is never called.
            IntPtr proc = GetProcAddress(module, "DllCanUnloadNow");
            if (proc == IntPtr.Zero) return Marshal.GetLastWin32Error();
            IntPtr hook = SetWindowsHookExW(7 /* WH_MOUSE */, proc, module, GetCurrentThreadId());
            if (hook == IntPtr.Zero) return Marshal.GetLastWin32Error();
            UnhookWindowsHookEx(hook);
            return 0;
        } finally { FreeLibrary(module); }
    }
}
'@
    }
    $code = [RegressionShellHook]::Probe()
    if ($code) {
        $reason = [ComponentModel.Win32Exception]::new($code).Message
        throw ("PENDING: Windows cannot register DLL-backed window hooks in this session (SetWindowsHookExW with explorerframe.dll: $code, $reason). " +
            "Explorer's own rename is broken until this clears, so nothing was compiled or run. Sign out or restart Windows, then rerun.")
    }
}

function Assert-NoModuleInjection {
    $shell = Join-Path $PSHOME 'powershell.exe'
    if (!(Test-Path -LiteralPath $shell)) { $shell = Join-Path $PSHOME 'pwsh.exe' }
    $info = [Diagnostics.ProcessStartInfo]::new($shell, '-NoLogo -NoProfile -NonInteractive -Command Start-Sleep -Seconds 3')
    $info.UseShellExecute = $false; $info.CreateNoWindow = $true
    $probe = [Diagnostics.Process]::Start($info)
    $modules = @()
    try {
        $clock = [Diagnostics.Stopwatch]::StartNew()
        while (!$probe.HasExited -and $clock.Elapsed.TotalSeconds -lt 5) {
            $modules = @($modules + @(Get-TestInterference $probe) | Select-Object -Unique)
            if ($modules.Count) { break }
            Start-Sleep -Milliseconds 100
        }
    } finally {
        if (!$probe.HasExited) { $probe.Kill(); $null = $probe.WaitForExit(5000) }
        $probe.Dispose()
    }
    if ($modules.Count) {
        throw ("PENDING: Windhawk (or another mod engine) injects into new processes on this machine: $($modules -join '; '). " +
            'Test results would be invalid, so nothing was compiled or run. Exclude the regression executables and PowerShell from Windhawk (or pause it), then rerun.')
    }
}

function Get-ExitDescription([int]$Code) {
    $known = @{
        0xC0000005 = 'access violation'; 0xC0000409 = 'fail-fast/stack buffer overrun';
        0xC00000FD = 'stack overflow'; 0xC0000374 = 'heap corruption'; 0xC000001D = 'illegal instruction';
        0xC0000094 = 'integer divide by zero'; 0xC0000420 = 'assertion failure'; 0x80000003 = 'breakpoint'
    }
    $unsigned = [uint32]([int64]$Code -band 0xFFFFFFFFL) # Unsuffixed 0xFFFFFFFF is Int32 -1.
    if ($known.ContainsKey([int64]$unsigned)) { return ('0x{0:X8} {1}' -f $unsigned, $known[[int64]$unsigned]) }
    if ($Code -eq 3) { return 'abort' }
    "$Code"
}

# Positive evidence only: an installed/running Windhawk service does not mean
# that a private test executable was injected. Observation is best effort.
function Get-TestInterference([Diagnostics.Process]$Process) {
    try {
        # Modules cannot be sampled after exit. Windows retries that query,
        # stalling collection for every completed peer at high concurrency.
        if ($Process.HasExited) { return @() }
        $Process.Refresh()
        @($Process.Modules | Where-Object {
            $_.ModuleName -match '^(windhawk(?:[._-].*)?|local@.*)\.dll$'
        } | ForEach-Object { $_.FileName })
    } catch { } # A short-lived process can exit while its modules are enumerated.
}

function Stop-RegressionProcess([Diagnostics.Process]$Process, [int]$CleanupTimeoutSeconds) {
    if ($Process.HasExited) { return $true }
    # taskkill includes descendants. Bound the helper itself as well as the
    # child: restricted execution hosts can prevent either operation.
    $killer = [Diagnostics.Process]::new()
    try {
        $killer.StartInfo = [Diagnostics.ProcessStartInfo]::new()
        $killer.StartInfo.FileName = Join-Path $env:SystemRoot 'System32\taskkill.exe'
        $killer.StartInfo.Arguments = "/PID $($Process.Id) /T /F"
        $killer.StartInfo.UseShellExecute = $false
        $killer.StartInfo.CreateNoWindow = $true
        $killer.StartInfo.RedirectStandardOutput = $true
        $killer.StartInfo.RedirectStandardError = $true
        if ($killer.Start()) {
            $out = $killer.StandardOutput.ReadToEndAsync()
            $err = $killer.StandardError.ReadToEndAsync()
            if (!$killer.WaitForExit($CleanupTimeoutSeconds*1000)) {
                try { $killer.Kill() } catch { }
            }
        }
    } catch { } finally { $killer.Dispose() }
    if (!$Process.HasExited) { try { $Process.Kill() } catch { } }
    $Process.WaitForExit($CleanupTimeoutSeconds*1000)
}

# Physical memory for memory-heavy tasks (compilers). Admission keeps a
# reserve free for the user so the system never starts paging: a task starts
# only when free memory, less the reserve and the growth still expected from
# running tasks, covers its own peak. Peaks are measured per task on this
# machine and remembered for the next run.
function Initialize-RegressionMemory {
    if ('RegressionMemory' -as [type]) { return }
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class RegressionMemory {
    [StructLayout(LayoutKind.Sequential)]
    struct MemoryStatus { public uint Length, Load; public ulong TotalPhys, AvailPhys, TotalPage, AvailPage, TotalVirtual, AvailVirtual, AvailExtended; }
    [StructLayout(LayoutKind.Sequential)]
    struct BasicLimit { public long PerProcessTime, PerJobTime; public uint Flags; public UIntPtr MinWs, MaxWs; public uint ActiveProcesses;
        public UIntPtr Affinity; public uint PriorityClass, SchedulingClass; }
    [StructLayout(LayoutKind.Sequential)]
    struct IoCounters { public ulong ReadOps, WriteOps, OtherOps, ReadBytes, WriteBytes, OtherBytes; }
    [StructLayout(LayoutKind.Sequential)]
    struct ExtendedLimit { public BasicLimit Basic; public IoCounters Io; public UIntPtr ProcessMemory, JobMemory, PeakProcessMemory, PeakJobMemory; }
    [DllImport("kernel32.dll", SetLastError=true)] static extern bool GlobalMemoryStatusEx(ref MemoryStatus status);
    [DllImport("kernel32.dll", SetLastError=true)] static extern IntPtr CreateJobObjectW(IntPtr attributes, IntPtr name);
    [DllImport("kernel32.dll", SetLastError=true)] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("kernel32.dll", SetLastError=true)] static extern bool QueryInformationJobObject(IntPtr job, int infoClass,
        out ExtendedLimit info, uint length, IntPtr returned);
    [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr handle);
    public static long Available() {
        var status = new MemoryStatus(); status.Length = (uint)Marshal.SizeOf(typeof(MemoryStatus));
        return GlobalMemoryStatusEx(ref status) ? (long)status.AvailPhys : 0;
    }
    // A job per task: the compiler driver starts the real compiler as a child,
    // so only the whole process tree's memory is meaningful.
    public static IntPtr Track(IntPtr process) {
        IntPtr job = CreateJobObjectW(IntPtr.Zero, IntPtr.Zero);
        if (job != IntPtr.Zero && !AssignProcessToJobObject(job, process)) { CloseHandle(job); job = IntPtr.Zero; }
        return job;
    }
    // Highest memory the tree has committed so far (stays valid after exit).
    public static long Peak(IntPtr job) {
        ExtendedLimit info;
        if (job == IntPtr.Zero || !QueryInformationJobObject(job, 9, out info, (uint)Marshal.SizeOf(typeof(ExtendedLimit)), IntPtr.Zero)) return 0;
        return (long)info.PeakJobMemory.ToUInt64();
    }
}
'@
}
function Get-RegressionPeakCache([string]$Path) {
    $cache = @{}
    if ($Path -and (Test-Path -LiteralPath $Path)) {
        try { (Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json).PSObject.Properties | ForEach-Object { $cache[$_.Name] = [long]$_.Value } } catch {}
    }
    $cache
}
# Runs every task whose Serial flag is false with up to -Jobs processes, then
# runs Serial tasks one at a time with nothing else running. Without
# -StopOnFailure all tasks run even
# after a failure and every failure is reported together at the end. With
# it, the first failure cancels running tests and starts no others.
function Invoke-RegressionTasks {
    param(
        [Parameter(Mandatory=$true)][object[]]$Tasks,
        [Parameter(Mandatory=$true)][string]$OutputDirectory,
        [ValidateRange(1,32)][int]$Jobs = 1,
        [ValidatePattern('^[a-z0-9-]+$')][string]$Phase = 'tasks',
        # Compilers use this generic runner too; tests reach it only through
        # Invoke-RegressionGate, whose per-test ceiling is fixed at 120 s.
        [ValidateRange(1,86400)][int]$TimeoutSeconds = 1800,
        [ValidateRange(1,60)][int]$CleanupTimeoutSeconds = 10,
        [switch]$ObserveInterference,
        [switch]$CollectResults,
        [switch]$StopOnFailure,
        # Memory-heavy phases (compilers): admit a task only while free
        # physical memory, less this reserve for the user, covers it (see
        # Initialize-RegressionMemory). Zero disables the check.
        [long]$MemoryReserveBytes = 0,
        # Measured peaks per task name on this machine (JSON), read and updated.
        [string]$PeakCachePath,
        [scriptblock]$ProgressAction
    )
    $names = @{}
    foreach ($task in $Tasks) {
        if ($task.Name -notmatch '^[a-z0-9-]+$' -or $names.ContainsKey($task.Name)) {
            throw "Invalid or duplicate task name: $($task.Name)"
        }
        $names[$task.Name] = $true
    }
    $pending = [Collections.Generic.Queue[object]]::new()
    foreach ($task in @($Tasks | Where-Object { !$_.Serial }) + @($Tasks | Where-Object { $_.Serial })) {
        $pending.Enqueue($task)
    }
    $running = [Collections.Generic.List[object]]::new()
    $results = [Collections.Generic.List[object]]::new()
    $batchClock = [Diagnostics.Stopwatch]::StartNew()
    $startFailure = $null
    $stopFailure = $null # First failed test under -StopOnFailure.
    $startedCount = 0
    $peaks = @{}
    if ($MemoryReserveBytes -gt 0) { Initialize-RegressionMemory; $peaks = Get-RegressionPeakCache $PeakCachePath }
    # An unmeasured task is assumed as heavy as the heaviest known one
    # (4 GB before anything was measured).
    $defaultPeak = [long]4GB
    if ($peaks.Count) { $defaultPeak = [long]($peaks.Values | Measure-Object -Maximum).Maximum }
    $memoryWaitNoted = $false
    try {
        while ($pending.Count -or $running.Count) {
            while (!$startFailure -and !$stopFailure -and $pending.Count -and $running.Count -lt $Jobs) {
                # A serial task waits for every parallel task and runs alone.
                if ($pending.Peek().Serial -and $running.Count) { break }
                if ($running.Count -and $running[0].Task.Serial) { break }
                if ($MemoryReserveBytes -gt 0 -and $running.Count) {
                    $need = if ($peaks.ContainsKey($pending.Peek().Name)) { $peaks[$pending.Peek().Name] } else { $defaultPeak }
                    # Growth still to come from running tasks: their expected
                    # peak less what they hold now.
                    $growth = [long]0
                    foreach ($other in $running) {

                        $current = [RegressionMemory]::Peak($other.Job)
                        $growth += [Math]::Max([long]0, $other.ExpectedPeak - $current)
                    }
                    if ([RegressionMemory]::Available() - $MemoryReserveBytes - $growth -lt $need) {
                        if (!$memoryWaitNoted) {
                            Write-Host ('MEMORY: {0} waits for free memory ({1:N1} GB free, {2:N1} GB reserved for you)' -f
                                $pending.Peek().Name, ([RegressionMemory]::Available()/1GB), ($MemoryReserveBytes/1GB))
                            $memoryWaitNoted = $true
                        }
                        break
                    }
                }
                $task = $pending.Dequeue()
                ++$startedCount
                if ($ProgressAction) { & $ProgressAction "[$Phase $startedCount/$($Tasks.Count)] $($task.Name)" }
                if ($task.Serial) { Write-Host "SERIAL: $($task.Name) (no other test running)" }
                $process = [Diagnostics.Process]::new()
                $process.StartInfo = [Diagnostics.ProcessStartInfo]::new()
                $process.StartInfo.FileName = $task.FilePath
                $process.StartInfo.Arguments = (@($task.Arguments | ForEach-Object {
                    ConvertTo-ProcessArgument ([string]$_)
                }) -join ' ')
                $process.StartInfo.WorkingDirectory = $OutputDirectory
                $process.StartInfo.UseShellExecute = $false
                $process.StartInfo.CreateNoWindow = $true
                $process.StartInfo.RedirectStandardOutput = $true
                $process.StartInfo.RedirectStandardError = $true
                $clock = [Diagnostics.Stopwatch]::StartNew()
                try {
                    if (!$process.Start()) { throw "Could not start $($task.FilePath)" }
                } catch {
                    # Drain already started children before reporting.
                    $process.Dispose()
                    $startFailure = $_
                    $results.Add([pscustomobject]@{
                        Name=$task.Name; Serial=[bool]$task.Serial; ExitCode=-1; Seconds=0; TimedOut=$false
                        Stdout=''; Stderr=''; Status='Pending'; Reason="Process launch blocked: $_"
                        Modules=''; ProcessId=0; Unreaped=$false
                    })
                    break
                }
                # Read both pipes immediately: a full stderr pipe must never
                # block a compiler while its stdout is being drained (or vice versa).
                $stdoutPath = Join-Path $OutputDirectory ($task.Name + '.stdout.log')
                $stderrPath = Join-Path $OutputDirectory ($task.Name + '.stderr.log')
                $outFile = [IO.File]::Open($stdoutPath,[IO.FileMode]::Create,[IO.FileAccess]::Write,[IO.FileShare]::Read)
                $errFile = [IO.File]::Open($stderrPath,[IO.FileMode]::Create,[IO.FileAccess]::Write,[IO.FileShare]::Read)
                $stdout = $process.StandardOutput.BaseStream.CopyToAsync($outFile)
                $stderr = $process.StandardError.BaseStream.CopyToAsync($errFile)
                $wait = [Threading.ManualResetEvent]::new($false)
                $wait.SafeWaitHandle = [Microsoft.Win32.SafeHandles.SafeWaitHandle]::new($process.Handle,$false)
                $running.Add([pscustomobject]@{
                    Task=$task; Process=$process; Wait=$wait; Stdout=$stdout; Stderr=$stderr; Clock=$clock
                    OutFile=$outFile; ErrFile=$errFile; OutPath=$stdoutPath; ErrPath=$stderrPath; TimedOut=$false
                    Modules=@(); Blocked=$false
                    Job=$(if ($MemoryReserveBytes -gt 0) { [RegressionMemory]::Track($process.Handle) } else { [IntPtr]::Zero })
                    ExpectedPeak=$(if ($peaks.ContainsKey($task.Name)) { $peaks[$task.Name] } else { $defaultPeak })
                })
                Write-Host "START: $($task.Name)"
            }
            if (!$running.Count) { break }
            # Module snapshots are diagnostic sampling, independent of test
            # deadlines. Never infer interference merely from an assertion.
            if ($ObserveInterference) {
                foreach ($child in $running) {
                    $child.Modules = @($child.Modules + @(Get-TestInterference $child.Process) | Select-Object -Unique)
                }
                # An injected engine invalidates every result of this run, not
                # just one test: stop all tests now instead of finishing and
                # retrying them. The finally block reaps the running processes.
                $injected = @($running | Where-Object { $_.Modules.Count })
                if ($injected.Count) {
                    throw "PENDING: Windhawk (or another mod engine) injected into test process $($injected[0].Task.Name): " +
                        "$($injected[0].Modules -join '; '). Results would be invalid, so the run was cancelled. " +
                        "Exclude the regression executables from Windhawk (or pause it), then rerun. Logs: $OutputDirectory"
                }
            }
            $remaining = ($running | ForEach-Object { $TimeoutSeconds*1000 - $_.Clock.ElapsedMilliseconds } |
                Measure-Object -Minimum).Minimum
            $index = [Threading.WaitHandle]::WaitAny([Threading.WaitHandle[]]@($running | ForEach-Object { $_.Wait }),
                [int][Math]::Max(0,[Math]::Min($(if ($ObserveInterference) { 1000 } else { [int]::MaxValue }),$remaining)))
            if ($index -eq [Threading.WaitHandle]::WaitTimeout) {
                # A hung test is a failure. Stop only that test's process tree;
                # its logs remain for diagnosis.
                foreach ($child in @($running)) {
                    if ($child.Clock.ElapsedMilliseconds -ge $TimeoutSeconds*1000 -and !$child.TimedOut) {
                        $child.TimedOut = $true
                        Write-Host "TIMEOUT: $($child.Task.Name) exceeded $TimeoutSeconds s"
                        $child.Blocked = !(Stop-RegressionProcess $child.Process $CleanupTimeoutSeconds)
                        if ($child.Blocked) {
                            # Do not overlap isolated retries with an unreaped
                            # process. Drain other peers, leave the gate pending.
                            $startFailure = 'Process termination blocked; run from an unrestricted terminal or request execution-host approval.'
                            $index = $running.IndexOf($child)
                            break
                        }
                    }
                }
                if ($index -eq [Threading.WaitHandle]::WaitTimeout) { continue }
            }
            $child = $running[$index]
            $child.Clock.Stop()
            $pipeFailure = ''
            try {
                $drained = [Threading.Tasks.Task]::WaitAll([Threading.Tasks.Task[]]@($child.Stdout,$child.Stderr),$CleanupTimeoutSeconds*1000)
                if (!$drained) { $pipeFailure = 'Output pipes remain open after cleanup (possibly an inherited child handle).' }
            } catch { $pipeFailure = "Output capture failed: $_" }
            if ($pipeFailure) {
                $child.Process.StandardOutput.Dispose(); $child.Process.StandardError.Dispose()
                $startFailure = $pipeFailure
            }
            $child.OutFile.Dispose(); $child.ErrFile.Dispose()
            $output = [IO.File]::ReadAllText($child.OutPath)
            $errors = [IO.File]::ReadAllText($child.ErrPath)
            $code = if ($child.Blocked) { -1 } else { $child.Process.ExitCode }
            if ($child.TimedOut -and !$code) { $code = -1 }
            if ($MemoryReserveBytes -gt 0) {

                $peak = [RegressionMemory]::Peak($child.Job)
                $null = [RegressionMemory]::CloseHandle($child.Job)
                if ($peak -gt 0 -and !$code) { $peaks[$child.Task.Name] = $peak }
                $memoryWaitNoted = $false
            }
            $results.Add([pscustomobject]@{
                Name=$child.Task.Name; Serial=[bool]$child.Task.Serial; ExitCode=$code
                Seconds=$child.Clock.Elapsed.TotalSeconds; TimedOut=$child.TimedOut
                Stdout=$child.OutPath; Stderr=$child.ErrPath
                Status=$(if ($child.Blocked -or $pipeFailure -or $child.Modules.Count) { 'Pending' } elseif ($code) { 'Fail' } else { 'Pass' })
                Reason=$(if ($child.Blocked) { [string]$startFailure } elseif ($pipeFailure) { $pipeFailure }
                    elseif ($child.Modules.Count) { 'Injected modules observed; controlled test result is pending.' }
                    elseif ($child.TimedOut) { 'timeout' } elseif ($code) { 'exit '+(Get-ExitDescription $code) } else { '' })
                Modules=($child.Modules -join '; '); ProcessId=$child.Process.Id; Unreaped=$child.Blocked
            })
            # Emit one complete log at a time so concurrent tests remain readable.
            # A test's own FAIL lines are shown red.
            foreach ($text in @($output,$errors)) {
                if (!$text) { continue }
                foreach ($line in ($text.TrimEnd() -split "`r?`n")) { Write-StatusHost $line $(if ($line -match '^\s*FAIL') { 'Fail' }) }
            }
            $status = if ($child.TimedOut) { 'timeout' } elseif ($code) { Get-ExitDescription $code } else { '0' }
            $resultStatus = $results[$results.Count-1].Status
            $doneText = '{0}: {1} exit={2} elapsed={3:N2}s' -f $resultStatus.ToUpperInvariant(),$child.Task.Name,$status,$child.Clock.Elapsed.TotalSeconds
            Write-StatusHost $doneText $resultStatus
            if ($ProgressAction) { & $ProgressAction $doneText $resultStatus }
            $child.Wait.Dispose()
            $child.Process.Dispose()
            $running.RemoveAt($index)
            if ($StopOnFailure -and $results[$results.Count-1].Status -eq 'Fail') {
                # A failure is final: cancel the running peers (reaped below)
                # and start nothing else, so a broken build fails in minutes.
                $stopFailure = $results[$results.Count-1].Name
                foreach ($other in $running) {
                    $results.Add([pscustomobject]@{
                        Name=$other.Task.Name; Serial=[bool]$other.Task.Serial; ExitCode=-1
                        Seconds=$other.Clock.Elapsed.TotalSeconds; TimedOut=$false
                        Stdout=$other.OutPath; Stderr=$other.ErrPath; Status='Pending'
                        Reason="Cancelled after $stopFailure failed"; Modules=''; ProcessId=$other.Process.Id; Unreaped=$false
                    })
                    Write-Host "CANCELLED: $($other.Task.Name) (after $stopFailure failed)"
                }
                break
            }
        }
    } finally {
        # On infrastructure errors or interruption, drain already started
        # children before binaries can be removed. Never kill provider threads.
        foreach ($child in $running) {
            try {
                $null = Stop-RegressionProcess $child.Process $CleanupTimeoutSeconds
                $null = [Threading.Tasks.Task]::WaitAll([Threading.Tasks.Task[]]@($child.Stdout,$child.Stderr),$CleanupTimeoutSeconds*1000)
            } finally {
                $child.Process.StandardOutput.Dispose(); $child.Process.StandardError.Dispose()
                $child.OutFile.Dispose(); $child.ErrFile.Dispose()
                $child.Wait.Dispose(); $child.Process.Dispose()
            }
        }
    }
    foreach ($task in $pending) {
        $results.Add([pscustomobject]@{
            Name=$task.Name; Serial=[bool]$task.Serial; ExitCode=-1; Seconds=0; TimedOut=$false
            Stdout=''; Stderr=''; Status='Pending'
            Reason=$(if ($stopFailure) { "Not started after $stopFailure failed" } else { "Not started after infrastructure problem: $startFailure" })
            Modules=''; ProcessId=0; Unreaped=$false
        })
    }
    if ($MemoryReserveBytes -gt 0 -and $PeakCachePath -and $peaks.Count) {
        try {
            $null = New-Item -ItemType Directory -Force -Path (Split-Path -Parent $PeakCachePath)
            [pscustomobject]$peaks | ConvertTo-Json | Set-Content -LiteralPath $PeakCachePath -Encoding UTF8
        } catch { Write-Warning "Could not record compiler memory peaks: $_" }
    }
    $results | Export-Csv -LiteralPath (Join-Path $OutputDirectory ($Phase+'-results.csv')) -NoTypeInformation
    $parallelCount = @($results | Where-Object { !$_.Serial }).Count
    Write-Host ('Completed {0} tasks ({1} parallel with up to {2} processes, {3} serial) in {4:N2}s' -f
        $results.Count,$parallelCount,$Jobs,($results.Count-$parallelCount),$batchClock.Elapsed.TotalSeconds)
    if ($CollectResults) { return $results.ToArray() }
    $blocked = @($results | Where-Object Status -eq Pending)
    if ($blocked.Count) { throw "PENDING: $($blocked.Name -join ', '). $($blocked.Reason -join '; ') Logs retained at $OutputDirectory" }
    $failures = @($results | Where-Object { $_.ExitCode -ne 0 })
    if ($failures.Count) {
        throw "Failed tasks: $(($failures | ForEach-Object {
            "$($_.Name) ($(if ($_.TimedOut) { 'timeout' } else { 'exit ' + (Get-ExitDescription $_.ExitCode) }))"
        }) -join ', '). Logs retained at $OutputDirectory"
    }
}

# Where the run's time went: each compile, and the slowest tests with their
# share of all test time. Printed after every run (pass or fail) and kept as
# timings.txt beside the results.
function Write-RegressionTimings([string]$OutputDirectory, [int]$Top = 15) {
    $lines = [Collections.Generic.List[string]]::new()
    $compiles = Join-Path $OutputDirectory 'compile-results.csv'
    if (Test-Path -LiteralPath $compiles) {
        $rows = @(Import-Csv -LiteralPath $compiles | Sort-Object { [double]$_.Seconds } -Descending)
        $lines.Add('TIMING compile: ' + (($rows | ForEach-Object { '{0} {1:N0}s' -f $_.Name, [double]$_.Seconds }) -join ', '))
    }
    $tests = Join-Path $OutputDirectory 'regression-results.csv'
    if (Test-Path -LiteralPath $tests) {
        $rows = @(Import-Csv -LiteralPath $tests | Where-Object { [double]$_.Seconds -gt 0 })
        $total = ($rows | ForEach-Object { [double]$_.Seconds } | Measure-Object -Sum).Sum
        if ($rows.Count -and $total -gt 0) {
            $lines.Add(('TIMING tests: {0} tests, {1:N0}s of test time' -f $rows.Count, $total))
            foreach ($row in @($rows | Sort-Object { [double]$_.Seconds } -Descending | Select-Object -First $Top)) {
                $lines.Add(('TIMING   {0,7:N1}s {1,5:P1}  {2}' -f [double]$row.Seconds, ([double]$row.Seconds / $total), $row.Name))
            }
        }
    }
    if ($lines.Count) {
        $lines | ForEach-Object { Write-Output $_ }
        try { [IO.File]::WriteAllLines((Join-Path $OutputDirectory 'timings.txt'), $lines) } catch {}
    }
}
