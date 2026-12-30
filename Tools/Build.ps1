#requires -Version 7.2
<#
.SYNOPSIS
    Hub から導入した CueEngine SDK で Windows x64 Release 版を生成する。
.EXAMPLE
    pwsh -NoProfile -File Tools/Build.ps1
.EXAMPLE
    pwsh -NoProfile -File Tools/Build.ps1 -LocalArt -ArtRoot ../AfterglowVectorAssets/Art
.EXAMPLE
    pwsh -NoProfile -File Tools/Build.ps1 -LocalArt
#>
[CmdletBinding()]
param(
    [switch] $LocalArt,
    [string] $ArtRoot,
    [string] $EngineRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if (-not $IsWindows) { throw 'Windows x64 上で実行してください。' }
if ($ArtRoot -and -not $LocalArt) { throw '-ArtRoot は -LocalArt と併用してください。' }

$root = Split-Path -Parent $PSScriptRoot
$project = 'AfterglowVector.cueproj'
$manifest = [IO.File]::ReadAllText((Join-Path $root $project))
if ($manifest -notmatch '(?m)^engineVersion=([0-9A-Za-z.-]+)\r?$') {
    throw "$project に engineVersion がありません。"
}
$version = $Matches[1]
if (-not $EngineRoot) {
    $relativeSdk = "CueEngine/Engines/engine-$version-windows-x64"
    $EngineRoot = Join-Path $env:LOCALAPPDATA $relativeSdk
    if (-not (Test-Path -LiteralPath $EngineRoot -PathType Container)) {
        $EngineRoot = Join-Path $HOME "AppData/Local/$relativeSdk"
    }
}
$stamp = Join-Path $EngineRoot 'engine.cueengine'
if (-not (Test-Path -LiteralPath $stamp -PathType Leaf) -or
    "version=$version" -notin (Get-Content -LiteralPath $stamp) -or
    -not (Test-Path -LiteralPath (Join-Path $EngineRoot 'cmake/CueGameSdk.cmake') -PathType Leaf)) {
    throw "CueEngine $version が見つかりません。Hub で導入後、必要なら -EngineRoot で SDK フォルダーを指定してください。"
}
$sdk = (Resolve-Path -LiteralPath $EngineRoot).ProviderPath.Replace('\', '/')
$cmake = (Get-Command cmake.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source

$source = $root
$binary = Join-Path $root 'Intermediate/Win'
if (-not $LocalArt -and -not (Test-Path -LiteralPath (Join-Path $root 'Assets/Content/Scenes/Main.cuescene'))) {
    & python -B (Join-Path $PSScriptRoot 'GenerateAssets.py')
    if ($LASTEXITCODE -ne 0) { throw "公開用データの生成に失敗しました ($LASTEXITCODE)。" }
}
elseif (-not $LocalArt) {
    # 旧版の128px空からの移行では、手元のモデルやシーンには触れない。
    $sky = Join-Path $root 'Assets/Content/Textures/Afterglow.dds'
    if (-not (Test-Path -LiteralPath $sky -PathType Leaf) -or (Get-Item $sky).Length -eq (148 + 6 * 128 * 128 * 4)) {
        & python -B (Join-Path $PSScriptRoot 'GenerateAssets.py') --sky-only
        if ($LASTEXITCODE -ne 0) { throw "青空の変換に失敗しました ($LASTEXITCODE)。" }
    }
}
if (-not $LocalArt) {
    & python -B (Join-Path $PSScriptRoot 'GenerateAssets.py') --logo-only
    if ($LASTEXITCODE) { throw 'タイトルロゴの登録に失敗しました。' }
}
if ($LocalArt) {
    # 同じ ID の異なるモデルを一つのカタログに混ぜず、ビルド先も分離する。
    $source = Join-Path $root 'Intermediate/LocalArt'
    $binary = Join-Path $root 'Intermediate/LocalWin'
    if ($ArtRoot) {
        $art = (Resolve-Path -LiteralPath $ArtRoot).ProviderPath
        & python (Join-Path $PSScriptRoot 'GenerateAssets.py') --art $art
        if ($LASTEXITCODE -ne 0) { throw "GLB の変換が失敗しました ($LASTEXITCODE)。" }
    }
    else {
        $content = Join-Path $root '../AfterglowVectorAssets/Content'
        if (Test-Path -LiteralPath $content -PathType Container) {
            & (Join-Path $PSScriptRoot 'SyncContent.ps1')
        }
        elseif (Test-Path -LiteralPath (Join-Path $source 'Content/Scenes/Main.cuescene')) {
            Write-Warning '隣に素材リポジトリがないため、前回変換した手元のデータを使用します。'
        }
    }
    foreach ($asset in 'Scenes/Main.cuescene', 'Materials/LocalPlayer0.cuemat', 'Materials/LocalFighter0.cuemat') {
        if (-not (Test-Path -LiteralPath (Join-Path $source "Content/$asset") -PathType Leaf)) {
            throw "ローカル素材 $asset がありません。隣に AfterglowVectorAssets を配置するか -ArtRoot を指定してください。"
        }
    }

    $sky = Join-Path $source 'Content/Textures/Afterglow.dds'
    if (-not (Test-Path -LiteralPath $sky -PathType Leaf) -or (Get-Item $sky).Length -ne (148 + 6 * 2048 * 2048 * 4)) {
        throw "素材側の青空がありません。対応するブランチで git lfs pull を実行するか、-ArtRoot で再生成してください。"
    }

    # .cueproj はシャドープロジェクトのみ書き換える。SDK は Source と Content の実体を必要とする。
    if ($manifest -notmatch '(?m)^contentRoot=Assets/Content\r?$') {
        throw "$project の contentRoot を確認してください。"
    }
    $localManifest = $manifest.Replace('contentRoot=Assets/Content', 'contentRoot=Content')
    $localProject = Join-Path $source $project
    if (-not [IO.File]::Exists($localProject) -or [IO.File]::ReadAllText($localProject) -cne $localManifest) {
        [IO.File]::WriteAllText($localProject, $localManifest)
    }
    $inputs = @(Get-Item -LiteralPath (Join-Path $root 'CMakeLists.txt'))
    $inputs += Get-Item -LiteralPath (Join-Path $root 'AppBuildSettings.cueappsettings')
    $inputs += Get-ChildItem -LiteralPath (Join-Path $root 'Assets/Source') -Recurse -File
    foreach ($file in $inputs) {
        $target = Join-Path $source ([IO.Path]::GetRelativePath($root, $file.FullName))
        if (-not [IO.File]::Exists($target) -or
            (Get-FileHash -LiteralPath $file.FullName).Hash -ne (Get-FileHash -LiteralPath $target).Hash) {
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
            Copy-Item -LiteralPath $file.FullName -Destination $target -Force
        }
    }
    Write-Host 'ローカル専用のモデルを含みます。この App は公開しないでください。'
}

# 旧データと新しい Script が混在したまま START で失敗するのを防ぐ。
$dataRoot = if ($LocalArt) { Join-Path $source 'Content' } else { Join-Path $source 'Assets/Content' }
if (-not (Test-Path -LiteralPath (Join-Path $dataRoot 'Effects/JetHeat.cuefx')) -or
    -not (Select-String -LiteralPath (Join-Path $dataRoot 'Scenes/Main.cuescene') -Pattern '^name=JetLight_11$' -Quiet)) {
    Write-Warning '噴射光と陽炎のデータが古いため、素材側の #56 を同期してください。'
}
if (-not (Test-Path -LiteralPath (Join-Path $dataRoot 'Materials/BayDeck.cuemat')) -or
    -not (Select-String -LiteralPath (Join-Path $dataRoot 'Scenes/Carrier.cuescene') -Pattern '^name=LaunchBay_White_0$' -Quiet)){
    throw '格納庫のデータが古いため、素材側の #33 を同期するか --hangar-only で再生成してください。'
}
foreach ($scene in 'Title','Carrier','Stage01_Sea','Stage02_Canyon','Stage03_City','Stage04_Cloud','Stage05_Industry','Stage06_Tunnel','Stage07_Final',
    'Stage08_Fleet','Stage09_Phantom','Stage10_Stratosphere','Stage11_Desert','Stage12_Fortress','Stage13_Dam','Stage14_Thunder','Stage15_Aurora','Stage16_Volcano','Stage17_Alpine','Stage18_Foundry','Stage19_Glacier','Stage20_Defense','Stage21_Spire') {
    if (-not (Test-Path -LiteralPath (Join-Path $dataRoot "Scenes/$scene.cuescene"))) { throw "追加シーンがありません。$scene" }
}
if (-not (Test-Path -LiteralPath (Join-Path $dataRoot 'Models/Outlet_White.cuemodel')) -or
    -not (Select-String -LiteralPath (Join-Path $dataRoot 'Scenes/Stage06_Tunnel.cuescene') -Pattern '^name=Outlet_White_0$' -Quiet)){
    throw '地下基地のデータがありません。素材側の #36 を同期するか、-ArtRoot を指定してください。'
}
foreach ($door in 'RockLeft','RockRight') {
    if (-not (Test-Path -LiteralPath (Join-Path $dataRoot "Models/${door}_White.cuemodel")) -or
        -not (Select-String -LiteralPath (Join-Path $dataRoot 'Scenes/Stage06_Tunnel.cuescene') -Pattern "^name=${door}_White_0$" -Quiet)) {
        throw '隠し基地の岩扉がありません。素材側の #38 を同期するか、-ArtRoot を指定してください。'
    }
}
if (-not (Test-Path -LiteralPath (Join-Path $dataRoot 'Models/Landscape2_White.cuemodel')) -or
    -not (Select-String -LiteralPath (Join-Path $dataRoot 'Scenes/Stage02_Canyon.cuescene') -Pattern '^name=Landscape_White_0$' -Quiet)) {
    throw '大渓谷の地形が古いため素材側の #44 を同期するか -ArtRoot を指定してください。'
}
foreach ($id in 8..21) {
    if (-not (Test-Path -LiteralPath (Join-Path $dataRoot "Models/Landscape${id}_White.cuemodel"))) {
        throw "追加空域 $id の地形がありません。素材側の #40 を同期するか、-ArtRoot を指定してください。"
    }
}
$logo = Join-Path $dataRoot 'Materials/TitleLogo.cuemat'
if (-not (Test-Path (Join-Path $dataRoot 'Effects/TitleRefraction.cuefx')) -or
    ((Test-Path $logo) -and -not (Select-String -LiteralPath $logo -Pattern 'TrailProgress' -Quiet))) {
    throw 'タイトル演出のデータが古いため、素材側の #19 を同期するか Docs/Assets.md の --logo-only で再生成してください。'
}

$configureArgs = @(
    '-S', $source, '-B', $binary, '-G', 'Visual Studio 18 2026', '-A', 'x64',
    "-DCUE_ENGINE_ROOT=$sdk", '-DCUE_GAME_BUILD_APP=ON',
    '-DCUE_GAME_PLATFORM=Windows', '-DCUE_GAME_ARCHITECTURE=x64',
    '-DCMAKE_CONFIGURATION_TYPES=Debug;Development;Release'
)
& $cmake @configureArgs
if ($LASTEXITCODE -ne 0) { throw "CMake の構成に失敗しました ($LASTEXITCODE)。" }
& $cmake --build $binary --config Release --target Cue.GameAppPackage --parallel 4
if ($LASTEXITCODE -ne 0) { throw "Release ビルドに失敗しました ($LASTEXITCODE)。" }

$exe = Join-Path $source 'Build/Windows/x64/Release/App/AfterglowVector.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "実行ファイルが見つかりません $exe" }
Write-Output $exe

