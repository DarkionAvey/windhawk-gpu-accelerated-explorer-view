# The source rules of the windhawk-mods pull request checks (its
# .github/pr_validation.py and extract_mod_symbols.py), checked before
# compiling. Every broken rule is a failure and blocks the build, also those
# that only hold a pull request for manual review there. Also this
# repository's own rule: no references to its files.
param([Parameter(Mandatory)][string]$SourceFile)
$ErrorActionPreference = 'Stop'
$problems = [Collections.Generic.List[string]]::new()
$path = (Resolve-Path -LiteralPath $SourceFile).ProviderPath
$bytes = [IO.File]::ReadAllBytes($path)
if ($bytes.Count -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) { $problems.Add('Line 1: starts with a UTF-8 BOM') }
# Words the check holds for manual review, in code and in comments.
$held = '\b(WindhawkUtils\s*::\s*detail|WH_MOD|Wh_Find(First|Next|Close)Symbol|noUndecoratedSymbols|onlineCacheUrl|' +
    'WH_HOOK_SYMBOLS_OPTIONS|Wh_SetFunctionHookT|__ptr64|__try)\b|(^|,)\s*GWLP?_WNDPROC\b'
$number = 0
$inSettings = $false
foreach ($line in [IO.File]::ReadLines($path)) {
    ++$number
    # Settings are YAML: an unquoted value with ': ' (or ending in ':') does not parse.
    if ($line -match '^// ==/?WindhawkModSettings==') { $inSettings = $line -notmatch '==/' }
    elseif ($inSettings -and $line -match '^\s*(-\s+)?[\w$]+:\s+(?<value>[^''"].*)$' -and
        ($Matches['value'] -match ':\s' -or $Matches['value'] -match ':\s*(\*/)?$')) {
        $problems.Add("Line ${number}: a settings value has an unquoted ':' (YAML cannot parse it)")
    }
    if ($line -cmatch $held -and $line -notmatch 'GetWindowLong(Ptr)?[AW]?\s*\([^,]+,\s*GWLP?_WNDPROC\s*\)') {
        $problems.Add("Line ${number}: '$($Matches[0].Trim())' needs manual review")
    }
    if ($line -match '[\p{Cf}\p{Cc}\p{Zs}-[ \t]]') { $problems.Add("Line ${number}: has a control character or a non-standard space") }
    if ($line.Length -gt 4096) { $problems.Add("Line ${number}: is longer than 4096 characters") }
    # The Windhawk repository does not have this repository's files. Links are not references.
    if (($line -replace 'https?://\S+', '') -match '(?<![\w/.-])(docs|tests|tools|scripts|previous-versions)/\w|\w-(smoke|fixture)\.h\b|\b(AGENTS|CHANGELOG|THEMING)\.md\b') {
        $problems.Add("Line ${number}: refers to a file of this repository ($($Matches[0])); write the fact in the comment instead")
    }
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
$symbolProblems = [Collections.Generic.List[string]]::new()
$text = [IO.File]::ReadAllText($path).Replace("`r`n", "`n") # As Git gives it to the check.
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
    if ($named -and $commented) { $symbolProblems.Add("Line ${line}: symbol block '$($block.Groups[1].Value)' names its module twice (use the name or the comment)") }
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

$problems.AddRange($symbolProblems)
if ($problems.Count) {
    $problems | ForEach-Object { Write-Output "FAIL: submission rule: $_" }
    throw "Windhawk submission rules: $($problems.Count) problem(s) in $SourceFile"
}
Write-Output 'PASS: Windhawk submission rules'
