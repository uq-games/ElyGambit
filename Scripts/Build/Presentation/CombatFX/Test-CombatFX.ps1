[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Verify','Capture','Report')][string]$Mode,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$EngineRoot='G:\Program Files\Epic Games\UE_5.9',
    [ValidateSet('Ocean','Prism','Forge','Canvas','Abyss','Enrage','Mirror','Shared')]
    [string[]]$Scenes=@('Ocean','Prism','Forge','Canvas','Abyss','Enrage','Mirror','Shared')
)
# Run Verify in a fresh, render-enabled MCP editor. Close it before the dual-target gate and Capture.
# Report always checks all eight scenes, including when Capture was used to diagnose a single scene.
$ErrorActionPreference='Stop'
$dir=[IO.Path]::GetFullPath($OutputDirectory,$PWD.Path)
$build=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if ($Mode -eq 'Verify') {
    $data=Join-Path $dir Data
    New-Item -ItemType Directory -Force -Path $data|Out-Null
    if (Test-Path "$data/effects.json"){throw "Preserve existing verification in $data"}
    & python -m unittest discover -s $PSScriptRoot -p 'test_*.py' *> "$data/FXtests.txt"
    if($LASTEXITCODE){throw "FX negative controls failed in $data"}
    & "$PSScriptRoot/Build-Materials.ps1" -Mode Verify *> "$data/FXmaterials.txt"
    & "$PSScriptRoot/Build-Serpent.ps1" -Mode Verify *> "$data/FXSerpent.txt"
    & "$PSScriptRoot/Build-TidalBow.ps1" -Mode Verify *> "$data/FXTidalBow.txt"
    & "$PSScriptRoot/Sync-Board.ps1" -Mode Verify *> "$data/FXboard.txt"
    & "$PSScriptRoot/Build-Flight.ps1" -Mode Verify *> "$data/FXbodies.txt"
    & "$PSScriptRoot/Build-Systems.ps1" -Mode Verify *> "$data/FXsystems.txt"
    & python "$PSScriptRoot/audit.py" --output "$data/effects.json" --full
    if ($LASTEXITCODE){throw 'Missing, stale or orphaned release packages'}
    & python "$PSScriptRoot/evidence.py" $dir --assets
    if ($LASTEXITCODE){throw 'Cold verification incomplete'}
} elseif ($Mode -eq 'Capture') {
    if (!(Test-Path "$dir/gate.json")) {throw "Run the dual-target release gate before capture in $dir"}
    & python "$PSScriptRoot/evidence.py" $dir --assets
    if ($LASTEXITCODE){throw 'Asset set changed before capture'}
    foreach ($scene in $Scenes) {
        $dest=Join-Path $dir $scene
        if (Test-Path $dest){throw "Do not mix result sets in $dest"}
        & "$build/Test-CampaignPIE.ps1" -Scenario Review -Review $scene -Measure -EngineRoot $EngineRoot -OutputDirectory $dest *> "$dir/$scene-console.txt"
        & python "$build/review_effects.py" $dest --strict --side 552 --width 240
        if ($LASTEXITCODE){throw "Invalid frame series in $dest"}
        # Include the setup board. The boss banner can hide most of a VRAM warning.
        & python "$build/review_overlays.py" $dest "$dest/OverlayCheck.json" --boards --strict
        $overlayFailed=$LASTEXITCODE
        & python "$build/profile_release.py" $dest --mode capture --strict *> "$dest/profile.txt"
        if ($LASTEXITCODE -or $overlayFailed){throw "Inspect GPU counters and overlays in $dest"}
    }
} else {
    & python "$PSScriptRoot/evidence.py" $dir
    if ($LASTEXITCODE){throw 'Incomplete live cue coverage'}
    & python "$PSScriptRoot/shared.py" $dir --strict *> "$dir/exposures.txt"
    if ($LASTEXITCODE){throw "Check shared feedback in $dir/exposures.txt"}
    & python "$PSScriptRoot/layers.py" $dir --strict --live *> "$dir/layers.txt"
    if ($LASTEXITCODE){throw "Check simulated attributes in $dir/layers.txt"}
    & python "$PSScriptRoot/shafts.py" $dir --strict *> "$dir/shafts.txt"
    if ($LASTEXITCODE){throw "Check directional readback in $dir/shafts.txt"}
    & python "$PSScriptRoot/rims.py" $dir --strict
    if ($LASTEXITCODE){throw 'Board radius disagrees with the visible rim'}
    & python "$PSScriptRoot/subject.py" $dir --strict
    if ($LASTEXITCODE){throw 'Obscured actor or meter'}
    & python "$PSScriptRoot/vitals.py" $dir --strict --out "$dir/Vitals.json"
    if ($LASTEXITCODE){throw 'Health thickness, level or dual readout regression'}
    & python "$PSScriptRoot/porcelain.py" $dir --strict --out "$dir/Porcelain.json"
    if ($LASTEXITCODE){throw 'Board visibility regression'}
    & python "$PSScriptRoot/vane.py" $dir --strict
    if ($LASTEXITCODE){throw 'Glass bow cropped, overexposed or missing'}
    & python "$PSScriptRoot/optics.py" $dir --strict
    if ($LASTEXITCODE){throw 'Missing isolated status exposures'}
    & python "$PSScriptRoot/review_flights.py" $dir --strict-wings
    if ($LASTEXITCODE){throw 'Projectile review missing or stale'}
    & python "$build/review_gallery.py" (Split-Path $dir -Parent)
    if ($LASTEXITCODE){throw 'Missing comparison frames'}
}
