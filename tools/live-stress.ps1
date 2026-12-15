# Live stress run for the mod in real Explorer.
# Makes a private test folder and changes it from three "programs" at random
# moments: a writer (new files, bursts, saves, renames, moves, copies, new
# folders with files, folder deletes), a deleter (moves items to a private bin
# folder, as the Recycle Bin does) and an undo (puts deleted items back, last
# first, as Ctrl+Z does). Only this folder and its bin are touched.
#
# Keys while it runs:
#   S  Show in folder: Explorer selects a random fixture item (explorer /select)
#   N  Show in folder for an item inside deep\inner
#   P  pause / resume the changes
#   Q  stop (the folder is kept; run with -Clean to delete it)
param(
    [string]$Root = (Join-Path $env:TEMP 'gpu-live-stress'),
    [int]$MinDelayMs = 50,
    [int]$MaxDelayMs = 600,
    [switch]$Clean
)
$ErrorActionPreference = 'SilentlyContinue'
$bin = "$Root-bin"
if ($Clean) {
    Remove-Item -LiteralPath $Root, $bin -Recurse -Force
    Write-Host "Removed $Root and $bin"
    return
}

# The fixture: as in the target-* tests. Fixture names start with d, i, m.
$deep = Join-Path $Root 'deep'
$inner = Join-Path $deep 'inner'
New-Item -ItemType Directory -Force -Path $Root, $deep, $inner, $bin | Out-Null
foreach ($i in 0..119) { $p = Join-Path $Root ('m{0:000}.txt' -f $i); if (-not (Test-Path $p)) { New-Item -ItemType File -Path $p | Out-Null } }
foreach ($i in 0..99) { $p = Join-Path $deep ('d{0:000}.txt' -f $i); if (-not (Test-Path $p)) { New-Item -ItemType File -Path $p | Out-Null } }
foreach ($i in 0..149) { $p = Join-Path $inner ('i{0:000}.txt' -f $i); if (-not (Test-Path $p)) { New-Item -ItemType File -Path $p | Out-Null } }
$folders = @($Root, $deep, $inner)

$rng = [System.Random]::new()
$named = 0
$held = [System.Collections.Generic.Stack[object]]::new()
$counts = @{ writer = 0; deleter = 0; undo = 0 }
function Mine([string]$folder) {
    Get-ChildItem -LiteralPath $folder -Force | Where-Object { $_.Name -like 'zz-*' -or $_.Name -like '0zz-*' }
}
function Writer {
    $folder = $folders[$rng.Next($folders.Count)]
    $elsewhere = $folders[$rng.Next($folders.Count)]
    $lead = if ($rng.Next(2)) { '0zz-' } else { 'zz-' }   # Sorts before or after the fixture.
    $script:named++
    $n = $script:named
    $mine = @(Mine $folder)
    $what = if ($mine.Count) { $rng.Next(8) } else { 0 }
    switch ($what) {
        { $_ -lt 2 } {
            foreach ($i in 0..$rng.Next(3)) { New-Item -ItemType File -Path (Join-Path $folder "$lead$n-$i.txt") | Out-Null }
            return "new files in $folder"
        }
        2 { $f = $mine[$rng.Next($mine.Count)]; if (-not $f.PSIsContainer) { Add-Content -LiteralPath $f.FullName -Value ('x' * $rng.Next(64, 4000)) }; return "saved $($f.Name)" }
        3 { $f = $mine[$rng.Next($mine.Count)]; Rename-Item -LiteralPath $f.FullName -NewName "$lead$n-r$($f.Extension)"; return "renamed $($f.Name)" }
        4 { $f = $mine[$rng.Next($mine.Count)]; Move-Item -LiteralPath $f.FullName -Destination $elsewhere; return "moved $($f.Name) to $elsewhere" }
        5 { $f = $mine[$rng.Next($mine.Count)]; if (-not $f.PSIsContainer) { Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $folder "$lead$n-c.txt") }; return "copied $($f.Name)" }
        6 {
            $d = Join-Path $folder "$lead$n-d"
            New-Item -ItemType Directory -Path $d | Out-Null
            foreach ($i in 0..1) { New-Item -ItemType File -Path (Join-Path $d "f$i.txt") | Out-Null }
            return "new folder $d"
        }
        7 { $d = $mine | Where-Object PSIsContainer | Select-Object -First 1; if ($d) { Remove-Item -LiteralPath $d.FullName -Recurse -Force; return "deleted folder $($d.Name)" } }
    }
}
function Deleter {
    $folder = $folders[$rng.Next($folders.Count)]
    $mine = @(Mine $folder)
    if (-not $mine.Count) { return }
    $f = $mine[$rng.Next($mine.Count)]
    $script:named++
    $hold = Join-Path $bin "$($script:named)-$($f.Name)"
    Move-Item -LiteralPath $f.FullName -Destination $hold
    if (Test-Path -LiteralPath $hold) { $held.Push(@($f.FullName, $hold)); return "deleted $($f.Name)" }
}
function Undo {
    if (-not $held.Count) { return }
    $back = $held.Pop()
    Move-Item -LiteralPath $back[1] -Destination $back[0]
    if (Test-Path -LiteralPath $back[0]) { return "restored $(Split-Path $back[0] -Leaf)" }
    Remove-Item -LiteralPath $back[1] -Recurse -Force   # Its folder went away: the undo fails, as Explorer's would.
}
function ShowInFolder([string]$folder, [string]$prefix, [int]$count) {
    $item = Join-Path $folder ('{0}{1:000}.txt' -f $prefix, $rng.Next($count))
    Start-Process explorer.exe -ArgumentList "/select,`"$item`""
    Write-Host "SHOW IN FOLDER $item" -ForegroundColor Cyan
}

Start-Process explorer.exe -ArgumentList "`"$Root`""
Write-Host "Test folder: $Root (bin: $bin)"
Write-Host 'Keys: S show in folder, N show in folder inside deep\inner, P pause, Q stop' -ForegroundColor Yellow
$paused = $false
while ($true) {
    while ([Console]::KeyAvailable) {
        switch ([Console]::ReadKey($true).Key) {
            'S' { ShowInFolder $Root 'm' 120 }
            'N' { ShowInFolder $inner 'i' 150 }
            'P' { $paused = -not $paused; Write-Host ($(if ($paused) { 'PAUSED' } else { 'RESUMED' })) -ForegroundColor Yellow }
            'Q' {
                Write-Host "Stopped. writer=$($counts.writer) deleter=$($counts.deleter) undo=$($counts.undo). Remove with: -Clean"
                return
            }
        }
    }
    if (-not $paused) {
        # One, two or all three at once, as in the tests.
        foreach ($kind in 'writer', 'deleter', 'undo') {
            if ($rng.Next(2)) { continue }
            $done = switch ($kind) { 'writer' { Writer } 'deleter' { Deleter } 'undo' { Undo } }
            if ($done) { $counts[$kind]++; Write-Host ("{0,-8} {1}" -f $kind, $done) }
        }
    }
    Start-Sleep -Milliseconds $rng.Next($MinDelayMs, $MaxDelayMs)
}
