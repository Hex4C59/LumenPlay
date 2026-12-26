#Requires -Version 7.0
[CmdletBinding()]
param([switch] $BuildPlayer)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$cache = $env:CACHE_ROOT ?? 'E:\Cache'
$run = [guid]::NewGuid().ToString('N')
$build = Join-Path $cache 'Build\LumenPlay'
$samples = Join-Path $cache "Temp\LumenPlay\$run"
$results = Join-Path $cache "TestResults\LumenPlay\$run"
$qt = $env:QT_ROOT ?? 'D:\Dev\SDKs\Qt\6.8.3\msvc2022_64'
$vcvars = $env:VCVARS64 ?? 'D:\APP\code\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat'

function Invoke-Tool([string] $File, [string[]] $Arguments, [string] $Directory, [int] $Seconds = 60) {
    $start = [Diagnostics.ProcessStartInfo]::new($File)
    $start.UseShellExecute = $false
    $start.WorkingDirectory = $Directory
    foreach ($arg in $Arguments) { $start.ArgumentList.Add($arg) }
    $process = [Diagnostics.Process]::Start($start)
    try {
        if (-not $process.WaitForExit($Seconds * 1000)) {
            $process.Kill($true)
            $process.WaitForExit()
            throw "$File 超时（$Seconds 秒）"
        }
        if ($process.ExitCode -ne 0) { throw "$File 失败，退出码 $($process.ExitCode)" }
    } finally {
        $process.Dispose()
    }
}

function Build-Target([string] $Project, [string] $Directory) {
    $out = Join-Path $Directory 'bin'
    New-Item -ItemType Directory -Path $out -Force | Out-Null
    # -after 覆盖原工程的仓内 DESTDIR；Makefile、moc、uic 均在外置工作目录生成。
    Invoke-Tool "$qt\bin\qmake.exe" @("$root\$Project", '-after', 'DESTDIR=bin') $Directory
    Invoke-Tool 'nmake.exe' @('/nologo', '/s', 'release') $Directory 300
    return $out
}

function Assert-RegressionReport([string] $Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "缺少本次报告：$Path" }
    $xml = [xml]::new()
    $xml.Load($Path)
    if ($xml.SelectSingleNode("//Incident[@type!='pass'] | //Message[@type='skip']")) {
        throw "存在未通过或跳过的用例：$Path"
    }
    # initTestCase 和 cleanupTestCase 通过并不意味着真正跑过回归。
    foreach ($case in 'playlistRequests', 'seekPreviewAndStop', 'muteRestore', 'decodeStopErrorReplay') {
        if (-not $xml.SelectSingleNode("/TestCase/TestFunction[@name='$case']/Incident[@type='pass']")) {
            throw "缺少必测项 $case 的通过记录：$Path"
        }
    }
}

foreach ($file in 'bin\qmake.exe', 'bin\Qt6Test.dll', 'lib\Qt6Test.lib', 'plugins\platforms\qoffscreen.dll') {
    if (-not (Test-Path -LiteralPath "$qt\$file" -PathType Leaf)) { throw "请检查 QT_ROOT，缺少 $qt\$file" }
}
$mediaDlls = 'SDL2.dll', 'avcodec-59.dll', 'avdevice-59.dll', 'avfilter-8.dll', 'avformat-59.dll',
             'avutil-57.dll', 'postproc-56.dll', 'swresample-4.dll', 'swscale-6.dll'
foreach ($dll in $mediaDlls) {
    if (-not (Test-Path -LiteralPath "$root\bin\$dll" -PathType Leaf)) { throw "缺少配套运行库 bin\$dll" }
}
$ffmpeg = (Get-Command ffmpeg.exe -CommandType Application).Source
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
    if (-not (Test-Path -LiteralPath $vcvars -PathType Leaf)) { throw "请检查 VCVARS64：$vcvars" }
    $settings = & $env:ComSpec /d /c "call `"$vcvars`" >nul && set"
    if ($LASTEXITCODE -ne 0) { throw '初始化 MSVC x64 环境失败' }
    foreach ($line in $settings) {
        if ($line -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2]) }
    }
}
New-Item -ItemType Directory -Path $samples, $results | Out-Null
$env:TEMP = $env:TMP = $samples
# 已初始化的开发者终端也可能被 Git Bash 的同名 link.exe 抢占。
$msvc = Split-Path -Parent (Get-Command cl.exe -CommandType Application).Source
$env:PATH = "$msvc;$qt\bin;$env:PATH"
Write-Host "样本：$samples"
Write-Host "报告：$results\regression.xml"

$testBin = Build-Target 'tests\regression.pro' "$build\regression"
if ($BuildPlayer) {
    $playerBin = Build-Target 'lumenplay.pro' "$build\player"
    foreach ($dll in $mediaDlls) { Copy-Item -LiteralPath "$root\bin\$dll" -Destination $playerBin }
    Invoke-Tool "$qt\bin\windeployqt.exe" @('--no-translations', '--no-compiler-runtime', 'LumenPlay.exe') $playerBin
    Write-Host "桌面手验程序：$playerBin\LumenPlay.exe"
}

# 生成器与播放器的 FFmpeg 相互独立，样本不依赖联网或个人媒体。
Invoke-Tool $ffmpeg @('-nostdin', '-v', 'error', '-f', 'lavfi', '-i', 'sine=frequency=440:duration=12',
                      '-c:a', 'pcm_s16le', 'tone.wav') $samples
Invoke-Tool $ffmpeg @('-nostdin', '-v', 'error', '-f', 'lavfi', '-i', 'testsrc2=size=320x180:rate=25:duration=12',
                      '-i', 'tone.wav', '-c:v', 'libx264', '-preset', 'ultrafast', '-g', '25', '-c:a', 'aac', 'clip.mp4') $samples
Set-Content -LiteralPath "$samples\invalid.mp4" -Value 'not a media file' -Encoding ascii

$env:PATH = "$qt\bin;$root\bin;$env:PATH"
$report = Join-Path $results 'regression.xml'
$textLog = Join-Path $results 'regression.txt'
Write-Host 'AC-04 会主动打开 invalid.mp4，预期 FFmpeg 报无效媒体。'
try {
    Invoke-Tool "$testBin\tst_regression.exe" @('-o', "$textLog,txt", '-o', "$report,xml") $samples 60
} finally {
    # Windows 下 Qt Test 的控制台输出可能无法传回调用方，失败时也展示断言位置。
    if (Test-Path -LiteralPath $textLog) { Get-Content -LiteralPath $textLog }
}
Assert-RegressionReport $report
Write-Host 'AC-01～04 自动化通过；AC-05 请单独记录桌面手验。'
