# Set up the pinned source dependencies for Neuralings Lab.
# Run from the extracted project: powershell -File .\SetupDependencies.ps1
param([switch]$ServerOnly)
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

function Invoke-Git {
    & git @args
    if ($LASTEXITCODE -ne 0) { throw "Git failed: git $args" }
}
if (-not (Test-Path ".git")) {
    Invoke-Git init
}
Invoke-Git submodule update --init --recursive
function Add-Dependency($Path, $Url, $Tag, $Marker) {
    if (Test-Path (Join-Path $Path $Marker)) {
        Write-Host "Already present: $Path (left unchanged)"
        return
    }
    if (Test-Path $Path) {
        throw "Incomplete dependency folder: $Path. Move it aside or repair its submodule before retrying."
    }
    Invoke-Git submodule add $Url $Path
    Invoke-Git -C $Path checkout $Tag
    Invoke-Git add -- $Path .gitmodules
}
Add-Dependency "Dependencies/eigen" "https://gitlab.com/libeigen/eigen.git" "3.4.0" "Eigen/Dense"
Add-Dependency "Dependencies/json" "https://github.com/nlohmann/json.git" "v3.11.3" "single_include/nlohmann/json.hpp"
Add-Dependency "Dependencies/asio" "https://github.com/chriskohlhoff/asio.git" "asio-1-30-2" "asio/include/asio.hpp"
if (-not $ServerOnly) {
    Add-Dependency "Dependencies/SDL" "https://github.com/libsdl-org/SDL.git" "release-3.2.16" "CMakeLists.txt"
    Add-Dependency "Dependencies/imgui" "https://github.com/ocornut/imgui.git" "v1.91.9b" "imgui.cpp"
}
Write-Host "Dependency setup complete. Commit the project and submodule references to your own remote."
