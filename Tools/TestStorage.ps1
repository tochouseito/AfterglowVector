#requires -Version 7.2
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$binary = Join-Path $root 'Intermediate/Win'
$area = Join-Path $root ("Intermediate/Checks/Save-" + [guid]::NewGuid())
if (!(Test-Path "$binary/CMakeCache.txt")) { throw '先に Tools/Build.ps1 を実行してください' }
cmake -S $root -B $binary
if($LASTEXITCODE){throw '構成に失敗しました'}
cmake --build $binary --config Release --target AfterglowStorageChecks --parallel 4
if($LASTEXITCODE){throw '保存試験のビルドに失敗しました'}
[void][IO.Directory]::CreateDirectory($area)
foreach ($mode in 'write','verify','recover') {
    & "$binary/Checks/Release/AfterglowStorageChecks.exe" $area $mode
    if($LASTEXITCODE){throw "試験 $mode 失敗 ($LASTEXITCODE)"}
    Write-Output "$mode OK"
}
