# Splits the test executable into shards that each parse only their own
# tests' headers. One shard compiled with every header reaches the 32-bit
# compiler's 2 GB address space; the mod alone is about a third of that.
#
# For each shard this writes a folder holding a copy of
# background-regression.cpp, its share of regression-manifest.h, and an empty
# file for every test header the shard does not need. Quoted includes search
# the including file's folder first, so the copies and empty files replace the
# originals there; every other include resolves in tests/ (-I).
#
# A header is needed when the shard's entries, the shared test code in
# background-regression.cpp, the manifest's own helpers or the focused entries
# (built into every shard) name something it defines, and so on transitively.
# Names are the identifiers a header defines at column 0 (functions,
# variables, types, namespaces, macros). Extra dependencies only cost memory;
# a missed one fails the compile.

function Remove-RegressionText([string]$text) {
    # Comments, string and character literals name nothing. A character
    # literal never follows a digit (10'000 is one number).
    [regex]::Replace($text, '//[^\n]*|/\*.*?\*/|L?"(?:\\.|[^"\\\n])*"|(?<![\w])L?''(?:\\.|[^''\\\n]){1,8}''', ' ',
        [Text.RegularExpressions.RegexOptions]::Singleline)
}

function Get-RegressionIdentifiers([string]$text) {
    # Names used: bare identifiers, X::Member pairs, and, where the text opens
    # namespace X or uses it, X::identifier for its bare identifiers.
    $code = Remove-RegressionText $text
    $set = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $bare = [Collections.Generic.List[string]]::new()
    foreach ($m in [regex]::Matches($code, '\b[A-Za-z_]\w*\b')) { if ($set.Add($m.Value)) { $bare.Add($m.Value) } }
    foreach ($m in [regex]::Matches($code, '\b([A-Za-z_]\w*)\s*::\s*([A-Za-z_]\w*)')) { [void]$set.Add("$($m.Groups[1].Value)::$($m.Groups[2].Value)") }
    $scopes = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($m in [regex]::Matches($code, '\bnamespace\s+(\w+)|\busing\s+namespace\s+(\w+)')) {
        [void]$scopes.Add($m.Groups[1].Value + $m.Groups[2].Value)
    }
    foreach ($scope in $scopes) { foreach ($name in $bare) { [void]$set.Add("${scope}::$name") } }
    , $set
}

function Get-RegressionDefinitions([string]$text) {
    # Declarations outside function and class bodies; namespace braces do not
    # count as a body. A statement's name is its last identifier before its
    # parameter list, initializer or body; a type's is the one after its key.
    # A member of named namespace X is recorded as X::Member, since several
    # headers reopen the same namespace.
    $code = Remove-RegressionText $text
    $names = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($m in [regex]::Matches($code, '(?m)^\s*#\s*define\s+(\w+)')) { [void]$names.Add($m.Groups[1].Value) }
    # Directives, with their continuation lines (macro bodies hold braces).
    $code = [regex]::Replace($code, '(?m)^[ \t]*#(?:[^\n]*\\\r?\n)*[^\n]*', ' ')
    # Brace kinds: 0 a body, 1 a named namespace, 2 an unnamed namespace or
    # extern block.
    $stack = [Collections.Generic.Stack[int]]::new()
    $body = 0; $named = 0; $outer = ''; $start = 0
    $skip = [Collections.Generic.HashSet[string]]::new([string[]]@('const', 'override', 'noexcept', 'operator', 'final',
        'void', 'int', 'bool', 'auto', 'char', 'float', 'double', 'long', 'unsigned', 'struct', 'class', 'inline', 'static'))
    $record = { param($name) if ($named) { [void]$names.Add("${outer}::$name") } else { [void]$names.Add($name) } }
    for ($i = 0; $i -lt $code.Length; ++$i) {
        $c = $code[$i]
        if ($c -ne '{' -and $c -ne '}' -and $c -ne ';') { continue }
        $statement = $code.Substring($start, $i - $start)
        # A template's parameter list names no declaration.
        $statement = [regex]::Replace($statement, '^\s*template\s*<(?:[^<>]|<(?:[^<>]|<[^<>]*>)*>)*>', ' ')
        $start = $i + 1
        if ($c -eq '}') {
            if ($stack.Count) { switch ($stack.Pop()) { 0 { --$body } 1 { --$named } } }
            continue
        }
        $kind = 0
        if ($c -eq '{') {
            if ($statement -match '\bnamespace\s+(\w+)[\w:]*\s*$') { $kind = 1; if (!$named -and !$body) { $outer = $Matches[1] } }
            elseif ($statement -match '\bnamespace\s*$' -or $statement -match '^\s*extern\s*$') { $kind = 2 }
        }
        if ($body -eq 0) {
            if ($statement -match '\bnamespace\s+(\w+)') {
                if ($named) { & $record $Matches[1] }
            } elseif ($statement -match '\b(?:struct|class|enum(?:\s+class)?|union)\s+(\w+)\s*(?:final\s*)?(?::[^()]*)?$') {
                & $record $Matches[1]
            } elseif ($statement -match '^\s*using\s+(\w+)\s*=') {
                & $record $Matches[1]
            } elseif ($statement -notmatch '^\s*(?:using|return|typedef)\b') {
                $head = $statement
                foreach ($stop in '(', '=', '[') { $at = $head.IndexOf($stop); if ($at -ge 0) { $head = $head.Substring(0, $at) } }
                $words = [regex]::Matches($head, '\b[A-Za-z_]\w*\b')
                if ($words.Count -ge 2 -and !$skip.Contains($words[$words.Count - 1].Value)) { & $record $words[$words.Count - 1].Value }
            }
        }
        if ($c -eq '{') {
            $stack.Push($kind)
            switch ($kind) { 0 { ++$body } 1 { ++$named } }
        }
    }
    , $names
}

function New-RegressionShardSources {
    # Selection: manifest names for a focused build (one shard holding them).
    param([string]$TestDirectory, [string]$OutputDirectory, [int]$ShardCount, [string]$ModSource, [string[]]$Selection = @())
    $cppPath = Join-Path $TestDirectory 'background-regression.cpp'
    $cppLines = [IO.File]::ReadAllLines($cppPath)
    $guard = [Array]::IndexOf($cppLines, '#include "regression-guards.h"')
    if ($guard -lt 0) { throw 'background-regression.cpp has no regression-guards.h include' }
    # Test headers: quoted includes after the mod and its guards.
    $headers = [ordered]@{}
    for ($i = $guard + 1; $i -lt $cppLines.Count; ++$i) {
        if ($cppLines[$i] -match '^#include "([^"]+)"$' -and $Matches[1] -ne 'regression-manifest.h') {
            $headers[$Matches[1]] = [IO.File]::ReadAllText((Join-Path $TestDirectory $Matches[1]))
        }
    }
    # Names the mod also defines resolve to the mod first; they name no header.
    $modNames = if ($ModSource) { Get-RegressionDefinitions ([IO.File]::ReadAllText($ModSource)) } else { @() }
    $definedBy = @{}
    $references = @{}
    foreach ($name in $headers.Keys) {
        foreach ($symbol in (Get-RegressionDefinitions $headers[$name])) {
            if ($modNames -and $modNames.Contains($symbol)) { continue }
            if (!$definedBy.ContainsKey($symbol)) { $definedBy[$symbol] = [Collections.Generic.List[string]]::new() }
            $definedBy[$symbol].Add($name)
        }
    }
    foreach ($name in $headers.Keys) {
        $own = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($symbol in (Get-RegressionIdentifiers $headers[$name])) {
            if ($definedBy.ContainsKey($symbol)) { foreach ($h in $definedBy[$symbol]) { if ($h -ne $name) { [void]$own.Add($h) } } }
        }
        $references[$name] = $own
    }
    $needs = {
        param([string]$text)
        $found = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($symbol in (Get-RegressionIdentifiers $text)) {
            if ($definedBy.ContainsKey($symbol)) { foreach ($h in $definedBy[$symbol]) { [void]$found.Add($h) } }
        }
        , $found
    }
    $closure = {
        param($start)
        $result = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        $queue = [Collections.Generic.Queue[string]]::new()
        foreach ($h in $start) { if ($result.Add($h)) { $queue.Enqueue($h) } }
        while ($queue.Count) { foreach ($h in $references[$queue.Dequeue()]) { if ($result.Add($h)) { $queue.Enqueue($h) } } }
        , $result
    }

    # The manifest: its entries, its helper functions (each named by the
    # entries that call it) and the rest, shared by every shard.
    $manifestPath = Join-Path $TestDirectory 'regression-manifest.h'
    $manifestLines = [IO.File]::ReadAllLines($manifestPath)
    $open = [Array]::IndexOf($manifestLines, 'static const Regression::Test kRegressions[] = {')
    $close = -1
    for ($i = $open + 1; $i -lt $manifestLines.Count; ++$i) { if ($manifestLines[$i] -eq '};') { $close = $i; break } }
    if ($open -lt 0 -or $close -lt 0) { throw 'regression-manifest.h has no kRegressions list' }
    $helpers = @{}; $helper = $null
    $sharedManifest = [Collections.Generic.List[string]]::new()
    for ($i = 0; $i -lt $open; ++$i) {
        $line = $manifestLines[$i]
        if ($line -match '^inline void (\w+)\(') { $helper = $Matches[1]; $helpers[$helper] = [Text.StringBuilder]::new() }
        elseif ($line -match '^\S') { $helper = $null }
        if ($helper) { [void]$helpers[$helper].AppendLine($line) } else { $sharedManifest.Add($line) }
    }
    $entries = [Collections.Generic.List[object]]::new()
    for ($i = $open + 1; $i -lt $close; ++$i) {
        $line = $manifestLines[$i]
        if ($line -match '^    (REGRESSION|FOCUSED)\("([^"]+)"') {
            $entries.Add([pscustomobject]@{Focused = $Matches[1] -eq 'FOCUSED'; Name = $Matches[2]
                Lines = [Collections.Generic.List[string]]::new(); Needs = $null})
            $entries[$entries.Count - 1].Lines.Add($line)
        } elseif ($line -match '^\s*//') { continue }
        elseif ($entries.Count) { $entries[$entries.Count - 1].Lines.Add($line) }
        else { throw "regression-manifest.h line $($i + 1) is outside an entry" }
    }
    # A header that starts another entry by name ("--test name") needs that
    # entry's headers (it runs in the same executable).
    foreach ($entry in $entries) {
        $text = $entry.Lines -join "`n"
        foreach ($m in [regex]::Matches($text, 'RegressionManifest::(\w+)')) {
            if ($helpers.ContainsKey($m.Groups[1].Value)) { $text += "`n" + $helpers[$m.Groups[1].Value].ToString() }
        }
        $entry.Needs = & $needs $text
    }
    foreach ($name in $headers.Keys) {
        foreach ($entry in $entries) {
            if ($headers[$name].Contains("--test $($entry.Name)`"")) { foreach ($h in $entry.Needs) { if ($h -ne $name) { [void]$references[$name].Add($h) } } }
        }
    }
    foreach ($entry in $entries) { $entry.Needs = & $closure $entry.Needs }
    $sharedText = (($cppLines | Where-Object { $_ -notmatch '^#include "' }) -join "`n") + "`n" +
        (($sharedManifest + $manifestLines[$close..($manifestLines.Count - 1)]) -join "`n")
    $core = & $closure (& $needs $sharedText)

    # Entries go to shards by their headers: an entry joins the shard whose
    # header set grows least, within an even share of all headers. Release
    # entries first, largest first; a focused entry (run only on request or
    # by another entry) is then built into every shard that has its headers,
    # or into the one that grows least.
    $size = @{}; foreach ($name in $headers.Keys) { $size[$name] = $headers[$name].Length }
    if ($Selection) {
        # A focused build: one shard with only the selected entries, the
        # entries their headers start by name, and the headers all of them need.
        $byName = @{}; foreach ($e in $entries) { $byName[$e.Name] = $e }
        $unknown = @($Selection | Where-Object { !$byName.ContainsKey($_) })
        if ($unknown.Count) { throw "Unknown regression(s): $($unknown -join ', ')" }
        $shard = [pscustomobject]@{Headers = [Collections.Generic.HashSet[string]]::new($core, [StringComparer]::Ordinal)
            Entries = [Collections.Generic.HashSet[object]]::new(); Release = 0; Bytes = 0L}
        $pending = [Collections.Generic.Queue[object]]::new()
        foreach ($name in $Selection) { $pending.Enqueue($byName[$name]) }
        do {
            while ($pending.Count) {
                $e = $pending.Dequeue()
                if ($shard.Entries.Add($e)) { foreach ($h in $e.Needs) { [void]$shard.Headers.Add($h) } }
            }
            foreach ($e in $entries) {
                if ($shard.Entries.Contains($e)) { continue }
                foreach ($h in $shard.Headers) { if ($headers[$h].Contains("--test $($e.Name)`"")) { $pending.Enqueue($e); break } }
            }
        } while ($pending.Count)
        foreach ($h in $shard.Headers) { $shard.Bytes += $size[$h] }
        $shards = @($shard); $ShardCount = 1
    } else {
    $shards = @(for ($s = 0; $s -lt $ShardCount; ++$s) {
        [pscustomobject]@{Headers = [Collections.Generic.HashSet[string]]::new($core, [StringComparer]::Ordinal)
            Entries = [Collections.Generic.HashSet[object]]::new(); Release = 0; Bytes = 0L}
    })
    foreach ($s in $shards) { foreach ($h in $core) { $s.Bytes += $size[$h] } }
    $weight = { param($entry) (($entry.Needs | ForEach-Object { $size[$_] } | Measure-Object -Sum).Sum) }
    # A shard's share: an even split, but never less than the largest entry's
    # headers with the shared ones (that entry needs them all in one shard).
    $coreBytes = ($core | ForEach-Object { $size[$_] } | Measure-Object -Sum).Sum
    $largest = ($entries | ForEach-Object { & $weight $_ } | Measure-Object -Maximum).Maximum
    $budget = [Math]::Max((($headers.Keys | ForEach-Object { $size[$_] } | Measure-Object -Sum).Sum) / $ShardCount,
        $coreBytes + $largest)
    $place = {
        param($entry)
        $best = $null; $bestCost = 0.0
        foreach ($s in $shards) {
            $growth = 0L; foreach ($h in $entry.Needs) { if (!$s.Headers.Contains($h)) { $growth += $size[$h] } }
            $cost = [double]$growth * 4 + $s.Bytes / 8
            if ($growth -and $s.Bytes + $growth -gt $budget) { $cost += 1e15 }
            if (!$best -or $cost -lt $bestCost) { $best = $s; $bestCost = $cost }
        }
        foreach ($h in $entry.Needs) { if ($best.Headers.Add($h)) { $best.Bytes += $size[$h] } }
        [void]$best.Entries.Add($entry)
    }
    foreach ($entry in ($entries | Where-Object { !$_.Focused } | Sort-Object { - (& $weight $_) })) { & $place $entry }
    foreach ($entry in ($entries | Where-Object { $_.Focused })) {
        $built = $false
        foreach ($s in $shards) {
            if (@($entry.Needs | Where-Object { !$s.Headers.Contains($_) }).Count -eq 0) { [void]$s.Entries.Add($entry); $built = $true }
        }
        if (!$built) { & $place $entry }
    }
    }

    for ($s = 0; $s -lt $ShardCount; ++$s) {
        $folder = Join-Path $OutputDirectory "shard-$s-source"
        $null = New-Item -ItemType Directory -Force -Path $folder
        Copy-Item -LiteralPath $cppPath -Destination (Join-Path $folder 'background-regression.cpp') -Force
        foreach ($name in $headers.Keys) {
            $stub = Join-Path $folder $name
            if ($shards[$s].Headers.Contains($name)) { if (Test-Path -LiteralPath $stub) { Remove-Item -LiteralPath $stub -Force } }
            else { [IO.File]::WriteAllText($stub, "// Not in this shard.`n") }
        }
        # Entries of other shards stay listed by name (option coverage checks
        # the whole manifest), without their tests.
        $body = foreach ($e in $entries) {
            if ($shards[$s].Entries.Contains($e)) { $e.Lines }
            elseif ($e.Lines[0] -match '^    (?:REGRESSION|FOCUSED)\(("[^"]+"),\s*(PARALLEL|SERIAL\([^)]*\))') {
                "    REGRESSION_ELSEWHERE($($Matches[1]), $($Matches[2]), $(if ($e.Focused) { 'Focused' } else { 'Release' })),"
            } else { throw "Cannot read the manifest entry: $($e.Lines[0])" }
        }
        # Helpers only where an entry calls them: they name their tests' headers.
        $called = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($m in [regex]::Matches(($body -join "`n"), 'RegressionManifest::(\w+)')) { [void]$called.Add($m.Groups[1].Value) }
        $prefix = [Collections.Generic.List[string]]::new(); $helper = $null
        for ($i = 0; $i -le $open; ++$i) {
            $line = $manifestLines[$i]
            if ($line -match '^inline void (\w+)\(') { $helper = $Matches[1] }
            elseif ($line -match '^\S' -and $line -ne '}') { $helper = $null }
            if (!$helper -or $called.Contains($helper)) { $prefix.Add($line) }
            if ($helper -and $line -eq '}') { $helper = $null } # The helper's last line.
        }
        $text = ($prefix + @($body) + $manifestLines[$close..($manifestLines.Count - 1)]) -join "`n"
        [IO.File]::WriteAllText((Join-Path $folder 'regression-manifest.h'), $text + "`n", [Text.UTF8Encoding]::new($false))
        [pscustomobject]@{Source = Join-Path $folder 'background-regression.cpp'; Headers = $shards[$s].Headers.Count
            HeaderBytes = $shards[$s].Bytes; Entries = $shards[$s].Entries.Count}
    }
}
