# Run after a cold MCP verification of the campaign, cue blueprints and release texture profile.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$EngineRoot='G:\Program Files\Epic Games\UE_5.9'
)
$ErrorActionPreference='Stop'
$dest=(Get-Item -LiteralPath $OutputDirectory).FullName
$milestone=Split-Path $dest -Parent
if ((Split-Path $dest -Leaf) -notmatch '^Pass([1-9]\d*)$') {throw "Expected a numbered Pass directory"}
$current=[int]$Matches[1]
foreach ($proof in 'Data/campaign.txt','Data/cues.txt','Textures-Verified.jsonl') {
    if (!(Test-Path -LiteralPath "$dest/$proof" -PathType Leaf)) {throw "Missing cold verification $proof"}
}
foreach ($item in 'Checks','Board','Timing','Campaign') {
    if (Test-Path -LiteralPath "$dest/$item") {throw "Use a fresh pass. Found $dest/$item"}
}
& python "$PSScriptRoot/test_profile_release.py" -v *> "$dest/counter-tests.txt"
if ($LASTEXITCODE) { throw 'Metrics controls failed' }
& "$PSScriptRoot/Test-UE59.ps1" -EngineRoot $EngineRoot -OutputDirectory "$dest/Checks" *> "$dest/checks.txt"
& python "$PSScriptRoot/release_gate.py" $dest
if ($LASTEXITCODE) {throw 'Build or data gate failed'}
# Keep the sample interval clear of other editor, capture and compilation processes.
& "$PSScriptRoot/Test-CampaignPIE.ps1" -EngineRoot $EngineRoot -Scenario Board -TextureReview -OutputDirectory "$dest/Board"
& "$PSScriptRoot/Test-CampaignPIE.ps1" -EngineRoot $EngineRoot -Scenario Natural -TimingOnly -OutputDirectory "$dest/Timing"
& "$PSScriptRoot/Test-CampaignPIE.ps1" -EngineRoot $EngineRoot -Scenario Natural -TextureReview -OutputDirectory "$dest/Campaign"
foreach ($folder in 'Board','Timing','Campaign') {
    $mode=if ($folder -eq 'Timing') {'timing'} else {'capture'}
    & python "$PSScriptRoot/profile_release.py" "$dest/$folder" --mode $mode
    if ($LASTEXITCODE) {throw "Could not read $folder measurements"}
}
$baseline=Join-Path (Split-Path (Split-Path $milestone -Parent) -Parent) 'LoadPass1217/BoardH'
$boards=1..$current | ForEach-Object { "$milestone/Pass$_/Board" }
& python "$PSScriptRoot/review_textures.py" "$dest/Detail" $baseline @boards
if ($LASTEXITCODE) {throw 'Missing visual comparisons'}
& python "$PSScriptRoot/review_gallery.py" $milestone
if ($LASTEXITCODE) {throw 'Missing gallery'}
& python "$PSScriptRoot/review_streaming.py" $milestone --strict
if ($LASTEXITCODE) {throw 'Inspect Budget.html before the next rework'}
