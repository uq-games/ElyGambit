[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$OutputDirectory,
    [ValidateSet('Bow','Motion','Fire','Echo','Focus','Cadence','Curtain','CurtainChord','CurtainBloom','CurtainDawn')][string[]]$Sets=@('Bow','Motion'),
    [switch]$SkipChecks,
    [string]$EngineRoot='G:\Program Files\Epic Games\UE_5.9'
)
$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$destination=(New-Item -ItemType Directory -Force $OutputDirectory).FullName
$targets=@('ElyGambitPresentation','ElyGambitUI')|ForEach-Object {Join-Path $root "Source/$_"}
$lines=Get-ChildItem -Path $targets -Recurse -Include *.cpp,*.h|Select-String -Pattern 'ULineBatchComponent|DrawLines|DrawDebug\w*'
if ($lines) {throw ($lines -join [Environment]::NewLine)}
if (!$SkipChecks) {
    & "$PSScriptRoot/Test-UE59.ps1" -EngineRoot $EngineRoot -OutputDirectory "$destination/Checks" *> "$destination/checks-console.txt"
}
foreach ($name in $Sets) {
    $folder=Join-Path $destination $name
    & "$PSScriptRoot/Test-CampaignPIE.ps1" -EngineRoot $EngineRoot -Scenario Review -Review $name -OutputDirectory $folder
    & python "$PSScriptRoot/review_frames.py" $folder
    if ($LASTEXITCODE) {throw "Contact sheets failed for $name"}
    & python "$PSScriptRoot/review_frames.py" $folder --crop 408 210 1512 882 --width 680 --label BoardDetail
    if ($LASTEXITCODE) {throw "Board detail failed for $name"}
}

