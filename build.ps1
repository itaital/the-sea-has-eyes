<#
  Standalone build for the portable simulation, tests, tuning probe and Win32 greybox.
  Uses the locally installed MSVC (Visual Studio 2017+ with the C++ workload); nothing is downloaded.

  .\build.ps1            build everything into .\Build
  .\build.ps1 -Test      build, then run the test suite
  .\build.ps1 -Probe     build, then print the tuning probe table
#>
param(
	[switch]$Test,
	[switch]$Probe
)
$ErrorActionPreference = 'Stop'
$Root = $PSScriptRoot
$Out = Join-Path $Root 'Build'
New-Item -ItemType Directory -Force -Path $Out | Out-Null

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vcvars = $null
if (Test-Path $vswhere) {
	$install = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
	if ($install) { $vcvars = Join-Path $install 'VC\Auxiliary\Build\vcvars64.bat' }
}
if (-not $vcvars -or -not (Test-Path $vcvars)) {
	$vcvars = Get-ChildItem 'C:\Program Files\Microsoft Visual Studio' -Recurse -Filter vcvars64.bat -ErrorAction SilentlyContinue |
		Select-Object -First 1 -ExpandProperty FullName
}
if (-not $vcvars) { throw 'MSVC (vcvars64.bat) not found. Install Visual Studio with "Desktop development with C++".' }

$Sim = 'Source\TheSeaHasEyes\Sim\SeaEncounter.cpp Source\TheSeaHasEyes\Sim\SeaReplay.cpp'
$Flags = '/nologo /std:c++20 /EHsc /W4 /WX /permissive- /O2 /fp:precise /utf-8 /DUNICODE /D_UNICODE'
$Builds = @(
	"cl $Flags /FeBuild\SeaTests.exe /FoBuild\ Tests\SeaTests.cpp $Sim",
	"cl $Flags /FeBuild\SeaProbe.exe /FoBuild\ Tools\SeaProbe.cpp $Sim",
	"cl $Flags /FeBuild\SeaGreybox.exe /FoBuild\ Harness\SeaGreybox.cpp $Sim /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib"
)
$Script = "@echo off`r`ncall `"$vcvars`" >nul || exit /b 1`r`ncd /d `"$Root`"`r`n"
foreach ($b in $Builds) { $Script += "$b || exit /b 1`r`n" }
$Bat = Join-Path $Out 'build.cmd'
Set-Content -Path $Bat -Value $Script -Encoding ASCII
& $env:ComSpec /c "`"$Bat`""
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }
Write-Host 'Build OK -> Build\SeaTests.exe, Build\SeaProbe.exe, Build\SeaGreybox.exe'

if ($Test) {
	Push-Location $Root
	try { & (Join-Path $Out 'SeaTests.exe'); if ($LASTEXITCODE -ne 0) { throw "Tests failed ($LASTEXITCODE)" } }
	finally { Pop-Location }
}
if ($Probe) { & (Join-Path $Out 'SeaProbe.exe') }
