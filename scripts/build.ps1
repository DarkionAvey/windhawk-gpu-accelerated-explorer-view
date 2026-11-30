param(
    [string]$SourceFile,
    [string]$WindhawkDirectory,
    # 0: derived from this machine's physical cores (Get-RegressionJobCount).
    [ValidateRange(0,32)][int]$Jobs = 0,
    [switch]$KeepArtifacts,
    [switch]$Coverage,
    [string]$LlvmToolsDirectory,
    [string]$OutputDirectory,
    [switch]$Diagnostic,
    [switch]$ConfirmPublish
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'repository.ps1')
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $root 'tests\parallel-runner.ps1')
if (!$Jobs) { $Jobs = Get-RegressionJobCount }
if ($OutputDirectory -and ![IO.Path]::IsPathRooted($OutputDirectory)) { $OutputDirectory = Join-Path $root $OutputDirectory }
$resultDirectory = if ($OutputDirectory) { [IO.Path]::GetFullPath($OutputDirectory) }
    else { Join-Path ([IO.Path]::GetTempPath()) ('gpu-overlay-build-' + [guid]::NewGuid().ToString('N')) }
New-RegressionResultDirectory $resultDirectory
Write-Output "Build results: $resultDirectory"
$published = $false
try {
    Assert-RegressionExecutionContext
    Assert-NoModuleInjection # Before the repository checks, compilers and tests.
    Assert-ShellHookRegistration # Explorer rename needs DLL-backed hooks; a broken session invalidates rename results.
    # Check the toolchain before creating or changing a working release.
    $WindhawkDirectory = Resolve-WindhawkDirectory $WindhawkDirectory
    if (!$SourceFile) {
        $working = Get-VersionSources $root | Select-Object -Last 1
        if ($working) { $SourceFile = $working.FullName }
        else { $SourceFile = New-ModVersion $root }
    }
    if (![IO.Path]::IsPathRooted($SourceFile)) { $SourceFile = Join-Path $root $SourceFile }
    $source = (Resolve-Path -LiteralPath $SourceFile).ProviderPath
    Assert-ReleaseSources $root $source
    $readme = Join-Path $root 'README.md'
    Sync-ModReadme $source $readme
    Assert-ReleaseSources $root $source
    $sourceHash = (Get-SourceHash $source)
    $readmeHash = (Get-SourceHash $readme)
    Write-Output "Building release $(Get-ModVersion $source) from $source"
    & (Join-Path $root 'tests\repository-regression.ps1')
    # A release always runs the complete C++ and DLL-unload suites. Focused test
    # arguments belong to run-regressions.ps1 and cannot accidentally publish.
    & (Join-Path $root 'tests\run-regressions.ps1') -SourceFile $source -WindhawkDirectory $WindhawkDirectory -Jobs $Jobs -KeepArtifacts:$KeepArtifacts -Coverage:$Coverage -LlvmToolsDirectory $LlvmToolsDirectory -OutputDirectory $resultDirectory -Diagnostic:$Diagnostic
    $publish = $true
    if ($ConfirmPublish) {
        $choices = @(
            [System.Management.Automation.Host.ChoiceDescription]::new('&Yes'),
            [System.Management.Automation.Host.ChoiceDescription]::new('&No')
        )
        $publish = $Host.UI.PromptForChoice('All release checks passed', "Publish $(Get-ModVersion $source)?", $choices, 0) -eq 0
    }
    if ($publish) {
        if ((Get-SourceHash $source) -ne $sourceHash -or
            (Get-SourceHash $readme) -ne $readmeHash) {
            throw 'Source or README changed since testing began; run the build again before publishing'
        }
        Publish-ModRelease $root $source
        $published = $true
    }
    if ($published) {
        Write-Output "PASS: release finalized at $(Join-Path $root 'latest.cpp') and gpu-accelerated-explorer-view.wh.cpp; previous-versions retains only the 15 newest source versions."
    } else {
        Write-Output "PASS: publication declined. Working source: $source"
    }
    [pscustomobject]@{Status='Pass'; Published=$published; Source=$source} |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $resultDirectory 'build-report.json') -Encoding UTF8
} catch {
    $failure = $_
    $status = if ($failure.Exception.Message -match '^PENDING:') { 'Pending' } else { 'Fail' }
    $flakyCheck = $null
    if (!$published -and $source) {
        try { $flakyCheck = Test-KnownFlakyOnPublished $root $source $failure.Exception.Message $WindhawkDirectory $resultDirectory }
        catch { $flakyCheck = "Could not check the published version: $($_.Exception.Message)" }
        if ($flakyCheck) { Write-Host $flakyCheck }
    }
    [pscustomobject]@{Status=$status; Published=$published; Source=$source; Error=$failure.Exception.Message; FlakyCheck=$flakyCheck} |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $resultDirectory 'build-report.json') -Encoding UTF8
    $publication = if ($published) { 'release published; subsequent reporting/cleanup failed' } else { 'publication blocked' }
    Write-Host "BUILD $($status.ToUpperInvariant()): $publication. Results: $resultDirectory"
    throw $failure
}
