param(
    [string]$EmsdkDir = "C:\emsdk"
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path $EmsdkDir)) {
    Write-Host "[setup_emsdk] Cloning Emscripten SDK into $EmsdkDir..."
    git clone --depth 1 https://github.com/emscripten-core/emsdk.git $EmsdkDir
    if ($LASTEXITCODE -ne 0) { throw "git clone emsdk failed" }
} else {
    Write-Host "[setup_emsdk] Found existing directory at $EmsdkDir"
}

Push-Location $EmsdkDir
try {
    Write-Host "[setup_emsdk] Installing & activating latest Emscripten SDK..."
    cmd /c "emsdk.bat install latest && emsdk.bat activate latest"
    if ($LASTEXITCODE -ne 0) { throw "emsdk install/activate failed" }
} finally {
    Pop-Location
}

Write-Host "[DONE] Emscripten SDK ready at $EmsdkDir"
