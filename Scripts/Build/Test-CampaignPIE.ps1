[CmdletBinding()]
param(
    [string]$EngineRoot='G:\Program Files\Epic Games\UE_5.9',
    [int]$Seed=110500,
    [ValidateSet('Natural','Title','Board','Retry')][string]$Scenario='Natural',
    [ValidateSet('Unity','Story','OriginFlower')][string]$Route='Unity',
    [string]$OutputDirectory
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
    ('"'+$project+'"'),'-unattended','-NoSplash','-NoLiveCoding','-nop4','-RenderOffscreen',
    '-d3d12','-ResX=1920','-ResY=1080','-windowed','-culture=en',"-EGBalanceSeed=$Seed","-EGBalanceRoute=$Route",
    ('"-EGContractOutput='+$dir+'"'),'"-LogCmds=LogAutomationTest Log"',('"-ExecCmds=Automation RunTests '+$test+'"'),'"-TestExit=Automation Test Queue Empty"',
    ('"-ReportExportPath='+$dir+'\Automation"'),('"-abslog='+$dir+'\automation.log"')
)
$start=[DateTime]::UtcNow
$proc=Start-Process -FilePath (Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe') -ArgumentList $arguments -PassThru -WindowStyle Hidden
$proc.Id | Set-Content (Join-Path $dir 'pid.txt')
$proc.WaitForExit()
if ($proc.ExitCode -ne 0) { throw "UE process exited with $($proc.ExitCode). Inspect $dir\automation.log" }
$report=Join-Path $dir 'Automation/index.json'
$result=& (Join-Path $root 'Scripts/Optimization/Get-AutomationOutcome.ps1') -ReportFile $report -NotBeforeUtc $start -RequiredFilters @($test)
if (!$result.Passed) { throw "Graphical flow failed. Inspect $report" }

# Require semantic receipts as well as the automation exit code.
$events=((Get-Content $report -Raw | ConvertFrom-Json -Depth 60).tests | Where-Object fullTestPath -eq $test).entries.event.message -join "`n"
if ($Scenario -in 'Title','Board') {
    $marker=$Scenario.ToUpperInvariant()+'=checked'
    if ($events -notmatch $marker) {throw "Missing menu interaction receipts. Inspect $report"}
    [pscustomobject]@{Scenario=$Scenario;Report=$report;Verified=$true} | ConvertTo-Json |
        Tee-Object -FilePath (Join-Path $dir 'outcome.json')
    return
}
$numbers=@([regex]::Matches($events,'receipt=(\d+) won=') | ForEach-Object { $_.Groups[1].Value })
$sequence=if ($Scenario -eq 'Retry') { '12345677' } else { '1234567' }
if (($numbers -join '') -ne $sequence -or $events -notmatch 'INPUT=checked orders=[1-9]\d* merges=\d+ meters=1 hits=1') {
    throw "Incomplete UI or stage receipts. Inspect $report"
}
if ($Scenario -eq 'Retry' -and $events -notmatch 'RETRY=checked stage=6 restored_inventory_rewards_receipts') {
    throw "Missing checkpoint restoration. Inspect $report"
}
if ($events -notmatch 'MENU_RETURN=checked' -or $events -notmatch "OUTCOME=natural_victory stage=7 route=$Route\b" -or $events -notmatch 'ROUND_TRIP=checked stage=1\b') {
    throw "No verified stage-seven victory and restart. Inspect $report"
}
[pscustomobject]@{Scenario=$Scenario;Seed=$Seed;Route=$Route;Report=$report;Receipts=$numbers;VictoryAndRestart=$true} | ConvertTo-Json |
    Tee-Object -FilePath (Join-Path $dir 'outcome.json')
