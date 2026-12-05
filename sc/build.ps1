# Builds sc\bin\T154SharedCockpit.exe (+ sc\tests\bin\T154SC.Tests.exe with -Tests). Needs VS 2022 Build Tools
# (Roslyn csc) and .NET Framework 4.8 (Windows). No NuGet, no SDK project files.
param([switch]$Tests)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$csc = Get-ChildItem 'C:\Program Files*\Microsoft Visual Studio\*\*\MSBuild\Current\Bin\Roslyn\csc.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $csc) { throw 'Roslyn csc.exe not found (install VS 2022 Build Tools)' }
$fw = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319"
$refs = @('System.dll','System.Core.dll','System.Drawing.dll','System.Windows.Forms.dll') | ForEach-Object { "/r:$fw\$_" }
$src = Get-ChildItem "$here\src\*.cs" | ForEach-Object FullName
$bin = Join-Path $here 'bin'
New-Item -ItemType Directory -Force $bin | Out-Null
& $csc.FullName /nologo /langversion:7.3 /optimize+ /platform:x64 /target:winexe /out:"$bin\T154SharedCockpit.exe" @refs @src
if ($LASTEXITCODE) { throw "app build failed" }
Copy-Item 'C:\MSFS 2024 SDK\SimConnect SDK\lib\SimConnect.dll' $bin -Force
Copy-Item "$here\sync.cfg","$here\sc_map.csv","$here\native_sync.csv","$here\inputs.csv" $bin -Force
Write-Host "built $bin\T154SharedCockpit.exe"
if ($Tests) {
  $tbin = Join-Path $here 'tests\bin'
  New-Item -ItemType Directory -Force $tbin | Out-Null
  $tsrc = Get-ChildItem "$here\tests\*.cs" | ForEach-Object FullName
  & $csc.FullName /nologo /langversion:7.3 /platform:x64 /target:exe /main:T154SC.Tests.Program /out:"$tbin\T154SC.Tests.exe" @refs @src @tsrc
  if ($LASTEXITCODE) { throw "test build failed" }
  Write-Host "built $tbin\T154SC.Tests.exe"
}
