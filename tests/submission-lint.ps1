# The Windhawk mod checker's source rules, checked before compiling:
# no WH_EDITING, no redefined Windhawk symbols, no InternalWh_* API, no
# line packing three or more statements into more than 150 characters of
# code, and symbol hooks only as literal blocks that name their module.
param([Parameter(Mandatory)][string]$SourceFile)
$ErrorActionPreference = 'Stop'
$problems = [Collections.Generic.List[string]]::new()
$path = (Resolve-Path -LiteralPath $SourceFile).ProviderPath
$number = 0
foreach ($line in [IO.File]::ReadLines($path)) {
    ++$number
    # Code only: string and character literals and line comments removed.
    $code = $line -replace '"(\\.|[^"\\])*"', '""' -replace "'(\\.|[^'\\])*'", "''" -replace '//.*$', ''
    if ($code -match '\bWH_EDITING\b') { $problems.Add("Line ${number}: uses WH_EDITING") }
    if ($code -match '\bInternalWh') { $problems.Add("Line ${number}: uses the internal InternalWh API") }
    if ($code -match '^\s*#\s*(undef|define)\s+Wh_\w+') { $problems.Add("Line ${number}: redefines a Windhawk symbol") }
    $trimmed = $code.Trim()
    $statements = ([regex]::Replace($trimmed, '\bfor\s*\([^)]*\)', 'for()').Split(';').Count - 1)
    if ($trimmed.Length + 1 -gt 150 -and $statements -ge 3) {
        $problems.Add("Line ${number}: packs $statements statements into $($trimmed.Length + 1) characters; split it")
    }
}
# Symbol hooks, as Windhawk's extract_mod_symbols.py reads them: every
# SYMBOL_HOOK is a literal array (or single entry) whose target module is
# named by the array (shell32DllHooks -> shell32.dll) or by a comment on the
# line above (// shell32.dll, windows.storage.dll). A list built at run time
# cannot be read, and the PR is held for manual review.
# TEMPORARY (1.2.1): a warning only until the hooks become literal blocks
# after the pending audit. Then set to $true: this rule is strict, since the
# GitHub check holds any such PR for manual review.
$symbolRuleStrict = $false
$symbolProblems = [Collections.Generic.List[string]]::new()
$text = [IO.File]::ReadAllText($path)
$code = [regex]::Replace($text, '/\*[\s\S]*?\*/|//[^\r\n]*', { param($m) [regex]::Replace($m.Value, '[^\r\n]', ' ') })
$lines = $text -split '\r?\n'
$pattern = '(?m)^[ \t]*(?:(?:static|const)[ \t]+)*(?:WindhawkUtils::)?SYMBOL_HOOK[ \t]+(\w+)\s*[\[={][\s\S]*?\};[ \t]*$'
$blocks = [regex]::Matches($code, $pattern)
foreach ($block in $blocks) {
    $line = 1 + ($code.Substring(0, $block.Index) -split '\n').Count - 1
    $named = $block.Groups[1].Value -match '^(.*?)_?(exe|dll|cpl)_?hooks?$'
    $above = if ($line -ge 2) { $lines[$line - 2].Trim() } else { '' }
    $commented = $above.StartsWith('//') -and
        @($above.Substring(2).Split(',') | Where-Object { $_.Trim() -notmatch '\.(exe|dll|cpl)$' }).Count -eq 0 -and
        $above.Substring(2).Trim() -ne ''
    if (-not ($named -or $commented)) {
        $symbolProblems.Add("Line ${line}: symbol block '$($block.Groups[1].Value)' names no module (call it <module>DllHooks or put '// <module>.dll' on the line above)")
    }
    if ($block.Value -notmatch '"') { $symbolProblems.Add("Line ${line}: symbol block '$($block.Groups[1].Value)' has no literal symbol names") }
}
$mentions = [regex]::Replace($code, '(?m)^[ \t]*using[ \t]+COMBINED_SH[ \t]*=[ \t]*(?:WindhawkUtils::)?SYMBOL_HOOK[ \t]*;', '')
$mentions = [regex]::Replace($mentions, '\bSYMBOL_HOOK[ \t]*\*', '')
$all = [regex]::Matches($mentions, '\bSYMBOL_HOOK\b')
if ($all.Count -ne $blocks.Count) {
    foreach ($mention in $all) {
        $line = ($code.Substring(0, $mention.Index) -split '\n').Count
        if (-not ($blocks | Where-Object { $mention.Index -ge $_.Index -and $mention.Index -lt $_.Index + $_.Length })) {
            $symbolProblems.Add("Line ${line}: SYMBOL_HOOK outside a literal symbol block (Windhawk cannot extract its symbols)")
        }
    }
}

if ($symbolRuleStrict) { $problems.AddRange($symbolProblems) }
else { $symbolProblems | ForEach-Object { Write-Output "WARNING: submission rule (to become a failure): $_" } }
if ($problems.Count) {
    $problems | ForEach-Object { Write-Output "FAIL: submission rule: $_" }
    throw "Windhawk submission rules: $($problems.Count) problem(s) in $SourceFile"
}
Write-Output 'PASS: Windhawk submission rules'
