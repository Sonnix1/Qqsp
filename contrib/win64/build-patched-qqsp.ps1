[CmdletBinding()]
param(
    [string]$Root = (Get-Location).Path,
    [string]$Source = '',
    [string]$Qt = '',
    [string]$VS = '',
    [string]$Work = '',
    [string]$CMake = '',
    [string]$ExistingRuntime = '',
    [switch]$SkipDeploy
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$Root = (Resolve-Path -LiteralPath $Root).Path
if (!$Qt) { $Qt = Join-Path $Root 'qt\5.15.2\msvc2019_64' }
if (!$VS) { $VS = Join-Path $Root 'vs2019' }
if (!$Work) { $Work = Join-Path $Root 'qqsp-cumulative-fix-v3' }
# Fall back to the previously used build root if necessary.
if (!(Test-Path $Qt) -and (Test-Path 'F:\qsbuild\qt\5.15.2\msvc2019_64')) { $Qt = 'F:\qsbuild\qt\5.15.2\msvc2019_64' }
if (!(Test-Path $VS) -and (Test-Path 'F:\qsbuild\vs2019')) { $VS = 'F:\qsbuild\vs2019' }
if (!$Source) {
    $candidates = @($Root, (Join-Path $Root 'src'))
    foreach ($dir in @($Root, (Join-Path $Root 'src'))) {
        if (Test-Path $dir) {
            $candidates += @(Get-ChildItem -LiteralPath $dir -Directory | ForEach-Object FullName)
        }
    }
    $found = @($candidates | Select-Object -Unique | Where-Object { Test-Path (Join-Path $_ 'Qqsp.pro') })
    if ($found.Count -ne 1) { throw "Expected one QQSP source directory; specify -Source explicitly. Found: $($found -join ', ')" }
    $Source = $found[0]
}
$Source = (Resolve-Path -LiteralPath $Source).Path
$Qt = (Resolve-Path -LiteralPath $Qt).Path
$Work = [IO.Path]::GetFullPath($Work)
$pro = Join-Path $Source 'Qqsp.pro'
$header = Join-Path $Source 'qsp\declarations.h'
$handler = Join-Path $Source 'qspwebengineurlschemehandler.cpp'
$webbox = Join-Path $Source 'qspwebbox.cpp'
$qmake = Join-Path $Qt 'bin\qmake.exe'
$deploy = Join-Path $Qt 'bin\windeployqt.exe'
$vcvars = Join-Path $VS 'VC\Auxiliary\Build\vcvars64.bat'
foreach ($f in @($pro,$header,$handler,$webbox,$qmake,$vcvars)) { if (!(Test-Path -LiteralPath $f -PathType Leaf)) { throw "Missing: $f" } }
if (!$SkipDeploy -and !$ExistingRuntime -and !(Test-Path -LiteralPath $deploy)) { throw "Missing: $deploy" }
if ($ExistingRuntime) { $ExistingRuntime = (Resolve-Path -LiteralPath $ExistingRuntime).Path; if (!(Test-Path (Join-Path $ExistingRuntime 'Qt5WebEngineCore.dll'))) { throw 'ExistingRuntime must be the directory of the working codec-enabled player.' } }
if (!$CMake) {
    $cmd = Get-Command cmake.exe -ErrorAction SilentlyContinue
    $bundled = Join-Path $VS 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    if ($cmd) { $CMake = $cmd.Source }
    elseif (Test-Path -LiteralPath $bundled -PathType Leaf) { $CMake = $bundled }
    else {
        $toolsDir = Join-Path $Root 'tools'
        $cmakeName = 'cmake-3.31.8-windows-x86_64'
        $CMake = Join-Path $toolsDir "$cmakeName\bin\cmake.exe"
        if (!(Test-Path -LiteralPath $CMake -PathType Leaf)) {
            New-Item -ItemType Directory -Path $toolsDir -Force | Out-Null
            $zip = Join-Path $toolsDir "$cmakeName.zip"
            $url = "https://github.com/Kitware/CMake/releases/download/v3.31.8/$cmakeName.zip"
            Write-Host 'Downloading portable CMake 3.31.8...' -ForegroundColor Cyan
            Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $zip
            Expand-Archive -LiteralPath $zip -DestinationPath $toolsDir -Force
            Remove-Item -LiteralPath $zip
        }
    }
}
$CMake = (Resolve-Path -LiteralPath $CMake).Path
Write-Host "Using CMake: $CMake"
$run = Join-Path $Work ([DateTime]::Now.ToString('yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $run -Force | Out-Null
$log = Join-Path $run 'build.log'
$utf8 = New-Object System.Text.UTF8Encoding($false)
function Write-Text($path,$value) { [IO.File]::WriteAllText($path,$value,$utf8) }
function Run-Native([string]$exe,[string[]]$arguments) {
    Write-Host "`n> $exe $($arguments -join ' ')" -ForegroundColor Cyan
    Add-Content -LiteralPath $log -Value "`n> $exe $($arguments -join ' ')"
    $saved = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        & $exe @arguments 2>&1 | ForEach-Object { $_.ToString() } | Tee-Object -FilePath $log -Append | Out-Host
        $code = $LASTEXITCODE
    } finally { $ErrorActionPreference = $saved }
    if ($code -ne 0) { throw "Exit code $code from $exe. Log: $log" }
}
$changed = $false
try {
    # Import the x64 MSVC environment into this PowerShell process.
    $envLines = & cmd.exe /d /s /c ('""' + $vcvars + '" >nul && set"')
    if ($LASTEXITCODE -ne 0) { throw 'vcvars64.bat failed' }
    foreach ($line in $envLines) { if ($line -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($Matches[1],$Matches[2],'Process') } }
    if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') { throw 'MSVC x64 environment was not initialized.' }
    $env:PATH = (Join-Path $Qt 'bin') + ';' + $env:PATH
    $nmake = (Get-Command nmake.exe -ErrorAction Stop).Source
    $archive = Join-Path $run 'oniguruma.zip'
    Invoke-WebRequest -UseBasicParsing -Uri 'https://github.com/kkos/oniguruma/archive/refs/tags/v6.9.10.zip' -OutFile $archive
    Expand-Archive -LiteralPath $archive -DestinationPath $run
    $onigSrc = Join-Path $run 'oniguruma-6.9.10'
    $onigBuild = Join-Path $run 'onig-build'
    $prefix = Join-Path $run 'onig-install'
    Run-Native $CMake @('-S',$onigSrc,'-B',$onigBuild,'-G','NMake Makefiles','-DCMAKE_BUILD_TYPE=Release',"-DCMAKE_INSTALL_PREFIX=$prefix",'-DBUILD_SHARED_LIBS=OFF','-DMSVC_STATIC_RUNTIME=OFF','-DBUILD_TEST=OFF','-DINSTALL_DOCUMENTATION=OFF','-DINSTALL_EXAMPLES=OFF')
    Run-Native $CMake @('--build',$onigBuild,'--target','install')
    $include = Join-Path $prefix 'include'
    $lib = @(Get-ChildItem -LiteralPath $prefix -Recurse -File -Filter '*.lib' | Where-Object { $_.BaseName -in @('onig','onig_s','libonig') })
    if ($lib.Count -ne 1 -or !(Test-Path (Join-Path $include 'oniguruma.h'))) { throw 'Cannot locate installed static library/header.' }
    $incQ = $include.Replace('\','/')
    $libQ = $lib[0].FullName.Replace('\','/')
    $build = Join-Path $run 'qqsp-build'
    New-Item -ItemType Directory -Path $build | Out-Null
    Push-Location $build
    try {
        Run-Native $qmake @($pro,'-spec','win32-msvc','CONFIG+=release','CONFIG-=debug','CONFIG-=debug_and_release','CONFIG+=external_oniguruma',"ONIG_INCLUDE=$incQ","ONIG_LIB=$libQ",'QMAKE_POST_LINK=')
        Run-Native $nmake @('/NOLOGO')
    } finally { Pop-Location }
    $exe = @(Get-ChildItem -LiteralPath $build -Recurse -File -Filter 'Qqsp.exe')
    if ($exe.Count -ne 1) { throw 'Expected exactly one Qqsp.exe in clean build directory.' }
    $out = Join-Path $run 'player'
    New-Item -ItemType Directory -Path $out | Out-Null
    if ($ExistingRuntime) {
        # Preserve the exact working custom QtWebEngine runtime and its resources.
        Get-ChildItem -LiteralPath $ExistingRuntime -Force | Copy-Item -Destination $out -Recurse -Force
    }
    $outExe = Join-Path $out 'Qqsp.exe'
    Copy-Item -LiteralPath $exe[0].FullName -Destination $outExe -Force
    if (!$SkipDeploy -and !$ExistingRuntime) { Run-Native $deploy @('--release','--dir',$out,$outExe) }
    if (!$SkipDeploy -and !(Test-Path (Join-Path $out 'Qt5WebEngineCore.dll'))) { throw 'QtWebEngine runtime not found in output.' }
    Write-Host "`nSUCCESS: $outExe`nBuild log: $log`nSource tree unchanged" -ForegroundColor Green
} finally { }
