# Opt-in clang-format helper. Reports by default; only rewrites files with -Fix.
#
#   -Scope Lines  (default) only lines changed vs -Base (staged + unstaged), plus new untracked files
#   -Scope Files  whole files that changed vs -Base, plus new untracked files
#   -Scope All    every tracked C/C++ source file
#   -Paths        explicit files to check/format (whole files); overrides -Scope
#
# Files listed in .clang-format-ignore are skipped by clang-format itself (requires clang-format 18+).
param(
    [ValidateSet("Lines", "Files", "All")][string]$Scope = "Lines",
    [string]$Base = "HEAD",
    [string[]]$Paths = @(),
    [switch]$Fix
)

# "Continue": clang-format reports violations on stderr, which "Stop" would turn into a terminating error.
$ErrorActionPreference = "Continue"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
Set-Location $root

$source_extensions = @(".h", ".hpp", ".cpp", ".inl")

function Find-ClangFormat
{
    $cmd = Get-Command clang-format -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $vswhere = Join-Path $PSScriptRoot "vswhere.exe"
    if (Test-Path $vswhere)
    {
        $vs = & $vswhere -latest -prerelease -products * -property installationPath
        if ($vs)
        {
            $candidate = Join-Path $vs "VC\Tools\Llvm\x64\bin\clang-format.exe"
            if (Test-Path $candidate) { return $candidate }
        }
    }

    $llvm = Join-Path $env:ProgramFiles "LLVM\bin\clang-format.exe"
    if (Test-Path $llvm) { return $llvm }
    return $null
}

function Test-SourceFile([string]$path)
{
    return $source_extensions -contains [System.IO.Path]::GetExtension($path).ToLowerInvariant()
}

function Get-ContentHash([string]$path)
{
    # Plain .NET: Get-FileHash isn't always loadable when launched from pwsh via powershell.exe.
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try { return [System.BitConverter]::ToString($sha.ComputeHash([System.IO.File]::ReadAllBytes((Resolve-Path $path).Path))) }
    finally { $sha.Dispose() }
}

$clang_format = Find-ClangFormat
if (-not $clang_format)
{
    Write-Host "[Format] clang-format not found (PATH, Visual Studio LLVM tools, or Program Files\LLVM)."
    exit 2
}

$version_text = "clang-format (unknown version)"
if ((& $clang_format --version) -match "version ((\d+)\.\S+)")
{
    $version_text = "clang-format $($Matches[1])"
    if ([int]$Matches[2] -lt 18)
    {
        Write-Host "[Format] Warning: $version_text is older than 18; .clang-format-ignore will not be honoured."
    }
}

# Map of file -> list of "start:end" line ranges. An empty list means "whole file".
$targets = [ordered]@{}

if ($Paths.Count -gt 0)
{
    # Via `powershell -File`, "a,b" arrives as a single string; split it ourselves.
    foreach ($p in ($Paths -split ",")) { if ($p.Trim()) { $targets[($p.Trim() -replace "\\", "/")] = @() } }
}
elseif ($Scope -eq "All")
{
    foreach ($f in (git ls-files)) { if (Test-SourceFile $f) { $targets[$f] = @() } }
}
else
{
    $current = $null
    foreach ($line in (git diff -U0 --no-color --no-ext-diff --diff-filter=AMR $Base))
    {
        if ($line -match "^\+\+\+ b/(.+)$")
        {
            $current = $Matches[1]
            if (Test-SourceFile $current) { if (-not $targets.Contains($current)) { $targets[$current] = @() } }
            else { $current = $null }
        }
        elseif ($current -and $line -match "^@@ -\S+ \+(\d+)(?:,(\d+))? @@")
        {
            $start = [int]$Matches[1]
            $count = if ($Matches[2]) { [int]$Matches[2] } else { 1 }
            if ($Scope -eq "Lines" -and $count -gt 0)
            {
                $targets[$current] += "$($start):$($start + $count - 1)"
            }
        }
    }

    # Files whose only changes are deletions have no ranges left; skip them in Lines scope.
    if ($Scope -eq "Lines")
    {
        foreach ($f in @($targets.Keys)) { if ($targets[$f].Count -eq 0) { $targets.Remove($f) } }
    }

    foreach ($f in (git ls-files --others --exclude-standard)) { if (Test-SourceFile $f) { $targets[$f] = @() } }
}

if ($targets.Count -eq 0)
{
    Write-Host "[Format] Nothing to check."
    exit 0
}

$mode_label = if ($Fix) { "Fixing" } else { "Checking" }
Write-Host "[Format] $mode_label $($targets.Count) file(s) [scope: $(if ($Paths.Count) { 'Paths' } else { $Scope })] with $version_text"

$dirty_files = 0
$total_warnings = 0
foreach ($file in $targets.Keys)
{
    if (-not (Test-Path $file)) { continue }

    $cf_args = @("--style=file")
    foreach ($range in $targets[$file]) { $cf_args += "--lines=$range" }

    if ($Fix)
    {
        $before = Get-ContentHash $file
        & $clang_format @cf_args -i $file
        if ((Get-ContentHash $file) -ne $before)
        {
            $dirty_files++
            Write-Host "  formatted $file"
        }
    }
    else
    {
        $output = (& $clang_format @cf_args --dry-run $file 2>&1 | Out-String)
        $count = ([regex]::Matches($output, "warning:")).Count
        if ($count -gt 0)
        {
            $dirty_files++
            $total_warnings += $count
            $first = [regex]::Match($output, ":(\d+):\d+: warning")
            $at = if ($first.Success) { ":$($first.Groups[1].Value)" } else { "" }
            Write-Host "  $file$at  ($count)"
        }
    }
}

if ($Fix)
{
    Write-Host "[Format] Rewrote $dirty_files file(s). Review with 'git diff' before committing."
    exit 0
}

if ($dirty_files -gt 0)
{
    Write-Host "[Format] $total_warnings suggestion(s) in $dirty_files file(s). Run with -Fix to apply, or wrap deliberate layout in // clang-format off/on."
    exit 1
}

Write-Host "[Format] Clean."
exit 0
