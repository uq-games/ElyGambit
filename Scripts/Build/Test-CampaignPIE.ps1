[CmdletBinding()]
param(
    [string]$EngineRoot='G:\Program Files\Epic Games\UE_5.9',
    [int]$Seed=110500,
    [ValidateSet('Natural','Title','Board','Retry','Signets','Review','Pause','Showdown','Etchings','Echoes')][string]$Scenario='Natural',
    [ValidateSet('Unity','Story','OriginFlower')][string]$Route='Unity',
    [ValidateSet('Bow','Motion','Fire','Echo','Focus','Cadence','Curtain','CurtainChord','CurtainBloom','CurtainDawn','Prism','Ocean','Forge','Canvas','Abyss','Enrage','Mirror','Shared')][string]$Review='Bow',
    [switch]$Measure,
    [switch]$TracePause,
    [switch]$TraceReturn,
    [switch]$TimingOnly,
    [switch]$TextureReview,
    [switch]$ActionReview,
    [string]$OutputDirectory,
    [switch]$CheckMovieSkip
)

$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$project=Join-Path $root 'ElyGambit.uproject'
if (Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' OR Name='UnrealEditor-Cmd.exe'" |
    Where-Object CommandLine -like "*$project*") { throw 'Close this project editor before running graphical PIE.' }
if (!$OutputDirectory) {
    $OutputDirectory=Join-Path $root ('Saved/UE59/Natural-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
}
$dir=(New-Item -ItemType Directory -Path $OutputDirectory).FullName
$test="ElyGambit.Integration.FullFlow.$Scenario"
$arguments=@(
    ('"'+$project+'"'),'-unattended','-NoEOS','-DisablePlugins=Fab','-ini:Engine:[SystemSettings]:HomeScreen.EnableHomeScreen=0','-NoSplash','-NoLiveCoding','-ModelContextProtocolPort=8019','-nop4','-RenderOffscreen',
    '-d3d12','-ResX=1920','-ResY=1080','-windowed','-culture=en',"-EGReview=$Review","-EGBalanceSeed=$Seed","-EGBalanceRoute=$Route",
    ('"-EGContractOutput='+$dir+'"'),'"-LogCmds=LogAutomationTest Log"',('"-ExecCmds=Automation RunTests '+$test+'"'),'"-TestExit=Automation Test Queue Empty"',
    ('"-ReportExportPath='+$dir+'\Automation"'),('"-abslog='+$dir+'\automation.log"')
)
if ($CheckMovieSkip) {
    if ($Scenario -ne 'Natural' -or $Route -ne 'OriginFlower' -or $TimingOnly -or $ActionReview -or $TextureReview) {
        throw 'Run the replay skip check separately on Natural -Route OriginFlower.'
    }
    $arguments+='-EGCheckMovieSkip'
}
if ($ActionReview) {
    if ($Scenario -ne 'Natural' -or $TimingOnly) {throw 'Attack photography requires a separate natural capture run'}
    $arguments+='-EGActionReview'
}
if ($TimingOnly -and ($Scenario -notin 'Natural','Retry' -or $TextureReview)) {
    throw 'TimingOnly is for unscreened campaign runs only.'
}
if ($TextureReview -and $Scenario -notin 'Board','Natural') {throw 'Texture captures require Board or Natural.'}
if ($TraceReturn) {
    if ($Scenario -notin 'Natural','Retry') {throw 'TraceReturn requires a complete campaign'}
    $arguments+=@('-EGTraceReturn','-statnamedevents')
}
if ($TracePause) {
    if ($Scenario -ne 'Pause') {throw 'TracePause requires the pause probe'}
    $arguments+=@('-EGPauseTrace','-statnamedevents')
}
if ($Scenario -eq 'Pause') {$Measure=$true}
if ($Measure -or $TimingOnly -or $TextureReview) {$arguments+='-EGMeasure'}
if ($TimingOnly) {$arguments+='-EGTimingOnly'}
if ($TextureReview) {$arguments+='-EGTextureReview'}
$start=[DateTime]::UtcNow
$proc=Start-Process -FilePath (Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe') -ArgumentList $arguments -PassThru -WindowStyle Hidden
$proc.Id | Set-Content (Join-Path $dir 'pid.txt')
$proc.WaitForExit()
if ($proc.ExitCode -ne 0) { throw "UE process exited with $($proc.ExitCode). Inspect $dir\automation.log" }
$report=Join-Path $dir 'Automation/index.json'
$result=& (Join-Path $root 'Scripts/Optimization/Get-AutomationOutcome.ps1') -ReportFile $report -NotBeforeUtc $start -RequiredFilters @($test)
if (!$result.Passed) { throw "Graphical flow failed. Inspect $report" }

if ($Measure -or $TimingOnly -or $TextureReview) {
    $recordings=@(Get-ChildItem -LiteralPath $dir -Filter 'RunFrames-*.csv')
    if (!$recordings.Count -or $recordings[0].Length -lt 5000) {throw "No frame measurements. $dir"}
}
if ($TimingOnly -and @(Get-ChildItem -LiteralPath $dir -Filter '*.png').Count) {throw "Screenshots in timing run. $dir"}
if ($ActionReview) {
    foreach($name in 'Live1_Eden_RightGunPoint','Live1_Eden_LeftGunPoint','Live2_Griseo','Live3_Aponia','Live5_Eden_RightGunPoint','Live5_Eden_LeftGunPoint') {
        if (@(Get-ChildItem -LiteralPath $dir -Filter "${name}_??.png").Count -ne 5) {throw "Missing natural launch samples for $name"}
    }
    foreach($side in 'Boss_Corruption','Hero') {
        $bursts=@(Get-ChildItem -LiteralPath $dir -Filter ('Live7_' + $side + '_*_??.png') | Group-Object { $_.BaseName -replace '_[0-9]{2}$','' })
        if (!$bursts.Count -or @($bursts | Where-Object Count -ne 5).Count) {
            throw "Missing or incomplete finale action burst for $side"
        }
    }
    $readout = Select-String -LiteralPath (Join-Path $dir 'automation.log') -Pattern 'EG boss readout samples=[1-9][0-9]* contacts=0\b'
    if (@($readout).Count -ne 1) {throw "Missing clean boss panel measurements $dir"}
    & python "$PSScriptRoot/review_numbers.py" $dir --strict
    if ($LASTEXITCODE) {throw "Finale number readability or coverage failed. Inspect $dir/NumberReview.json"}
    & python "$PSScriptRoot/review_sources.py" $dir --output "$dir/Origins.json" --strict
    if ($LASTEXITCODE) {throw "Finale number motion or source tracking failed. Inspect $dir/Origins.json"}
    if (!$TextureReview) {
        & python "$PSScriptRoot/review_frames.py" $dir
        if ($LASTEXITCODE) {throw 'Failed to assemble the natural action review'}
    }
}
if ($TextureReview) {
    $expected=if ($Scenario -eq 'Board') {@('Menu','Drag','HandHover','Shop','HUD','Inspect')}
              else {@('Reward2','Reward4','Routes','Combat','Boss')}
    foreach ($group in $expected) {
        if (@(Get-ChildItem -LiteralPath $dir -Filter "Textures_$($group)_??.png").Count -ne 6) {
            throw "Missing texture review sequence $group in $dir"
        }
    }
    & python "$PSScriptRoot/review_frames.py" $dir
    if ($LASTEXITCODE) {throw 'Failed to assemble the texture review'}
}
# Require semantic receipts as well as the automation exit code.
$events=((Get-Content $report -Raw | ConvertFrom-Json -Depth 60).tests | Where-Object fullTestPath -eq $test).entries.event.message -join "`n"
if ($Scenario -eq 'Showdown') {
    if ($events -notmatch 'SHOWDOWN=checked captures=105 receipts=5 slot=[0-3] pressure=50-80-65 rolls=7') {
        throw "Missing showdown receipts $dir"
    }
    $items=@('Pressure_Open','Pressure_Preview','Pressure_Low','Pressure_High','Pressure_Deep',
             'Shop_Safe','Shop_Missed','Shop_Tainted','Shop_Hover','Shop_Clean','Shop_Sold')
    foreach($outcome in 'Victory','Defeat'){
        foreach($beat in 'Hold','Challenge','Flight','Hit','Recover'){$items += "${outcome}_$beat"}
    }
    foreach($prefix in $items){
        foreach($sample in 1..5){
            if(!(Test-Path -LiteralPath (Join-Path $dir "${prefix}_0$sample.png"))){ throw "Missing $prefix sample $sample" }
        }
    }
}
if ($Scenario -in 'Etchings','Echoes') {
    & python "$PSScriptRoot/verify_signets.py" $dir --scenario $Scenario
    if ($LASTEXITCODE) {throw 'Signet interaction, effect or photo evidence failed'}
    if ($Scenario -eq 'Etchings') {
        & python "$PSScriptRoot/review_imprints.py" $dir --center-y 392 --strict
        if ($LASTEXITCODE) {throw 'Failed 1080p signet readability or UI animation checks'}
    }
}
if ($Scenario -eq 'Showdown' -or $TimingOnly) {
    & python "$PSScriptRoot/verify_showdown.py" $dir --scenario $Scenario
    if ($LASTEXITCODE) {throw "Invalid showdown evidence $dir"}
}
if ($Scenario -eq 'Review' -and $Review -in 'Prism','Ocean','Forge','Canvas','Abyss','Enrage','Mirror','Shared') {
    if ($events -notmatch "REVIEW=checked set=$Review captures=(\d+) groups=(\d+)") {throw "Missing effect review $Review"}
    $count=[int]$Matches[1]
    $groups=[int]$Matches[2]
    $series=@(Get-ChildItem -LiteralPath $dir -Filter "${Review}_*_??.png"|Group-Object {$_.BaseName -replace '_\d{2}$',''})
    if($groups -lt 6 -or $series.Count -ne $groups -or $count -ne 5*$groups -or
       @($series|Where-Object Count -ne 5).Count -or [regex]::Matches($events,'FX sample=').Count -ne $count){
        throw "Missing live cue frames in $dir"
    }
    & python "$PSScriptRoot/review_frames.py" $dir
    if ($LASTEXITCODE) {throw 'Failed to assemble the effects review'}
} elseif ($Scenario -eq 'Review') {
    $expectedSamples=if ($Review -eq 'Cadence') {48} elseif ($Review -eq 'Focus') {42} elseif ($Review -like 'Curtain*') {12} else {30}
    if ($events -notmatch "REVIEW=checked set=$Review captures=$expectedSamples" -or
        @(Get-ChildItem -LiteralPath $dir -Filter "${Review}_*_??.png").Count -ne $expectedSamples) {
        throw "Missing review frames for $Review"
    }
}
if ($Scenario -in 'Title','Board','Signets','Review','Pause','Showdown','Etchings','Echoes') {
    if ($Scenario -eq 'Board') {
        foreach ($order in 'ORDER=checked commit=1 deferred=1 publishedBeforeWorldTick=1 reorder=1 deploy=1',
                          'SLOTS=checked shrink=1 grow=1 fresh=1',
                          'DROP=checked cleared=reorder,deploy,cancel') {
            if ($events -notmatch ('(?m)^' + [regex]::Escape($order) + '\b')) {
                throw "Missing board interaction '$order'. Inspect $report"
            }
        }
    }
    $marker=$Scenario.ToUpperInvariant()+'=checked'
    if ($events -notmatch $marker) {throw "Missing menu interaction receipts. Inspect $report"}
    [pscustomobject]@{Scenario=$Scenario;Report=$report;Verified=$true} | ConvertTo-Json |
        Tee-Object -FilePath (Join-Path $dir 'outcome.json')
    return
}
$skipped = [regex]::Matches($events,'(?m)^TRANSFORMATION=skipped_paused_resumed\b').Count
if ($skipped -ne [int]$CheckMovieSkip.IsPresent) {throw "Unexpected skipped interludes. Inspect $report"}
$transformations = $skipped + [regex]::Matches($events,'(?m)^TRANSFORMATION=decoded_paused_resumed\b').Count
if (!$TimingOnly -and $transformations) {
    # Inspect each clip, including replays. Exclude the Skip button and screen notices.
    Add-Type -AssemblyName System.Drawing
    for ($play=1; $play -le $transformations; ++$play) {
        $file = if ($play -eq 1) {'Transformation.png'} else {"Transformation$play.png"}
        $frame = [System.Drawing.Bitmap]::FromFile((Join-Path $dir $file))
        try {
            if ($frame.Width -ne 1920 -or $frame.Height -ne 1080) { throw "Invalid transformation viewport. $dir" }
            $luma = [Collections.Generic.List[int]]::new()
            for ($y=270; $y -lt 810; $y+=18) {
                for ($x=480; $x -lt 1440; $x+=24) {
                    $pixel = $frame.GetPixel($x,$y)
                    $luma.Add((77*[int]$pixel.R + 150*[int]$pixel.G + 29*[int]$pixel.B) -shr 8)
                }
            }
            $luma.Sort()
            $spread = $luma[$luma.Count * 9/10] - $luma[$luma.Count / 10]
            if ($spread -lt 16) { throw "Blank transformation frame (p90-p10=$spread). Inspect $dir\$file" }
            Write-Host "Transformation frame $play p90-p10=$spread"
        } finally {
            $frame.Dispose()
        }
    }
}
$numbers=@([regex]::Matches($events,'receipt=(\d+) won=') | ForEach-Object { $_.Groups[1].Value })
$sequence=if ($Scenario -eq 'Retry') { '12345677' } else { '1234567' }
if (($numbers -join '') -ne $sequence -or $events -notmatch 'INPUT=checked orders=[1-9]\d* merges=\d+ meters=1 hits=1') {
    throw "Incomplete UI or stage receipts. Inspect $report"
}
if ([regex]::Matches($events,'(?m)^SEAL=checked reward=\w+ held=[0-9.]+ observed=[0-9.]+').Count -ne 1 -or
    [regex]::Matches($events,'(?m)^HOLD=checked reward=\w+ stage=2\b').Count -ne 1) {
    throw "Missing or duplicate long-hold transaction. Inspect $report"
}
if ($Scenario -eq 'Retry' -and ($events -notmatch 'STORY=checked saved=2 gifts=9 hand=11 limit=10 warning=1' -or
    $events -notmatch 'OVERFLOW_UI=checked gap=' -or
    $events -notmatch 'OVERFLOW=checked hand=10 gold=\d+')) {
    throw "Missing Story gift, overflow sale or refund evidence. Inspect $report"
}
if ($Scenario -eq 'Retry' -and $events -notmatch 'RETRY=checked stage=6 restored_inventory_rewards_receipts') {
    throw "Missing checkpoint restoration. Inspect $report"
}
if ($events -notmatch 'MENU_RETURN=checked' -or $events -notmatch "OUTCOME=natural_victory stage=7 route=$Route\b" -or $events -notmatch 'ROUND_TRIP=checked stage=1\b') {
    throw "No verified stage-seven victory and restart. Inspect $report"
}
[pscustomobject]@{Scenario=$Scenario;Seed=$Seed;Route=$Route;Report=$report;Receipts=$numbers;VictoryAndRestart=$true} | ConvertTo-Json |
    Tee-Object -FilePath (Join-Path $dir 'outcome.json')
