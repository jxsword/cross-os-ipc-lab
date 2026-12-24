param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot)
)

$ErrorActionPreference = 'Stop'
$failures = New-Object System.Collections.Generic.List[string]

# 1. Pure C source extension policy (ignore build outputs / .git).
$forbiddenExt = @('.cpp', '.cc', '.cxx', '.c++', '.hpp', '.hh', '.hxx', '.inl', '.ipp', '.mpp', '.ixx')
$allFiles = Get-ChildItem -LiteralPath $Root -Recurse -File -Force | Where-Object {
    $_.FullName -notmatch '[\\/](build|\.git|out)[\\/]'
}
foreach ($f in $allFiles) {
    if ($forbiddenExt -contains $f.Extension.ToLowerInvariant()) {
        $failures.Add("Forbidden C++ file: $($f.FullName)")
    }
}

# 2. At least one C source must exist.
$cFiles = @($allFiles | Where-Object { $_.Extension -ieq '.c' })
if ($cFiles.Count -eq 0) {
    $failures.Add('No .c source files found.')
}

# 3. CMake must not enable C++ and top-level project must declare LANGUAGES C only.
$cmakeFiles = @($allFiles | Where-Object { $_.Name -eq 'CMakeLists.txt' -or $_.Extension -ieq '.cmake' })
$allowedSystemLibs = @(
    'kernel32', 'user32', 'gdi32', 'advapi32', 'shell32', 'ole32', 'oleaut32', 'uuid',
    'ws2_32', 'rpcrt4', 'userenv', 'secur32', 'shlwapi', 'version', 'ntdll', 'bcrypt',
    'crypt32', 'winmm', 'comctl32', 'comdlg32', 'mpr', 'netapi32', 'iphlpapi', 'psapi',
    'dbghelp', 'wbemuuid', 'oleacc', 'propsys', 'shcore'
)
foreach ($f in $cmakeFiles) {
    $text = Get-Content -LiteralPath $f.FullName -Raw -Encoding UTF8
    if ($text -match '(?im)^\s*enable_language\s*\(\s*CXX') {
        $failures.Add("enable_language(CXX) is forbidden: $($f.FullName)")
    }
    if ($text -match 'LANGUAGES[^)]*\bCXX\b') {
        $failures.Add("CXX language detected in project(): $($f.FullName)")
    }
    # Inspect target_link_libraries items for third-party libraries.
    foreach ($line in ($text -split "`n")) {
        if ($line -match '^\s*target_link_libraries\s*\(([^)]*)\)') {
            $inner = $Matches[1]
            $tokens = @($inner -split '\s+' | Where-Object { $_ -and $_ -notmatch '^\$<' })
            # first token is the target name; skip it
            if ($tokens.Count -gt 1) {
                foreach ($tok in $tokens[1..($tokens.Count - 1)]) {
                    $t = $tok.Trim()
                    if ($t -in @('PRIVATE', 'PUBLIC', 'INTERFACE', 'DEBUG', 'RELEASE', 'OPTIMIZED', 'GENERAL')) { continue }
                    if ($t -match '^ipc_|^[A-Za-z_][A-Za-z0-9_]*$' -and ($allowedSystemLibs -contains $t.ToLowerInvariant() -or $t -match '^ipc_')) { continue }
                    if ($t -match '^[A-Za-z_][A-Za-z0-9_]*$') {
                        $failures.Add("Target link library '$t' is not in the system whitelist/project prefix (ipc_): $($f.FullName)")
                    }
                }
            }
        }
    }
}

# 4. C sources must not include C++ standard headers.
$forbiddenIncludes = @('iostream', 'vector', 'string', 'map', 'unordered_map', 'memory', 'thread', 'mutex', 'atomic', 'filesystem', 'algorithm', 'functional', 'cstdio', 'cstdlib')
foreach ($f in $cFiles) {
    $text = Get-Content -LiteralPath $f.FullName -Raw -Encoding UTF8
    foreach ($inc in $forbiddenIncludes) {
        if ($text -match ("(?m)^\s*#\s*include\s*<\s*" + [regex]::Escape($inc) + "\s*>")) {
            $failures.Add("C++ header <$inc> included in $($f.FullName)")
        }
    }
}

if ($failures.Count -gt 0) {
    Write-Output "Pure-C check FAILED ($($failures.Count) issue(s)):"
    foreach ($msg in $failures) { Write-Output "  - $msg" }
    exit 1
}
Write-Output "Pure-C check PASSED: $($cFiles.Count) C file(s), no C++ sources, no third-party link libraries."
exit 0
