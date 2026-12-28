#requires -Version 7.2
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$dir = Join-Path $root 'Intermediate/Checks'
$sdk = Join-Path $env:LOCALAPPDATA 'CueEngine/Engines/engine-0.1.0-preview.61-windows-x64'
cmake "-DCUE_ENGINE_ROOT=$sdk" -S "$root/Tests" -B $dir -G 'Visual Studio 18 2026' -A x64
if ($LASTEXITCODE) { throw 'テストの構成に失敗しました' }
cmake --build $dir --config Release --parallel 2
if ($LASTEXITCODE) { throw 'テストのビルドに失敗しました' }
ctest --test-dir $dir -C Release --output-on-failure
if ($LASTEXITCODE) { throw 'ゲームのテストに失敗しました' }
