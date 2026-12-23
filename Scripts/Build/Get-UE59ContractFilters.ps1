[CmdletBinding()]
param(
    [string]$CatalogPath = (Join-Path $PSScriptRoot 'Campaign/Catalog.json')
)

$ErrorActionPreference = 'Stop'
# List the required behaviours independently of test discovery. Otherwise a deleted
# test, a skipped module, or an empty parameter list would silently shrink coverage.
$suites = [ordered]@{
    'Architecture' = @(
        'BaseVersion', 'PublicContracts'
    )
    'Contract.Board' = @(
        'ApproachAndFill', 'BarrierReach', 'CancelDuringSummon', 'CompositeDeployment', 'CornerQueue',
        'DiagonalMeeting', 'MovementReplay',
        'GeometryAndPath', 'HeadOnAvoidance', 'SharedAvatarAndRoundCleanup', 'SpawnRollback'
    )
    'Contract.Data' = @(
        'AssetManagerAndDataValidation', 'AuthoredGrowthAndEliteScaling', 'GrowthPromotionsAndRewards'
    )
    'Contract.Economy' = @(
        'AtomicOrders', 'CancelDuringNotification', 'CombatTrade', 'MergeWithdrawAndCostBasis',
        'PromotedShopMerge', 'PromotionsGiftsAndOverflow'
    )
    'Contract.GAS' = @(
        'AbilitySetBindingAndRollback', 'CancelDuringCommit', 'CastRetainsFocus', 'ConfirmedShot',
        'CostControlAndCommitOnce', 'DeferredAbilityEnd',
        'FatalPreventionAndDeath', 'LaunchClock', 'MetaDamageHealingAndLayeredShield', 'RoundLifetime'
    )
    'Contract.GAS.Boss' = @(
        'PhasesAndNavigation', 'SpreadMimicAndSeed', 'TimeoutAndEnrage'
    )
    'Contract.GAS.Heroes' = @(
        'AponiaDiscipline', 'EdenNotesAndPeriodicSong', 'Elysia', 'GriseoAdultAndKnight', 'HuaAndCollapsedHua',
        'HumanBowAndEntry', 'HumanOriginAndFinisher', 'MobiusNonRecursiveLink', 'PardoAndCan',
        'SakuraFacingAndExecution', 'VillV'
    )
    'Contract.GAS.Monsters' = @(
        'ProjectileHasteHealAndSeed'
    )
    'Contract.LivePatch' = @(
        'BoundedStorage', 'Ed25519Release', 'MenuConfirmationSnapshot', 'SignedBaselineAndValidation'
    )
    'Contract.Maps' = @(
        'FormalEntryAndSingleBoard'
    )
    'Contract.Presentation' = @(
        'ActionTiming', 'ContactClock', 'EffectBindings', 'EncounterAssetPlan', 'FlightArc', 'FlightProfiles', 'GlassBow',
        'GrowingStroke', 'MountedParts', 'NiagaraCatalog', 'NiagaraSpriteAxes', 'OvertimeTransition',
        'SignetImpressions', 'StreamBudget', 'StreamingCueLibrary', 'WingBank'
    )
    'Contract.Run' = @(
        'CancelDuringCombatStart', 'CancelDuringPublication', 'ClockIdentity', 'CombatReadiness',
        'CorruptionStatsAndEncounters', 'EmptyCheckpoint', 'EmptyDefeat', 'EnemyPlansAndCancellation',
        'PhaseClockAndIntroToken', 'PollutedCheckpointAndReroll', 'PollutionLockBuyAndCleanse',
        'PollutionProbabilityPerShop', 'RewardDrawReplay', 'SevenStagesAndAtomicRetry'
    )
    'Contract.UI' = @(
        'ActivationAndInput', 'CombatReadability', 'CompiledViewModels', 'ContestedShieldBreak',
        'CriticalColumn', 'CrowdedBoss', 'DesignerAndBindings', 'DisplayTrial', 'EarlyFinisher', 'FinaleCrowd',
        'FlightProjection', 'FlightReplay', 'FocusHandover', 'FrontlineReceipts', 'ModelRegistry',
        'MultipleFinishers', 'NumberBadgeRows', 'NumberBetweenRows', 'NumberFocus', 'NumberMeterClearance',
        'NumberSharedMeters', 'NumberSubtotal', 'OwnerColumn', 'PeriodicColumns', 'RiseAndHold',
        'SplitShieldLoss', 'SubtotalFreeze', 'ThreeFocusLanes', 'UnitGaugeReadability', 'VitalsDuringHold',
        'VitalsMiddleColumn'
    )
    'SevenStage' = @(
        'PrimaryCampaign'
    )
}

$catalog = Get-Content -LiteralPath $CatalogPath -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$rewards = [Collections.Generic.List[string]]::new()
$montages = [Collections.Generic.List[string]]::new()
foreach ($key in $catalog.Keys) {
    if ($key -match '^Stigmata/DA_(?:Stigmata|Route)_(\w+)$') {
        $rewards.Add($Matches[1])
    } elseif ($key -match '^Heroes/DA_((Hero|Boss|Monster|Summon)_\w+)$') {
        $montages.Add("$($Matches[1]).Basic")
        if ($Matches[2] -ne 'Summon') {
            $montages.Add("$($Matches[1]).Ultimate")
        }
    }
}
$suites['Contract.GAS.Rewards'] = $rewards
$suites['Contract.Presentation.Montage'] = $montages

# Get-AutomationOutcome treats ^...$ as a literal full path, case-insensitively.
$seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
foreach ($suite in $suites.GetEnumerator()) {
    if (!$suite.Value.Count) { throw "Empty contract suite: $($suite.Key)" }
    foreach ($case in $suite.Value) {
        $name = "ElyGambit.$($suite.Key).$case"
        if (!$seen.Add($name)) { throw "Duplicate contract: $name" }
        '^' + $name + '$'
    }
}
