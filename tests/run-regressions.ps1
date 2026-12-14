param(
    [string]$WindhawkDirectory,
    [string]$SourceFile = 'latest.cpp',
    [string[]]$TestArguments = @(),
    # Manifest names (background-regression.exe --list-tests) and/or 'unload'.
    # Selected tests keep their Parallel/Serial scheduling.
    [string[]]$Tests = @(),
    # 0: derived from this machine's physical cores (Get-RegressionJobCount).
    [ValidateRange(0,32)][int]$Jobs = 0,
    # A hard ceiling: may be lowered for diagnosis, never raised. See tests/README.md.
    [ValidateRange(1,120)][int]$TestTimeoutSeconds = 120,
    [switch]$KeepArtifacts,
    # Collect ordinary failures across the whole run, with one attempt per test.
    [switch]$Diagnostic,
    [scriptblock]$ProgressAction,
    [switch]$Coverage,
    [switch]$OptionalCoverage,
    [string]$LlvmToolsDirectory,
    [string]$OutputDirectory
)
if ($Tests.Count -and $TestArguments.Count) { throw 'Use either -Tests or -TestArguments' }
if ($Diagnostic) { $KeepArtifacts = $true }
# Comma-separated names arrive as one string through powershell -File.
$Tests = @($Tests | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$compileUnload = (!$Tests.Count -and !$TestArguments.Count) -or $TestArguments -contains '--unload' -or $Tests -contains 'unload'
$compilePipeline = $TestArguments -notcontains '--unload' -and !($Tests.Count -and !@($Tests | Where-Object { $_ -ne 'unload' }).Count)
$ErrorActionPreference = 'Stop'
. (Join-Path (Split-Path -Parent $PSScriptRoot) 'scripts\repository.ps1')
. (Join-Path $PSScriptRoot 'parallel-runner.ps1')
. (Join-Path $PSScriptRoot 'coverage.ps1')
if (!$Jobs) { $Jobs = Get-RegressionJobCount }
$totalClock = [Diagnostics.Stopwatch]::StartNew()
if ($OutputDirectory -and ![IO.Path]::IsPathRooted($OutputDirectory)) {
    $OutputDirectory = Join-Path (Split-Path -Parent $PSScriptRoot) $OutputDirectory
}
$outputDirectory = if ($OutputDirectory) { [IO.Path]::GetFullPath($OutputDirectory) }
    else { Join-Path ([IO.Path]::GetTempPath()) ('gpu-overlay-tests-' + [guid]::NewGuid().ToString('N')) }
New-RegressionResultDirectory $outputDirectory
Write-Output "Build artifacts and results: $outputDirectory"
try {
    if ($ProgressAction) { & $ProgressAction 'Checking execution environment and Windhawk injection...' }
    Assert-RegressionExecutionContext
    Assert-NoModuleInjection # Before compiling: an injected engine invalidates every result.
    Assert-ShellHookRegistration # Explorer rename needs DLL-backed hooks; a broken session invalidates rename results.
    if ($ProgressAction) { & $ProgressAction 'Locating the compiler and preparing binaries...' }
    $WindhawkDirectory = Resolve-WindhawkDirectory $WindhawkDirectory
    $compilerDirectory = Join-Path $WindhawkDirectory 'Compiler'
    $compiler = Join-Path $compilerDirectory 'bin\clang++.exe'
    $coverageTools = if ($Coverage) {
        Resolve-CoverageTools $compiler $LlvmToolsDirectory -Optional:$OptionalCoverage
    }
    if ($Coverage -and !$coverageTools) { $Coverage = $false }
    $testDirectory = Split-Path -Parent $MyInvocation.MyCommand.Path
    if (![IO.Path]::IsPathRooted($SourceFile)) { $SourceFile = Join-Path (Split-Path -Parent $testDirectory) $SourceFile }
    $sourcePath = (Resolve-Path -LiteralPath $SourceFile).ProviderPath
    & (Join-Path $PSScriptRoot 'submission-lint.ps1') -SourceFile $sourcePath
    $sourceVersion = Get-ModVersion $sourcePath
    Write-Output "Testing $sourcePath (version $sourceVersion)"
    $executable = Join-Path $outputDirectory 'background-regression.exe'
    $flags = @(
        '-std=c++23', '-target', 'x86_64-w64-mingw32', '-O2', '-municode', '-static',
        '-DUNICODE', '-D_UNICODE', '-DWINVER=0x0A00', '-D_WIN32_WINNT=0x0A00',
        '-D_WIN32_IE=0x0A00', '-DNTDDI_VERSION=0x0A000008', '-D__USE_MINGW_ANSI_STDIO=0',
        '-DWH_MOD', '-DWH_EDITING',
        '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers',
        '-Wno-cast-function-type-mismatch'
    )
    $libraries = @('-ldcomp', '-ld3d11', '-ldxgi', '-ld2d1', '-ldwrite', '-lshell32',
        '-lole32', '-loleaut32', '-luuid', '-lshlwapi', '-luser32', '-lgdi32',
        '-lwindowscodecs', '-ldwmapi', '-luxtheme', '-lpropsys', '-lcomctl32', '-lruntimeobject', '-lninput')
    # A forced header avoids native command-line quote stripping in Windows
    # PowerShell 5.1, including repository paths containing spaces or Unicode.
    $configuration = Join-Path $outputDirectory 'selected-source.h'
    $configurationText = '#define GPU_OVERLAY_SOURCE "' + $sourcePath.Replace('\', '/') + '"' + "`n" +
        '#define WH_MOD_VERSION L"' + $sourceVersion + '"' + "`n"
    [IO.File]::WriteAllText($configuration, $configurationText, [Text.UTF8Encoding]::new($false))
    $flags += '-include', $configuration, '-include', 'windhawk_api.h'
    $modDll = Join-Path $outputDirectory 'mod-build.dll'
    $hostLibrary = Get-ChildItem -LiteralPath (Join-Path $WindhawkDirectory 'Engine') -Directory |
        Sort-Object -Property @{
            Expression = { $v = [version]'0.0'; [void][version]::TryParse(($_.Name -split '_')[0], [ref]$v); $v }
        }, @{
            Expression = { if ($_.Name -match '_(\d+)$') { [int]$Matches[1] } else { 0 } }
        } -Descending |
        ForEach-Object { Join-Path $_.FullName '64\windhawk.lib' } |
        Where-Object { Test-Path -LiteralPath $_ } |
        Select-Object -First 1
    if (-not $hostLibrary) { throw 'Installed Windhawk x64 host import library not found' }
    Write-Output "Windhawk host library: $hostLibrary"
    $arm64HostLibrary = Join-Path (Split-Path -Parent (Split-Path -Parent $hostLibrary)) 'arm64\windhawk.lib'
    if (!(Test-Path -LiteralPath $arm64HostLibrary)) {
        throw 'Matching Windhawk ARM64 host import library not found; install a Windhawk distribution with ARM64 support'
    }
    Write-Output "Windhawk ARM64 host library: $arm64HostLibrary"
    $modFlags = $flags | Where-Object { $_ -notin @('-DWH_EDITING', '-static', '-municode') }
    $modFlags += '-fstack-usage'
    $arm64ModFlags = @($modFlags | ForEach-Object {
        if ($_ -eq 'x86_64-w64-mingw32') { 'aarch64-w64-mingw32' } else { $_ }
    })
    $arm64ModDll = Join-Path $outputDirectory 'arm64-mod-build.dll'
    $arm64CompileTasks = @([pscustomobject]@{Name='compile-arm64-mod'; FilePath=$compiler; Serial=$false
        Arguments=$arm64ModFlags+@('-shared',(Join-Path $testDirectory 'mod-build.cpp'),'-o',$arm64ModDll,$arm64HostLibrary)+$libraries})
    $coverageRun = if ($Coverage) { New-RegressionCoverage $sourcePath $outputDirectory $coverageTools } else { $null }
    if ($Coverage) {
        & (Join-Path $testDirectory 'coverage-regression.ps1') -Compiler $compiler `
            -LlvmToolsDirectory (Split-Path -Parent $coverageTools.Cov) -OutputDirectory $outputDirectory
    }
    $testFlags = if ($Coverage) { @($flags)+$coverageRun.Flags } else { $flags }
    $compileTasks = @([pscustomobject]@{Name='compile-mod'; FilePath=$compiler; Serial=$false
        Arguments=@($modFlags)+@('-shared',(Join-Path $testDirectory 'mod-build.cpp'),'-o',$modDll,$hostLibrary)+$libraries})
    if ($compileUnload) {
        $unloadDll = Join-Path $outputDirectory 'unload-mod.dll'
        $unloadExe = Join-Path $outputDirectory 'unload-regression.exe'
        $unloadFlags = $testFlags | Where-Object { $_ -notin @('-static', '-municode') }
        $compileTasks += [pscustomobject]@{Name='compile-unload-mod'; FilePath=$compiler; Serial=$false
            Arguments=@($unloadFlags)+@('-shared',(Join-Path $testDirectory 'unload-mod.cpp'),'-o',$unloadDll)+$libraries}
        $compileTasks += [pscustomobject]@{Name='compile-unload-host'; FilePath=$compiler; Serial=$false
            Arguments=@('-std=c++23','-target','x86_64-w64-mingw32','-O2','-municode',
                (Join-Path $testDirectory 'unload-regression.cpp'),'-o',$unloadExe,'-lole32')}
        # Windhawk's import libraries name the private runtimes .whl. The isolated
        # Windows loader needs matching files, without injecting Windhawk's loader.
        Copy-Item -LiteralPath (Join-Path $compilerDirectory 'x86_64-w64-mingw32\bin\libc++.dll') -Destination (Join-Path $outputDirectory 'libc++.whl')
        Copy-Item -LiteralPath (Join-Path $compilerDirectory 'x86_64-w64-mingw32\bin\libunwind.dll') -Destination (Join-Path $outputDirectory 'libunwind.whl')
    }
    # The test executable is built as shards compiled in parallel, each
    # holding its share of the manifest and parsing only that share's test
    # headers (regression-shards.ps1): one compile with every header reaches
    # the 32-bit compiler's 2 GB address space. The mod itself is in every
    # shard. -TestArguments (aliases, probes) need every test in one executable.
    # A focused run (-Tests) builds one executable with only the selected
    # entries and their headers, and reuses a cached one when the sources,
    # compiler and arguments are unchanged (regression-cache.ps1).
    $pipelineTests = @($Tests | Where-Object { $_ -ne 'unload' })
    $selectBuild = $compilePipeline -and $pipelineTests.Count -and !$TestArguments.Count
    $cacheKey = $null; $cachedExecutable = $null
    $shardCount = if ($TestArguments.Count -or $selectBuild) { 1 } else { [Math]::Max(1, [Math]::Min(4, [int][Math]::Floor($Jobs / 2))) }
    if ($selectBuild -and !$Coverage) {
        . (Join-Path $testDirectory 'regression-cache.ps1')
        $keyArguments = @($testFlags | ForEach-Object { if ($_ -eq $configuration) { $configurationText } else { $_ } }) +
            @("-I$testDirectory", '-Wno-unused-function') + $libraries
        $cacheKey = Get-RegressionCacheKey -ModSource $sourcePath -TestDirectory $testDirectory -Compiler $compiler -Arguments $keyArguments
        $cachedExecutable = Find-RegressionCachedExecutable -Key $cacheKey -Tests $pipelineTests
    }
    $executables = @(for ($shard = 0; $shard -lt $shardCount; ++$shard) {
        # Same file name in its own folder: MacType/Windhawk exclusions match it.
        if ($shardCount -eq 1) { $executable } else {
            $folder = Join-Path $outputDirectory "shard-$shard"
            $null = New-Item -ItemType Directory -Force -Path $folder
            Join-Path $folder 'background-regression.exe'
        }
    })
    if ($cachedExecutable) {
        Write-Output "Reusing the cached test executable: $cachedExecutable"
        Copy-Item -LiteralPath $cachedExecutable -Destination $executable -Force
    } elseif ($compilePipeline) {
        $generated = $selectBuild -or $shardCount -gt 1
        $shardSources = @(if (!$generated) { Join-Path $testDirectory 'background-regression.cpp' } else {
            . (Join-Path $testDirectory 'regression-shards.ps1')
            $selection = if ($selectBuild) { $pipelineTests } else { @() }
            @(New-RegressionShardSources -TestDirectory $testDirectory -OutputDirectory $outputDirectory `
                -ShardCount $shardCount -ModSource $sourcePath -Selection $selection | ForEach-Object Source)
        })
        for ($shard = 0; $shard -lt $shardCount; ++$shard) {
            # Helpers of the other shards' tests are deliberately unused here.
            $shardFlags = if (!$generated) { @() } else { @("-I$testDirectory", '-Wno-unused-function') }
            $compileTasks += [pscustomobject]@{Name=$(if ($shardCount -eq 1) { 'compile-pipeline' } else { "compile-pipeline-$shard" })
                FilePath=$compiler; Serial=$false
                Arguments=@($testFlags)+$shardFlags+@($shardSources[$shard],'-o',$executables[$shard])+$libraries}
        }
    }
    # Preflight checks and probes use the first executable (every shard has them).
    $executable = $executables[0]
    # One compile phase. Compilers are memory heavy: up to -Jobs run at once
    # while free physical memory, less 3 GB kept for the user, covers each
    # one's measured peak (never paging). ARM64 is a mandatory compile/link
    # gate, never executed on this x64 host; a failure stops before any test.
    # A focused run (-Tests/-TestArguments) builds only what it executes: the
    # release-only gates (ARM64, mod DLL stack report) are skipped.
    $releaseCompile = !$Tests.Count -and !$TestArguments.Count
    $allCompiles = if ($releaseCompile) { @($arm64CompileTasks) + @($compileTasks) } else {
        @($compileTasks | Where-Object { $_.Name -notin @('compile-mod') })
    }
    $peakCache = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'gpu-overlay-regressions\compiler-peaks.json'
    if (@($allCompiles).Count) { Invoke-RegressionTasks -Tasks $allCompiles -OutputDirectory $outputDirectory -Jobs $Jobs -Phase compile `
        -MemoryReserveBytes 3GB -PeakCachePath $peakCache -ProgressAction $ProgressAction }
    $stackReports = @(Get-ChildItem -LiteralPath $outputDirectory -Filter '*.su' -File)
    # The stack budget is a release gate on the mod DLL builds (focused runs skip them).
    if ($releaseCompile) {
    if (!$stackReports.Count) { throw 'Mod compiler did not produce stack-usage diagnostics' }
    $callbackStacks = foreach ($stackReport in $stackReports) {
        foreach ($stackLine in [IO.File]::ReadLines($stackReport.FullName)) {
            $parts = $stackLine -split "`t"
            if ($parts.Count -ge 3 -and $parts[0] -match 'DispatchHook|OverlayProc|TranslateAcceleratorHook|NativeHostSubclass|ColdAttachGetMessageHook|OnNavigationPending|OnNavigationComplete') {
                [pscustomobject]@{ Function=$parts[0]; Bytes=[int]$parts[1] }
            }
        }
    }
    if (!$callbackStacks) { throw 'Stack report omitted critical message/COM callbacks' }
    $oversized = @($callbackStacks | Where-Object Bytes -gt 8192)
    if ($oversized.Count) { $oversized | Format-Table -AutoSize; throw 'Message/COM callback exceeds the 8 KiB stack budget' }
    Write-Output ('PASS: compiled message/COM callback stack frames stay within 8 KiB (maximum ' +
        ($callbackStacks | Measure-Object Bytes -Maximum).Maximum + ' bytes)')
    }
    $previousPath = $env:PATH
    $previousProfile = $env:LLVM_PROFILE_FILE
    $testsPassed = $false
    $coverageStarted = $false
    $hookCheck = $null
    try {
        $env:PATH = (Join-Path $compilerDirectory 'x86_64-w64-mingw32\bin') + ';' +
            (Join-Path $compilerDirectory 'bin') + ';' + $previousPath
        if ($compilePipeline) {
            & $executable --check-mactype
            if ($LASTEXITCODE -eq 1) {
                throw 'PENDING: MacType is injected into background-regression.exe. Add the filename background-regression.exe under [UnloadDll] in the active MacType profile before running regressions.'
            }
            if ($LASTEXITCODE -ne 0) { throw "MacType preflight could not run (exit $LASTEXITCODE)." }
            # Windows' Undo can stop recording renames until the PC restarts
            # (native Explorer shows no Undo Rename either); Undo tests would
            # then fail for a machine state, not the mod.
            & $executable --check-shell-undo
            if ($LASTEXITCODE -eq 1) {
                throw 'PENDING: Windows is not recording renames for Undo (no Undo Rename after a rename, in Explorer too). This is a stale Shell state: restart the PC before running regressions.'
            }
            if ($LASTEXITCODE -ne 0) { throw "Undo preflight could not run (exit $LASTEXITCODE)." }
            # Advisory, beside the tests: do the names the mod hooks or looks
            # up still exist across Windows builds? Never changes a result.
            try {
                $hookCheck = Start-Process -FilePath 'powershell.exe' -PassThru -WindowStyle Hidden -ArgumentList @(
                    '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (ConvertTo-ProcessArgument (Join-Path $PSScriptRoot 'hook-symbol-check.ps1')),
                    '-SourceFile', (ConvertTo-ProcessArgument $sourcePath), '-Compiler', (ConvertTo-ProcessArgument $compiler),
                    '-OutputDirectory', (ConvertTo-ProcessArgument $outputDirectory))
            } catch { Write-Warning "Hook check could not start: $_" }
        }
        if ($Coverage) {
            $env:LLVM_PROFILE_FILE = $coverageRun.Pattern
            $coverageStarted = $true
        }
        $testTasks = @()
        if ($unloadExe) { $testTasks += [pscustomobject]@{
            Name='unload'; FilePath=$unloadExe; Arguments=@($unloadDll); Serial=$false} }
        if ($compilePipeline) {
            if ($TestArguments.Count) {
                $testTasks += [pscustomobject]@{Name='pipeline'; FilePath=$executable
                    Arguments=$TestArguments; Serial=$false}
            } else {
                # One process per manifest entry. Parallel entries run first, then
                # each Serial entry alone (see tests/README.md "Writing a regression").
                $known = @{}
                foreach ($shardExecutable in $executables) {
                    $manifest = @(& $shardExecutable --list-tests)
                    if ($LASTEXITCODE -ne 0 -or !$manifest.Count) { throw "Cannot read the regression manifest of $shardExecutable" }
                    if ($cacheKey -and !$cachedExecutable) { Save-RegressionCachedExecutable -Key $cacheKey -Executable $shardExecutable -Manifest $manifest }
                    foreach ($line in $manifest) {
                        if ($line -notmatch '^([a-z0-9-]+)\t(parallel|serial)\t(release|focused)\t([a-z,-]*)$') {
                            throw "Invalid regression manifest line: $line"
                        }
                        if ($known.ContainsKey($Matches[1])) {
                            # Focused entries are built into every shard; release ones into exactly one.
                            if ($Matches[3] -eq 'focused') { continue }
                            throw "Regression $($Matches[1]) is built into two shards"
                        }
                        $known[$Matches[1]] = $true
                        $selected = if ($Tests.Count) { $Tests -contains $Matches[1] } else { $Matches[3] -eq 'release' }
                        if ($selected) {
                            $testTasks += [pscustomobject]@{Name=$Matches[1]; FilePath=$shardExecutable
                                Arguments=@('--test',$Matches[1]); Serial=($Matches[2] -eq 'serial')}
                        }
                    }
                }
                $unknown = @($Tests | Where-Object { $_ -ne 'unload' -and !$known.ContainsKey($_) })
                if ($unknown.Count) { throw "Unknown regression(s): $($unknown -join ', ')" }
                # Known-flaky tests (tests/flaky-tests.txt) start first, so a
                # run that ends on one of them ends early. Order is otherwise
                # kept; Serial entries still run after every Parallel one.
                $flakyList = Join-Path $testDirectory 'flaky-tests.txt'
                if (Test-Path -LiteralPath $flakyList) {
                    $flaky = @(Get-Content -LiteralPath $flakyList | ForEach-Object { $_.Trim() } |
                        Where-Object { $_ -and !$_.StartsWith('#') })
                    $testTasks = @($testTasks | Where-Object { $flaky -contains $_.Name }) +
                        @($testTasks | Where-Object { $flaky -notcontains $_.Name })
                }
            }
        }
        Invoke-RegressionGate -Tasks $testTasks -OutputDirectory $outputDirectory -Jobs $Jobs -TimeoutSeconds $TestTimeoutSeconds -ObserveInterference -Diagnostic:$Diagnostic -ProgressAction $ProgressAction
        $testsPassed = $true
        $runKind = if ($Diagnostic) { 'diagnostic sweep' } else { 'regression gate' }
        Write-StatusHost ('PASS: complete {0} in {1:N2}s (compile and execution)' -f $runKind,$totalClock.Elapsed.TotalSeconds) 'Pass'
        if ($KeepArtifacts) { Write-Output "Artifacts retained at $outputDirectory" }
    } finally {
        Write-RegressionTimings $outputDirectory
        # The hook check's report, whatever the tests did (waits for it).
        if ($hookCheck) {
            try {
                if (!$hookCheck.HasExited) {
                    Write-Output 'Waiting for the hook check (downloads Windows binaries and symbols on its first run)...'
                    if (!$hookCheck.WaitForExit(15 * 60 * 1000)) {
                        $hookCheck.Kill(); Write-Output 'HOOK CHECK: stopped after 15 minutes without a result.'
                    }
                }
                $hookSummary = Join-Path $outputDirectory 'hook-symbol-check.txt'
                if (Test-Path -LiteralPath $hookSummary) {
                    Get-Content -LiteralPath $hookSummary | ForEach-Object { Write-Output "HOOK CHECK: $_" }
                } else { Write-Output 'HOOK CHECK: no report was written.' }
            } catch { Write-Warning "Hook check report unavailable: $_" }
        }
        $env:LLVM_PROFILE_FILE = $previousProfile
        try {
            if ($coverageStarted) {
                $objects = @()
                if ($compilePipeline) { $objects += $executables }
                if ($compileUnload) { $objects += $unloadDll }
                try { Write-RegressionCoverage $coverageRun $objects (Join-Path $outputDirectory 'regression-results.csv') $testsPassed }
                catch {
                    if ($testsPassed) { throw }
                    Write-Warning "Coverage report failed after test failure: $_"
                }
            }
        } finally { $env:PATH = $previousPath }
        # Delete only this script's known generated binary; no recursive deletion.
        $retried = Test-Path -LiteralPath (Join-Path $outputDirectory 'isolated-1')
        if ($testsPassed -and !$KeepArtifacts -and !$Coverage -and !$retried) {
            foreach ($shardExecutable in $executables) { if (Test-Path -LiteralPath $shardExecutable) { Remove-Item -LiteralPath $shardExecutable -Force } }
            if (Test-Path -LiteralPath $modDll) { Remove-Item -LiteralPath $modDll -Force }
            if (Test-Path -LiteralPath $arm64ModDll) { Remove-Item -LiteralPath $arm64ModDll -Force }
            foreach ($stackReport in $stackReports) { Remove-Item -LiteralPath $stackReport.FullName }
            Remove-Item -LiteralPath $configuration
            if ($unloadExe -and (Test-Path -LiteralPath $unloadExe)) { Remove-Item -LiteralPath $unloadExe -Force }
            if ($unloadDll -and (Test-Path -LiteralPath $unloadDll)) { Remove-Item -LiteralPath $unloadDll -Force }
            if ($unloadExe) {
                Remove-Item -LiteralPath (Join-Path $outputDirectory 'libc++.whl'),(Join-Path $outputDirectory 'libunwind.whl') -Force
            }
            # Receipts/logs remain available even after a clean successful run.
        }
    }
    [pscustomobject]@{Status='Pass'; Diagnostic=[bool]$Diagnostic; Source=$sourcePath; Seconds=$totalClock.Elapsed.TotalSeconds} |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $outputDirectory 'test-run-report.json') -Encoding UTF8
} catch {
    $status = if ($_.Exception.Message -match '^PENDING:') { 'Pending' } else { 'Fail' }
    [pscustomobject]@{Status=$status; Diagnostic=[bool]$Diagnostic; Source=$sourcePath; Error=$_.Exception.Message; Seconds=$totalClock.Elapsed.TotalSeconds} |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $outputDirectory 'test-run-report.json') -Encoding UTF8
    Write-StatusHost "RESULT: $status. Reports retained at $outputDirectory" $status
    throw
}
