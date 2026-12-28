$ErrorActionPreference = "Stop"

$RepoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
Set-Location $RepoRoot

function Find-Cpp20Compiler {
    $candidates = @()
    if (Test-Path "C:\winlibs\mingw64\bin\g++.exe") {
        $candidates += "C:\winlibs\mingw64\bin\g++.exe"
    }
    $pathGxx = Get-Command "g++.exe" -All -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source
    foreach ($p in $pathGxx) {
        if ($candidates -notcontains $p) { $candidates += $p }
    }

    New-Item -ItemType Directory -Force -Path "build-native" | Out-Null
    $probeSrc = Join-Path $RepoRoot "build-native\cpp20_probe.cpp"
    $probeExe = Join-Path $RepoRoot "build-native\cpp20_probe.exe"
    Set-Content -Path $probeSrc -Value "#include <version>`n#include <span>`nint main() { return 0; }" -Encoding ASCII

    foreach ($cand in $candidates) {
        Write-Host "[Probe] Checking compiler: $cand"
        $ver = (& $cand --version 2>$null | Select-Object -First 1)
        Write-Host "        Version output: $ver"
        & $cand -std=c++20 $probeSrc -o $probeExe 2>$null
        if ($LASTEXITCODE -eq 0) {
            Remove-Item $probeSrc, $probeExe -ErrorAction SilentlyContinue
            return $cand
        }
        Write-Host "        Skipping (does not support -std=c++20 with <span>)"
    }

    Remove-Item $probeSrc, $probeExe -ErrorAction SilentlyContinue
    throw "No C++20-capable g++ compiler found. Install MinGW-W64 (e.g. C:\winlibs\mingw64\bin\g++.exe)."
}

$gxx = Find-Cpp20Compiler
Write-Host "[Selected C++20 Compiler] $gxx"
& $gxx --version | Select-Object -First 2

Write-Host "`n[1/4] Compiling GeoJSON CLI (prepare_geojson.cpp)..."
& $gxx -std=c++20 -O2 -Wall -Wextra -Werror `
    "engine/tools/prepare_geojson.cpp" -o "build-native/prepare_geojson.exe"
if ($LASTEXITCODE -ne 0) { throw "Failed compiling prepare_geojson.cpp" }

Write-Host "[2/4] Verifying Paschim Bardhaman GeoJSON datasets..."
& "build-native/prepare_geojson.exe" --verify --out "web/data"
if ($LASTEXITCODE -ne 0) { throw "GeoJSON dataset verification failed" }

Write-Host "[3/4] Compiling C++20 Unit Tests (georesq_tests)..."
& $gxx -std=c++20 -O2 -Wall -Wextra -Werror `
    -I "engine/include" -I "engine/third_party" `
    "engine/src/spatial_rtree.cpp" `
    "engine/src/dependency_graph.cpp" `
    "engine/src/cascade_engine.cpp" `
    "engine/src/anomaly_guardrail.cpp" `
    "engine/tests/engine_tests.cpp" `
    -o "build-native/georesq_tests.exe"
if ($LASTEXITCODE -ne 0) { throw "Failed compiling georesq_tests" }

Write-Host "[4/4] Running C++20 Unit Tests..."
& "build-native/georesq_tests.exe"
if ($LASTEXITCODE -ne 0) { throw "georesq_tests failed" }

Write-Host "`n[DONE] Native C++20 build & tests passed."
