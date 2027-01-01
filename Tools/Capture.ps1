#requires -Version 7.2
# Windows製品版の検証機能で、同じ入力による定点映像の最終フレームとGPU時間を取得
[CmdletBinding(DefaultParameterSetName='Stage')]
param(
    [Parameter(ParameterSetName='Stage')][ValidateRange(0,21)][int]$Stage = 2,
    [Parameter(ParameterSetName='Stage')][ValidateRange(0,999)][int]$Permille = 350,
    [ValidateRange(1,3600)][int]$Frames = 415,
    [switch]$LocalArt,
    [Parameter(ParameterSetName='Canyon',Mandatory)][ValidateSet(1,2,3)][int]$CanyonRun,
    [Parameter(ParameterSetName='City',Mandatory)][switch]$CityRun,
    [Parameter(ParameterSetName='Reticle',Mandatory)][switch]$ReticleRun,
    [Parameter(ParameterSetName='Limit',Mandatory)][switch]$LimitRun,
    [Parameter(ParameterSetName='Camera',Mandatory)][switch]$CameraRun,
    [Parameter(ParameterSetName='Ocean',Mandatory)][switch]$OceanRun,
    [Parameter(ParameterSetName='Vertical',Mandatory)][switch]$VerticalRun,
    [Parameter(ParameterSetName='Lesson',Mandatory)][switch]$LessonRun,
    [Parameter(ParameterSetName='StageRun',Mandatory)][ValidateRange(1,21)][int]$StageRun,
    [Parameter(ParameterSetName='Join',Mandatory)][ValidateSet(4,6)][int]$JoinFrom,
    [Parameter(ParameterSetName='Base',Mandatory)][ValidateRange(0,13500)][int]$BaseDistance,
    [Parameter(ParameterSetName='Title')][ValidateRange(-1,9999)][int]$TitleTick = -1,
    [Parameter(ParameterSetName='Menu')][ValidateRange(0,9999)][int]$MenuTick,
    [Parameter(ParameterSetName='Menu')][ValidateRange(0,5)][int]$MenuCursor = 0,
    [Parameter(ParameterSetName='Menu')][switch]$MenuPad,
    [Parameter(ParameterSetName='Selection',Mandatory)][ValidateRange(0,9999)][int]$SelectionTick,
    [Parameter(ParameterSetName='Launch',Mandatory)][ValidateRange(0,1499)][int]$LaunchTick,
    [Parameter(ParameterSetName='Launch')][switch]$Practice,
    [Parameter(ParameterSetName='Launch')][Parameter(ParameterSetName='Selection')]
    [Parameter(ParameterSetName='StageRun')][ValidateRange(0,2)][int]$Craft = 0,
    [Parameter(ParameterSetName='Selection')][switch]$ReturnToMenu,
    [Parameter(ParameterSetName='Screen',Mandatory)][ValidateRange(0,61)][int]$Screen,
    [Parameter(ParameterSetName='Screen')][switch]$ScreenPad
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$source=if($LocalArt){Join-Path $root 'Intermediate/LocalArt'}else{$root}
$exe=Join-Path $source 'Build/Windows/x64/Release/App/AfterglowVector.exe'
$base=Join-Path $source "Intermediate/Flight-$Stage-$Frames"
$mode="$Stage"
if($PSCmdlet.ParameterSetName -eq 'Stage' -and ($Stage -gt 7 -or $PSBoundParameters.ContainsKey('Permille'))){
    if ($Stage -eq 0) { throw '定点撮影にはステージ番号 1..21 を指定してください。' }
    $mode='Z{0:D2}{1:D3}' -f $Stage,$Permille
    $base=Join-Path $source "Intermediate/Stage-$mode"
}
elseif($PSCmdlet.ParameterSetName -eq 'Ocean'){
    $mode='O'
    $base=Join-Path $source "Intermediate/Ocean-$Frames"
}
elseif($PSCmdlet.ParameterSetName -eq 'StageRun'){
    $mode='D{0:D2}' -f $StageRun
    $base=Join-Path $source "Intermediate/StageRun-$StageRun-$Frames"
    if ($PSBoundParameters.ContainsKey('Craft')) {
        $mode+="$Craft"
        $base+="-Craft$Craft"
    }
}
elseif($PSCmdlet.ParameterSetName -eq 'Lesson'){
    $mode='U'
    $base=Join-Path $source "Intermediate/Lesson-$Frames"
}
elseif($PSCmdlet.ParameterSetName -eq 'Vertical'){
    $mode='Y'
    $base=Join-Path $source "Intermediate/Vertical-$Frames"
}
elseif($PSCmdlet.ParameterSetName -eq 'Camera'){
    $mode='F'
    $base=Join-Path $source "Intermediate/Camera-$Frames"
}
elseif($PSCmdlet.ParameterSetName -eq 'Limit'){
    $mode='E'
    $base=Join-Path $source "Intermediate/Limit-$Frames"
}
elseif($PSCmdlet.ParameterSetName -eq 'Reticle'){
    $mode='A'
    $base=Join-Path $source "Intermediate/Reticle-$Frames"
}
elseif($PSCmdlet.ParameterSetName -eq 'Base'){
    $mode='B{0:D5}' -f $BaseDistance
    $base=Join-Path $source "Intermediate/Base-$mode"
}
elseif($PSCmdlet.ParameterSetName -in 'Canyon','City'){
    $mode=if($CityRun){'C4'}else{"C$CanyonRun"}
    $base=Join-Path $source "Intermediate/Canyon-$mode-$Frames"
}
elseif($PSCmdlet.ParameterSetName -eq 'Join'){
    $mode="J$JoinFrom"
    $base=Join-Path $source "Intermediate/Join-$mode-$Frames"
}
elseif($TitleTick -ge 0){
    $mode='T{0:D4}' -f $TitleTick
    $base=Join-Path $source "Intermediate/Title-$TitleTick"
}
elseif($PSCmdlet.ParameterSetName -eq 'Menu'){
    $mode='M{0:D4}' -f $MenuTick
    $base=Join-Path $source "Intermediate/Menu-$MenuTick"
    if($MenuPad -or $PSBoundParameters.ContainsKey('MenuCursor')){
        $prefix=if($MenuPad){'P'}else{'M'}
        $mode='{0}{1:D4}{2}' -f $prefix,$MenuTick,$MenuCursor
        $base+="-$prefix$MenuCursor"
    }
}
elseif($PSCmdlet.ParameterSetName -eq 'Selection'){
    $prefix=if($ReturnToMenu){'R'}else{'S'}
    $mode='{0}{1:D4}{2}' -f $prefix,$SelectionTick,$Craft
    $base=Join-Path $source "Intermediate/Selection-$mode"
}
elseif($PSCmdlet.ParameterSetName -eq 'Launch'){
    if($Practice -and $LaunchTick -lt 1200){throw '練習時の撮影範囲は1200～1499です。'}
    $prefix=if($Practice){'Q'}else{'L'}
    $mode='{0}{1:D4}{2}' -f $prefix,$LaunchTick,$Craft
    $base=Join-Path $source "Intermediate/Sortie-$mode"
}
elseif($PSCmdlet.ParameterSetName -eq 'Screen'){
    $prefix=if($ScreenPad){'V'}else{'U'}
    $mode='{0}{1:D2}' -f $prefix,$Screen
    $base=Join-Path $source "Intermediate/Screen-$mode"
}
$old=$env:AFTERGLOW_REPLAY
try {
    $env:AFTERGLOW_REPLAY=$mode
    $argsList = "--frames $Frames --validation-gpu --validation-report `"$base.txt`" --validation-image `"$base.ppm`""
    $process=Start-Process -FilePath $exe -WorkingDirectory (Split-Path $exe) -ArgumentList $argsList -PassThru -WindowStyle Hidden -Wait
    if($process.ExitCode -ne 0){throw "GameApp が終了コード $($process.ExitCode) を返しました"}
} finally { $env:AFTERGLOW_REPLAY=$old }
$report=Get-Content -LiteralPath "$base.txt"
if($report -notcontains 'normalShutdown=true' -or $report -notcontains "completedRenders=$Frames"){
    throw '描画回数と終了状態を確認してください'
}
$times=@($report | Where-Object { $_.StartsWith('gpuFrame=') } |
    ForEach-Object { [double]$_.Split(',')[4]/1e6 } | Sort-Object)
if($times.Count -gt 0){
    Write-Output ("GPU graphics pass (ms)  p50 {0:F3}   p95 {1:F3}   p99 {2:F3}" -f $times[[math]::Ceiling(.5*$times.Count)-1], $times[[math]::Ceiling(.95*$times.Count)-1],$times[[math]::Ceiling(.99*$times.Count)-1])
}
Get-Item "$base.txt","$base.ppm" | Select-Object FullName,Length
