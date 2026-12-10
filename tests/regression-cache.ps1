# Cache of built test executables for focused runs (-Tests). An executable
# is a function of the mod source, every file in tests/ that a shard can
# include or that generates shard sources, the compiler and the compile
# arguments, so a key over all of them reuses it safely. Each cached
# executable records its --list-tests output; a focused run reuses any one
# that holds every requested test. The release gate never reads the cache.

function Get-RegressionCacheRoot {
    Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'gpu-overlay-regressions\pipeline-cache'
}

function Get-RegressionCacheKey {
    param([string]$ModSource, [string]$TestDirectory, [string]$Compiler, [string[]]$Arguments)
    $sha = [Security.Cryptography.SHA256]::Create()
    $stream = [IO.MemoryStream]::new()
    $add = { param([byte[]]$bytes) $stream.Write($bytes, 0, $bytes.Length); $stream.WriteByte(0) }
    $text = { param([string]$value) & $add ([Text.Encoding]::UTF8.GetBytes($value)) }
    $compilerFile = Get-Item -LiteralPath $Compiler
    & $text ("$($compilerFile.FullName)|$($compilerFile.Length)|$($compilerFile.LastWriteTimeUtc.Ticks)")
    foreach ($argument in $Arguments) { & $text $argument }
    & $text $ModSource; & $add ([IO.File]::ReadAllBytes($ModSource))
    foreach ($file in (Get-ChildItem -LiteralPath $TestDirectory -File | Where-Object { $_.Extension -in '.h', '.cpp', '.manifest' -or $_.Name -eq 'regression-shards.ps1' } | Sort-Object Name)) {
        & $text $file.Name; & $add ([IO.File]::ReadAllBytes($file.FullName))
    }
    $stream.Position = 0
    -join ($sha.ComputeHash($stream) | Select-Object -First 16 | ForEach-Object { $_.ToString('x2') })
}

function Find-RegressionCachedExecutable {
    param([string]$Key, [string[]]$Tests)
    $folder = Join-Path (Get-RegressionCacheRoot) $Key
    if (!(Test-Path -LiteralPath $folder)) { return $null }
    foreach ($entry in (Get-ChildItem -LiteralPath $folder -Directory)) {
        $list = Join-Path $entry.FullName 'tests.txt'
        $exe = Join-Path $entry.FullName 'background-regression.exe'
        if (!(Test-Path -LiteralPath $list) -or !(Test-Path -LiteralPath $exe)) { continue }
        $names = @(Get-Content -LiteralPath $list | ForEach-Object { ($_ -split "`t")[0] })
        if (!@($Tests | Where-Object { $names -notcontains $_ }).Count) {
            (Get-Item -LiteralPath $folder).LastWriteTimeUtc = [DateTime]::UtcNow
            return $exe
        }
    }
    $null
}

function Save-RegressionCachedExecutable {
    param([string]$Key, [string]$Executable, [string[]]$Manifest, [int]$KeepKeys = 6)
    try {
        $root = Get-RegressionCacheRoot
        $folder = Join-Path (Join-Path $root $Key) ([guid]::NewGuid().ToString('N'))
        $null = New-Item -ItemType Directory -Force -Path $folder
        Copy-Item -LiteralPath $Executable -Destination (Join-Path $folder 'background-regression.exe')
        # Written last: a reader only uses an entry whose list exists.
        [IO.File]::WriteAllLines((Join-Path $folder 'tests.txt'), $Manifest)
        (Get-Item -LiteralPath (Join-Path $root $Key)).LastWriteTimeUtc = [DateTime]::UtcNow
        # Older sources' executables are never reused; keep only recent keys.
        Get-ChildItem -LiteralPath $root -Directory | Sort-Object LastWriteTimeUtc -Descending |
            Select-Object -Skip $KeepKeys | ForEach-Object { Remove-Item -LiteralPath $_.FullName -Recurse -Force -ErrorAction SilentlyContinue }
    } catch { Write-Warning "Test executable cache not updated: $_" }
}
