#requires -Version 7.2
# 制作素材版だけを専用のビルド領域に同期する。公開版には書き込まない。
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$game = Split-Path -Parent $PSScriptRoot
$content = (Resolve-Path -LiteralPath (Join-Path $game '../AfterglowVectorAssets/Content')).ProviderPath
$target = Join-Path $game 'Intermediate/LocalArt/Content'
foreach ($required in 'Scenes/Main.cuescene','Materials/LocalPlayer0.cuemat','Materials/LocalFighter0.cuemat','Models/Player_White.cuemodel') {
    if (-not (Test-Path -LiteralPath (Join-Path $content $required) -PathType Leaf)) {
        throw "素材リポジトリに $required がありません。"
    }
}

# LFS の参照だけの状態では前回のビルド用データを変更しない。
$files = @(Get-ChildItem -LiteralPath $content -Recurse -File -Force)
foreach ($file in $files) {
    if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "リンクは対象外です。$file" }
    if ($file.Length -lt 1024 -and [IO.File]::ReadAllText($file.FullName).StartsWith('version https://git-lfs.github.com/spec/')) {
        throw "素材リポジトリで git lfs pull を実行してください。$file"
    }
}
foreach ($dir in 'Intermediate','Intermediate/LocalArt','Intermediate/LocalArt/Content') {
    $path = Join-Path $game $dir
    if ((Test-Path -LiteralPath $path) -and ((Get-Item -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "同期先にリンクがあります。$path"
    }
}

# 古いモデルやテクスチャを混ぜない。変更がある場合は前のフォルダーを残す。
$changed = -not (Test-Path -LiteralPath $target)
if (-not $changed) {
    $old = @(Get-ChildItem -LiteralPath $target -Recurse -Force)
    if ($old | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint }) { throw "同期先にリンクがあります。" }
    $changed = @($old | Where-Object { -not $_.PSIsContainer }).Count -ne $files.Count
}
if (-not $changed) {
    foreach ($file in $files) {
        $out = Join-Path $target ([IO.Path]::GetRelativePath($content, $file.FullName))
        if (-not (Test-Path -LiteralPath $out -PathType Leaf) -or
            (Get-FileHash -LiteralPath $file.FullName).Hash -ne (Get-FileHash -LiteralPath $out).Hash) {
            $changed = $true
            break
        }
    }
}
if ($changed) {
    $id = [guid]::NewGuid()
    $stage = Join-Path $game "Intermediate/ContentNew-$id"
    $backup = Join-Path $game "Intermediate/ContentPrevious-$id"
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $target))
    Copy-Item -LiteralPath $content -Destination $stage -Recurse -Force
    if (Test-Path -LiteralPath $target) {
        [IO.Directory]::Move($target, $backup)
        Write-Host "旧データの保存先 $backup"
    }
    try {
        [IO.Directory]::Move($stage, $target)
    }
    catch {
        if ((Test-Path -LiteralPath $backup) -and -not (Test-Path -LiteralPath $target)) {
            [IO.Directory]::Move($backup, $target)
        }
        throw
    }
}
Write-Host "制作素材版のデータを確認しました。$($files.Count) ファイル。"
