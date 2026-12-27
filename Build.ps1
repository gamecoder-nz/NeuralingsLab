param([switch]$ServerOnly)
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot
function Invoke-Checked($Program, $Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) {throw "$Program failed with code $LASTEXITCODE"}
}
$viewer = if ($ServerOnly) { "OFF" } else { "ON" }
$options = @("-S", ".", "-B", "build", "-DNEURALINGS_BUILD_VIEWER=$viewer", "-DNEURALINGS_BUILD_TESTS=ON")
if (-not (Test-Path build/CMakeCache.txt)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) {throw "Install Visual Studio with Desktop development with C++."}
    $installed = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion
    if (-not $installed) {throw "No Visual Studio C++ compiler found."}
    $major = ($installed -split '\.')[0]
    $help = cmake --help | Out-String
    if ($help -notmatch "(Visual Studio $major [0-9]+)") {throw "Your CMake installation cannot generate a project for Visual Studio $major."}
    $options += @("-G", $Matches[1], "-A","x64")
}
Invoke-Checked "cmake" $options
Invoke-Checked "cmake" @("--build","build","--config","Release","--parallel","4")
Invoke-Checked "ctest" @("--test-dir","build","-C","Release","--output-on-failure")
