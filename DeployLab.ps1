[CmdletBinding()]
param(
    [string]$Destination = 'C:\NeuralingsLabRuntime',
    [string]$ImportTraining,
    [switch]$Fresh
)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'build\Release\NeuralingsServer.exe'
$compare = Join-Path $PSScriptRoot 'build\Release\NeuralingsCompare.exe'
if (-not (Test-Path -LiteralPath $compare -PathType Leaf)) {throw 'Rebuild the Phase 9.0 server and comparison tool first.'}
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {throw 'Run Build.ps1 -ServerOnly first.'}
if ($Fresh -and $ImportTraining) {throw 'Choose either -Fresh or -ImportTraining.'}
if (Get-NetTCPConnection -State Listen -LocalPort 5051 -ErrorAction SilentlyContinue) {
    throw 'Stop the server on port 5051 with Ctrl+C. Wait for Final save complete.'
}
$destinationPath = [IO.Path]::GetFullPath($Destination)
$training = Join-Path $destinationPath 'Training'
if (($ImportTraining -or $Fresh) -and (Test-Path -LiteralPath $training)) {
    throw 'Training already exists. Omit -Fresh and -ImportTraining for normal upgrades.'
}
if ($ImportTraining) {
    $source = (Resolve-Path -LiteralPath $ImportTraining).Path.TrimEnd('\')
    if ($destinationPath.StartsWith($source+'\',[StringComparison]::OrdinalIgnoreCase) -or $destinationPath -eq $source) {throw 'Choose a separate deployment folder.'}
    if (-not (Test-Path -LiteralPath (Join-Path $source 'neuralings_save.json') -PathType Leaf)) {throw 'Cannot find neuralings_save.json in the selected Training directory.'}
}
if (-not $Fresh -and -not $ImportTraining -and
    -not (Test-Path -LiteralPath (Join-Path $training 'neuralings_save.json')) -and
    -not (Test-Path -LiteralPath (Join-Path $training 'Reverse90\neuralings_save.json'))) {
    throw 'First deployment requires -ImportTraining PATH or -Fresh.'
}
[IO.Directory]::CreateDirectory($destinationPath) | Out-Null
if ($ImportTraining) {
    $stage = Join-Path $destinationPath ('Import-'+[guid]::NewGuid().ToString())
    Copy-Item -LiteralPath $source -Destination $stage -Recurse -Force
    Move-Item -LiteralPath $stage -Destination $training
}
Copy-Item -LiteralPath $compare -Destination $destinationPath -Force
Copy-Item -LiteralPath $exe -Destination $destinationPath -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'StartLab.cmd') -Destination $destinationPath -Force
if ($Fresh) {Write-Host "For the first launch run: cd /d `"$destinationPath`"  then  NeuralingsServer.exe --new"}
else {Write-Host "Ready. Run $destinationPath\StartLab.cmd"}
