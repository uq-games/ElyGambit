[CmdletBinding()]
param(
    [ValidateSet('Verify','Update')][string]$Mode='Verify',
    [string]$Receipt
)
# Playback endpoints use display frames. Markers are authored in integer tick resolution
# so Strike and Recover never get rounded to 34 or 97 at the 30 Hz display rate.
. (Join-Path $PSScriptRoot 'CombatFX/Session.ps1')
$cfg=Get-Content (Join-Path $PSScriptRoot '../Campaign/DA_GameConfig_Default.json') -Raw | ConvertFrom-Json -AsHashtable
$scene=$cfg.SettlementSequence
if ($scene.refPath -notlike '*/LS_EG_Settlement.LS_EG_Settlement' -or !(Test-FxAsset $scene)) {throw 'Missing master timeline'}
$seq='SequencerScripting.MovieSceneSequenceExtensions'
$marks=[ordered]@{Challenge=0;Strike=27600;Impact=46800;Recover=78000}
function Read-MasterTimeline {
    $result=[ordered]@{}
    foreach($op in 'GetDisplayRate','GetTickResolution','GetPlaybackStart','GetPlaybackEnd','GetMarkedFramesFromSequence') {
        $arguments=@{sequence=$scene}
        if ($op -eq 'GetMarkedFramesFromSequence') {$arguments.timeUnit='TickResolution'}
        $result[$op]=Invoke-FxOperation $seq $op $arguments
    }
    return $result
}
function Test-MasterTiming($data) {
    if ($data.GetTickResolution.numerator -ne 24000 -or $data.GetTickResolution.denominator -ne 1 -or
        $data.GetDisplayRate.numerator -ne 30 -or $data.GetDisplayRate.denominator -ne 1 -or
        $data.GetPlaybackStart -ne 0 -or $data.GetMarkedFramesFromSequence.Count -ne 4 -or
        $cfg.Balance.CombatResolveHoldSeconds -ne .9 -or $cfg.Balance.SettlementRealSeconds -ne 4.3) {
        throw 'Unexpected time base, balance or marker count'
    }
    $changed=@()
    foreach ($label in $marks.Keys) {
        $part=@($data.GetMarkedFramesFromSequence | Where-Object label -CEQ $label)
        if ($part.Count -ne 1) {throw "Marker missing or duplicated $label"}
        $key=$part[0]
        $tick=$key.frameNumber.value
        if ($key.range -ne ('Inclusive:{0}:Inclusive:{0}' -f $tick)) {throw "Unexpected range for $label"}
        if ($tick -ne $marks[$label]) {
            if ($key.comment -or $key.bUseCustomColor -or $key.bIsDeterminismFence -or $key.bIsInclusiveTime -or $key.decorations.Count) {
                throw "Preserve custom metadata on $label"
            }
            $changed+=$label
        }
    }
    $changed
}
$before=Read-MasterTimeline
$delta=@(Test-MasterTiming $before)
$endFrame=[int]($cfg.Balance.SettlementRealSeconds * $before.GetDisplayRate.numerator)
if ($Mode -eq 'Update' -and ($delta.Count -or $before.GetPlaybackEnd -ne $endFrame)) {
    if (Invoke-FxOperation $seq IsPlaybackRangeLocked @{sequence=$scene}) {throw 'Locked timeline'}
    if ($before.GetPlaybackEnd -ne $endFrame) {
        Invoke-FxOperation $seq SetPlaybackEnd @{sequence=$scene;endFrame=$endFrame}|Out-Null
    }
    foreach ($label in $delta) {
        $at=Invoke-FxOperation $seq FindMarkedFrameByLabel @{sequence=$scene;inLabel=$label}
        if ($null -eq $at -or $at -lt 0) {throw "Could not find $label"}
        Invoke-FxOperation $seq DeleteMarkedFrame @{sequence=$scene;deleteIndex=$at}|Out-Null
        $frame=@{value=$marks[$label]}
        Invoke-FxOperation $seq AddMarkedFrameRangeToSequence @{sequence=$scene;startFrame=$frame;endFrame=$frame;timeUnit='TickResolution';label=$label}|Out-Null
    }
    $after=Read-MasterTimeline
    if (@(Test-MasterTiming $after).Count -or $after.GetPlaybackEnd -ne $endFrame) {throw 'Rejected edit, not saving'}
    if ((Invoke-FxOperation $assets SaveAsset @{assetPath=$scene.refPath}) -eq $false) {throw 'Timeline failed to save'}
}
$live=Read-MasterTimeline
if (@(Test-MasterTiming $live).Count -or $live.GetPlaybackEnd -ne $endFrame) {throw 'Unexpected settlement scene timing'}
if ($Receipt) {
    @{before=$before;live=$live;path=$scene.refPath;hold=$cfg.Balance.CombatResolveHoldSeconds}|ConvertTo-Json -Depth 35|Set-Content -LiteralPath $Receipt -Encoding utf8
}
Write-Output "Verified $($scene.refPath) 0.90 + 4.30 s (Strike 1.15, Impact 1.95, Recover 3.25)"

