# Builds GLIS on this PC and installs it. Started by "Install GLIS (Windows).bat".
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $root

function Fail($why) {
    Write-Host "`nGLIS could not be installed: $why" -ForegroundColor Red
    Read-Host "`nPress Enter to close"
    exit 1
}
function Step($what) { Write-Host "`n==> $what" -ForegroundColor Yellow }

Step "Looking for Visual Studio (C++ tools)"
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    Write-Host "Visual Studio Community (free) with the 'Desktop development with C++' workload is needed."
    Write-Host "Get it from https://visualstudio.microsoft.com/vs/community/ and tick that workload during setup."
    Fail "Visual Studio isn't installed yet."
}
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { Fail "Visual Studio is installed but the 'Desktop development with C++' workload is missing. Open Visual Studio Installer > Modify and tick it." }
Write-Host "Using $vs"

$cmake = Join-Path $vs "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path $cmake)) { $c = Get-Command cmake -ErrorAction SilentlyContinue; if ($c) { $cmake = $c.Source } }
if (-not (Test-Path $cmake)) { Fail "CMake wasn't found. In Visual Studio Installer > Modify, make sure 'C++ CMake tools for Windows' is ticked." }

$vsGit = Join-Path $vs "Common7\IDE\CommonExtensions\Microsoft\TeamFoundation\Team Explorer\Git\cmd"
if (Test-Path $vsGit) { $env:PATH = "$vsGit;$env:PATH" }
if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    Fail "git is needed to download JUCE. Install Git from https://git-scm.com/download/win, then run this again."
}

Step "Building GLIS (this takes about 5 to 15 minutes the first time)"
& $cmake -S . -B build-win -A x64 -DGLIS_BUILD_TESTS=OFF
if ($LASTEXITCODE -ne 0) { Fail "the build setup failed (see the messages above)." }
& $cmake --build build-win --config Release --parallel
if ($LASTEXITCODE -ne 0) { Fail "the build failed (see the messages above)." }

$art = Join-Path $root "build-win\GLIS_artefacts\Release"
Step "Installing"
$vst3Dir = Join-Path ${env:CommonProgramFiles} "VST3"
$appDir  = Join-Path $env:ProgramFiles "McEastlandAudio\GLIS"
New-Item -ItemType Directory -Force -Path $vst3Dir, $appDir | Out-Null
Remove-Item -Recurse -Force (Join-Path $vst3Dir "GLIS.vst3") -ErrorAction SilentlyContinue
Copy-Item -Recurse (Join-Path $art "VST3\GLIS.vst3") $vst3Dir
Copy-Item -Force (Join-Path $art "Standalone\GLIS.exe") $appDir

Write-Host @"

GLIS is installed:
  VST3: $vst3Dir\GLIS.vst3
  App:  $appDir\GLIS.exe

In Ableton Live: Options > Preferences > Plug-Ins > turn on "Use VST3 Plug-in System Folders", then click Rescan.
GLIS appears under Plug-Ins > VST3 > McEastlandAudio.
"@ -ForegroundColor Green
Read-Host "`nPress Enter to close"
