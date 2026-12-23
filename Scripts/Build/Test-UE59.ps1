[CmdletBinding()]
param(
    [string]$EngineRoot='G:\Program Files\Epic Games\UE_5.9',
    [string]$OutputDirectory,
    [switch]$SkipBuild,
    [switch]$DataValidation,
    [switch]$PIE
)

$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$project=Join-Path $root 'ElyGambit.uproject'
if (!$OutputDirectory) {
    $OutputDirectory=Join-Path $root ('Saved\UE59\Regression-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
}
if (Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' OR Name='UnrealEditor-Cmd.exe'" |
    Where-Object CommandLine -like "*$project*") { throw 'An editor is already using this project.' }
$dir=(New-Item -ItemType Directory -Path $OutputDirectory).FullName
$report=Join-Path $dir 'architecture.json'
& python (Join-Path $PSScriptRoot 'check_architecture.py') --final | Tee-Object -FilePath $report
if ($LASTEXITCODE -ne 0) { throw "Check the dependency report at $report" }
& python (Join-Path $root 'Scripts/LivePatch/test_livepatch.py') -v
if ($LASTEXITCODE -ne 0) { throw 'LivePatch 1.0 contract failed' }

& python (Join-Path $PSScriptRoot 'test_numbers.py') -v
if ($LASTEXITCODE -ne 0) { throw 'Floating number audit checks failed' }

& python (Join-Path $PSScriptRoot 'verify_signets.py')
if ($LASTEXITCODE -ne 0) { throw 'Signet source or catalog differs' }

if (!$SkipBuild) {
    foreach ($target in 'ElyGambitEditor','ElyGambit') {
        $log=Join-Path $dir "$target-build.log"
        & "$EngineRoot\Engine\Build\BatchFiles\Build.bat" $target Win64 Development "-Project=$project" -DisableUnity -WaitMutex -NoHotReloadFromIDE "-Log=$log"
        if ($LASTEXITCODE -ne 0) { throw "$target failed. Inspect $log" }
    }
}

# UBT can merge earlier manifests when the engine BuildId stays the same.
# Check the emitted editor modules and the native class index before launching automation.
$bin=Join-Path $root 'Binaries/Win64'
$declared=(Get-Content -LiteralPath $project -Raw | ConvertFrom-Json).Modules.Name
foreach ($index in 'UnrealEditor.modules','UnrealEditor.uclasses') {
    $manifest=Get-Content -LiteralPath (Join-Path $bin $index) -Raw | ConvertFrom-Json -AsHashtable
    if (Compare-Object $declared @($manifest.Modules.Keys)) {
        throw "$index differs from the project. Check stale UE build products in $bin"
    }
    if ($index -eq 'UnrealEditor.modules') {
        foreach ($file in $manifest.Modules.Values) {
            if (!(Test-Path -LiteralPath (Join-Path $bin $file) -PathType Leaf)) { throw "Missing $file" }
        }
    }
}

& python (Join-Path $PSScriptRoot 'check_player_copy.py')
if ($LASTEXITCODE -ne 0) { throw 'Player-facing copy differs from the reviewed document' }
# Check every fixed contract and derive the expected reward and montage suites from production data.
# A missing scenario, an unregistered class or an empty parameter list must fail the run.
$required=@(
    'Architecture.PublicContracts','Architecture.BaseVersion','SevenStage.PrimaryCampaign',
    'Contract.Data.AssetManagerAndDataValidation','Contract.Data.AuthoredGrowthAndEliteScaling',
    'Contract.Data.GrowthPromotionsAndRewards','Contract.Maps.FormalEntryAndSingleBoard',
    'Contract.Board.SharedAvatarAndRoundCleanup','Contract.Board.GeometryAndPath',
    'Contract.Board.CompositeDeployment','Contract.Board.HeadOnAvoidance',
    'Contract.Board.CornerQueue','Contract.Board.ApproachAndFill','Contract.Board.DiagonalMeeting','Contract.Board.BarrierReach',
    'Contract.GAS.CastRetainsFocus','Contract.Run.CombatReadiness',
    'Contract.Economy.AtomicOrders','Contract.Economy.CombatTrade','Contract.Economy.MergeWithdrawAndCostBasis','Contract.Economy.PromotionsGiftsAndOverflow',
    'Contract.Run.CorruptionStatsAndEncounters','Contract.Run.PollutionLockBuyAndCleanse',
    'Contract.Run.PollutedCheckpointAndReroll','Contract.Run.PollutionProbabilityPerShop',
    'Contract.Run.SevenStagesAndAtomicRetry','Contract.Run.EnemyPlansAndCancellation','Contract.Run.PhaseClockAndIntroToken','Contract.Run.EmptyDefeat','Contract.Run.EmptyCheckpoint',
    'Contract.GAS.MetaDamageHealingAndLayeredShield','Contract.GAS.CostControlAndCommitOnce','Contract.GAS.FatalPreventionAndDeath',
    'Contract.GAS.Monsters.ProjectileHasteHealAndSeed','Contract.GAS.Boss.PhasesAndNavigation',
    'Contract.GAS.Boss.SpreadMimicAndSeed','Contract.GAS.Boss.TimeoutAndEnrage',
    'Contract.Presentation.StreamingCueLibrary','Contract.Presentation.StreamBudget','Contract.Presentation.MountedParts','Contract.Presentation.NiagaraCatalog','Contract.Presentation.EffectBindings','Contract.Presentation.NiagaraSpriteAxes','Contract.Presentation.SignetImpressions','Contract.Presentation.FlightArc','Contract.Presentation.FlightProfiles','Contract.Presentation.WingBank','Contract.Presentation.GlassBow','Contract.Presentation.GrowingStroke','Contract.GAS.ConfirmedShot',
    'Contract.GAS.LaunchClock','Contract.Presentation.ContactClock','Contract.UI.OwnerColumn',
    'Contract.UI.SubtotalFreeze','Contract.UI.CrowdedBoss',
    'Contract.UI.ThreeFocusLanes','Contract.UI.FocusHandover','Contract.UI.NumberSubtotal','Contract.UI.PeriodicColumns',
    'Contract.UI.DisplayTrial','Contract.UI.SplitShieldLoss','Contract.UI.UnitGaugeReadability','Contract.UI.NumberBadgeRows','Contract.UI.FinaleCrowd',
    'Contract.UI.RiseAndHold','Contract.UI.VitalsMiddleColumn',
    'Contract.LivePatch.Ed25519Release','Contract.LivePatch.BoundedStorage','Contract.LivePatch.MenuConfirmationSnapshot','Contract.LivePatch.SignedBaselineAndValidation',
    'Contract.UI.CombatReadability','Contract.UI.CriticalColumn','Contract.UI.NumberMeterClearance','Contract.UI.NumberSharedMeters','Contract.UI.NumberBetweenRows','Contract.Presentation.ActionTiming','Contract.Presentation.OvertimeTransition','Contract.UI.ActivationAndInput','Contract.UI.DesignerAndBindings','Contract.UI.CompiledViewModels'
)
foreach ($hero in 'AponiaDiscipline','EdenNotesAndPeriodicSong','Elysia','GriseoAdultAndKnight','HuaAndCollapsedHua',
    'HumanBowAndEntry','HumanOriginAndFinisher','MobiusNonRecursiveLink','PardoAndCan','SakuraFacingAndExecution','VillV') {
    $required+="Contract.GAS.Heroes.$hero"
}
$catalog=Get-Content -Raw -Encoding utf8 (Join-Path $PSScriptRoot 'Campaign/Catalog.json') | ConvertFrom-Json -AsHashtable
foreach ($key in $catalog.Keys) {
    if ($key -match '^Stigmata/DA_(?:Stigmata|Route)_(\w+)$') {
        $required+="Contract.GAS.Rewards.$($Matches[1])"
    } elseif ($key -match '^Heroes/DA_((Hero|Boss|Monster|Summon)_\w+)$') {
        $required+="Contract.Presentation.Montage.$($Matches[1]).Basic"
        if ($Matches[2] -ne 'Summon') {
            $required+="Contract.Presentation.Montage.$($Matches[1]).Ultimate"
        }
    }
}
$expect=$required | ForEach-Object { '^ElyGambit.'+$_+'$' }
$checks=Join-Path $root 'Scripts/Optimization/Run-Checks.ps1'
& $checks -Steps Tests -EngineRoot $EngineRoot -NullRHI -OutputDirectory $dir `
    -Tests 'ElyGambit.Contract.+ElyGambit.Architecture.+ElyGambit.SevenStage.PrimaryCampaign' -ExpectedTestFilters $expect

if ($DataValidation) {
    $log=Join-Path $dir 'DataValidation.log'
    & "$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $project -run=DataValidation -unattended -NoEOS -DisablePlugins=Fab -nop4 -nosplash `
        -NoLiveCoding -nullrhi -nosound -culture=en '-logcmds=LogDataValidation Log,LogContentValidation Log' "-abslog=$log"
    if ($LASTEXITCODE -ne 0) { throw "DataValidation failed. Inspect $log" }
    $text=Get-Content -LiteralPath $log -Raw -Encoding utf8
    if ($text -notmatch 'Starting to validate [1-9]\d* assets' -or
        $text -notmatch 'EGCatalogValidator : [1-9]\d*' -or $text -notmatch 'Successfully finished running DataValidationCommandlet' -or
        $text -notmatch 'Success - 0 error\(s\)' -or $text -match 'Data validation FAILED|Ensure condition failed|Fatal error:') {
        throw "No complete validation for the project and campaign assets. Inspect $log"
    }
}

if ($PIE) {
    $test=Join-Path $PSScriptRoot 'Test-CampaignPIE.ps1'
    foreach ($scenario in 'Title','Board','Natural','Retry') {
        $route=if ($scenario -eq 'Retry') { 'OriginFlower' } else { 'Unity' }
        & $test -EngineRoot $EngineRoot -Scenario $scenario -Route $route -OutputDirectory (Join-Path $dir $scenario)
    }
}
