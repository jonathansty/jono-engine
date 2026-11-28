param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$WorkDir,
    [Parameter(Mandatory = $true)][string]$Target,
    [Parameter(Mandatory = $true)][string]$Config,
    [int]$Seconds = 5,
    [string]$AppArgs = ""
)

Add-Type @"
using System;
using System.Text;
using System.Runtime.InteropServices;

public static class BootTestWin32
{
    public const uint WM_CLOSE = 0x0010;
    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);

    [DllImport("user32.dll")]
    public static extern bool IsWindowVisible(IntPtr hWnd);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetWindowText(IntPtr hWnd, StringBuilder lpString, int nMaxCount);

    [DllImport("user32.dll")]
    public static extern bool PostMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);
}
"@

$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = $Exe
$psi.WorkingDirectory = $WorkDir
if ($AppArgs.Length -gt 0) { $psi.Arguments = $AppArgs }
$psi.UseShellExecute = $false
$psi.CreateNoWindow = $false
$psi.RedirectStandardOutput = $true
$psi.RedirectStandardError = $true

$proc = New-Object System.Diagnostics.Process
$proc.StartInfo = $psi

$stdoutLines = New-Object System.Collections.Generic.List[string]
$stderrLines = New-Object System.Collections.Generic.List[string]

$outEvent = Register-ObjectEvent -InputObject $proc -EventName OutputDataReceived -Action {
    if ($null -ne $EventArgs.Data) { $Event.MessageData.Add($EventArgs.Data) }
} -MessageData $stdoutLines

$errEvent = Register-ObjectEvent -InputObject $proc -EventName ErrorDataReceived -Action {
    if ($null -ne $EventArgs.Data) { $Event.MessageData.Add($EventArgs.Data) }
} -MessageData $stderrLines

$null = $proc.Start()
$proc.BeginOutputReadLine()
$proc.BeginErrorReadLine()

$early = $proc.WaitForExit($Seconds * 1000)

$appHwnd = [IntPtr]::Zero
$appTitle = ""
$closedCleanly = $false

if (-not $early)
{
    $targetPid = [uint32]$proc.Id
    [BootTestWin32]::EnumWindows({
        param($h, $l)
        $winPid = [uint32]0
        [BootTestWin32]::GetWindowThreadProcessId($h, [ref]$winPid) | Out-Null
        if ($winPid -eq $targetPid -and [BootTestWin32]::IsWindowVisible($h))
        {
            $sb = New-Object System.Text.StringBuilder 256
            [BootTestWin32]::GetWindowText($h, $sb, 256) | Out-Null
            $t = $sb.ToString()
            if ($t.Length -gt 0)
            {
                $script:appHwnd = $h
                $script:appTitle = $t
            }
        }
        return $true
    }, [IntPtr]::Zero) | Out-Null

    if ($appHwnd -ne [IntPtr]::Zero)
    {
        [BootTestWin32]::PostMessage($appHwnd, [BootTestWin32]::WM_CLOSE, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
        $closedCleanly = $proc.WaitForExit(3000)
    }

    if (-not $closedCleanly)
    {
        $proc.Kill()
        $proc.WaitForExit()
    }
}
else
{
    $proc.WaitForExit()
}

Unregister-Event -SourceIdentifier $outEvent.Name -ErrorAction SilentlyContinue
Unregister-Event -SourceIdentifier $errEvent.Name -ErrorAction SilentlyContinue
Remove-Job -Id $outEvent.Id, $errEvent.Id -Force -ErrorAction SilentlyContinue

$outPath = Join-Path $env:TEMP "${Target}_boot_stdout.txt"
$errPath = Join-Path $env:TEMP "${Target}_boot_stderr.txt"
Set-Content -Path $outPath -Value $stdoutLines -ErrorAction SilentlyContinue
Set-Content -Path $errPath -Value $stderrLines -ErrorAction SilentlyContinue

$exitCode = $proc.ExitCode
Write-Output "[BootTest] $Target ($Config): ExitedEarly=$early ClosedCleanly=$closedCleanly Window='$appTitle' ExitCode=$exitCode"

$hasStderr = ($stderrLines | Where-Object { $_.Trim().Length -gt 0 }).Count -gt 0
if ($early -or $hasStderr -or ($appHwnd -eq [IntPtr]::Zero))
{
    if ($appHwnd -eq [IntPtr]::Zero -and -not $early)
    {
        Write-Output "[BootTest] WARNING: No visible titled window was detected."
    }
    Write-Output "--- STDOUT (tail 25) ---"
    $stdoutLines | Select-Object -Last 25
    if ($hasStderr)
    {
        Write-Output "--- STDERR ---"
        $stderrLines
    }
    exit 1
}

Write-Output "[BootTest] OK (0 stderr)"
exit 0
