param([string]$Exe = "$PSScriptRoot\..\x64\Release\explorer_tool.exe")
$ErrorActionPreference = 'Stop'
function Test-CommandLine([string]$Arguments, [int[]]$Codes, [string]$Pattern) {
    $info = [Diagnostics.ProcessStartInfo]::new((Resolve-Path $Exe).Path, $Arguments)
    $info.UseShellExecute = $false
    $info.RedirectStandardOutput = $true
    $info.StandardOutputEncoding = [Text.Encoding]::UTF8
    $process = [Diagnostics.Process]::Start($info)
    try {
        if (!$process.WaitForExit(5000)) { throw "$Arguments timed out" }
        $message = $process.StandardOutput.ReadToEnd().Trim()
        if ($process.ExitCode -notin $Codes -or $message -notmatch $Pattern) {
            throw "$Arguments exited $($process.ExitCode) with '$message'"
        }
        Write-Host "PASS $Arguments ($($process.ExitCode))"
    } finally { $process.Dispose() }
}
foreach ($option in '/help','-h','/?') { Test-CommandLine $option 0 '重启工具' }
foreach ($option in '/status','-st') { Test-CommandLine $option @(0,1) '桌面外壳(正在运行，PID [0-9]+|未运行)' }
Test-CommandLine '/invalid' 2 '未知参数'
Test-CommandLine '/status /help' 2 '只指定一个参数'
