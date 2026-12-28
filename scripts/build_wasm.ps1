param(
    [string]$EmsdkDir = "C:\emsdk"
)

$ErrorActionPreference = "Stop"

$RepoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
Set-Location $RepoRoot

if (-not (Test-Path (Join-Path $EmsdkDir "emsdk_env.bat"))) {
    Write-Host "[build_wasm] C:\emsdk not ready — running setup_emsdk.ps1..."
    & (Join-Path $PSScriptRoot "setup_emsdk.ps1") -EmsdkDir $EmsdkDir
}

New-Item -ItemType Directory -Force -Path "web/wasm","dist/.tmp" | Out-Null

$coreSources = @(
    "engine/src/spatial_rtree.cpp",
    "engine/src/dependency_graph.cpp",
    "engine/src/cascade_engine.cpp",
    "engine/src/anomaly_guardrail.cpp",
    "engine/src/wasm_bindings.cpp"
) -join " "

$commonFlags = "-std=c++20 -O3 -Wall -Wextra -Werror -Iengine/include -Iengine/third_party --bind -sMODULARIZE=1 -sALLOW_MEMORY_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=HEAPF64,HEAPU8"

Write-Host "[1/2] Building modular ES6 WebAssembly (web/wasm/georesq_engine.js + .wasm)..."
$cmdModular = "call `"$EmsdkDir\emsdk_env.bat`" >nul 2>&1 && em++ --version && em++ $commonFlags -s EXPORT_ES6=1 -s ENVIRONMENT=web,worker,node $coreSources -o web/wasm/georesq_engine.js"
cmd /c $cmdModular
if ($LASTEXITCODE -ne 0) { throw "Modular Emscripten WASM build failed" }

Write-Host "[2/2] Building single-file portable WebAssembly (dist/.tmp/georesq_portable_wasm.js)..."
$cmdSingle = "call `"$EmsdkDir\emsdk_env.bat`" >nul 2>&1 && em++ $commonFlags -s SINGLE_FILE=1 -s EXPORT_NAME=GeoResQModule -s ENVIRONMENT=web,node $coreSources -o dist/.tmp/georesq_portable_wasm.js"
cmd /c $cmdSingle
if ($LASTEXITCODE -ne 0) { throw "Single-file Emscripten WASM build failed" }

Get-ChildItem "web/wasm","dist/.tmp" | Select-Object FullName, Length
Write-Host "[DONE] WebAssembly artifacts built successfully."
