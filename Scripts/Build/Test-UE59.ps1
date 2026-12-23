[CmdletBinding()]
param(
    [string]$EngineRoot='G:\Program Files\Epic Games\UE_5.9',
    [string]$OutputDirectory,
    [switch]$SkipBuild,
    [switch]$DataValidation,
    [switch]$PIE,
    [switch]$NoUBA,
    [ValidateRange(1, 1024)][int]$MaxParallelActions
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
    $buildOptions = @('-DisableUnity', '-WaitMutex', '-NoHotReloadFromIDE')
    if ($NoUBA) { $buildOptions += '-NoUBA' }
    if ($MaxParallelActions) { $buildOptions += "-MaxParallelActions=$MaxParallelActions" }
    foreach ($target in 'ElyGambitEditor','ElyGambit') {
        $log=Join-Path $dir "$target-build.log"
        & "$EngineRoot\Engine\Build\BatchFiles\Build.bat" $target Win64 Development "-Project=$project" @buildOptions "-Log=$log"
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
$expect = @(& (Join-Path $PSScriptRoot 'Get-UE59ContractFilters.ps1'))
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
