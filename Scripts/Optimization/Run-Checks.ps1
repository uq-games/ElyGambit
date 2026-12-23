[CmdletBinding()]
param(
    [ValidateSet('Build','Tests','Cook','Package')][string[]]$Steps=@('Build','Tests'),
    [string]$Tests='ElyGambit',
    [string]$EngineRoot='G:\Program Files\Epic Games\UE_5.9',
    [string]$OutputDirectory,
    [int]$ParallelActions=8,
    [switch]$NullRHI,
    [string[]]$ExpectedTestFilters=@()
)
$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$project=Join-Path $root 'ElyGambit.uproject'
if(!$OutputDirectory){$OutputDirectory=Join-Path $root ('Saved\Optimization\'+(Get-Date -Format 'yyyyMMdd-HHmmss'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Path $OutputDirectory -Force|Out-Null
$editors=@(Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' OR Name='UnrealEditor-Cmd.exe'"|Where-Object {$_.CommandLine -like "*$project*"})
if($editors.Count){throw 'Close this project editor normally before invoking offline build/test/cook checks. Use official MCP for checks in an existing editor.'}
$summary=[ordered]@{project=$project;startedAt=(Get-Date -Format o);steps=@();nullRHI=[bool]$NullRHI;scope='Offline checks; automation does not prove PIE, real input or visual acceptance.'}
try{
    if('Build' -in $Steps){
        foreach($target in @('ElyGambitEditor','ElyGambit')){
            $log=Join-Path $OutputDirectory ($target+'-build.log')
            & "$EngineRoot\Engine\Build\BatchFiles\Build.bat" $target Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE "-MaxParallelActions=$ParallelActions" "-Log=$log"
            $summary.steps+=@{name=$target+'Build';exitCode=$LASTEXITCODE;log=$log}
            if($LASTEXITCODE -ne 0){throw "$target build failed: $LASTEXITCODE"}
        }
    }
    if('Tests' -in $Steps){
        $requestedFilters=@($Tests -split '\+' | ForEach-Object {$_.Trim()} | Where-Object {$_})
        $groupFilters=@($requestedFilters | Where-Object { $_.StartsWith('Group:',[StringComparison]::OrdinalIgnoreCase) })
        if($groupFilters.Count -gt 0 -and $ExpectedTestFilters.Count -eq 0){throw 'Group selectors need -ExpectedTestFilters listing the expected test names or prefixes; group membership lives in editor settings.'}
        $requiredFilters=@($requestedFilters | Where-Object { !$_.StartsWith('Group:',[StringComparison]::OrdinalIgnoreCase) })+$ExpectedTestFilters
        $report=Join-Path $OutputDirectory 'Automation'
        $log=Join-Path $OutputDirectory 'automation.log'
        # A headless contract run has no editor Home panel. Avoid the panel's unrelated
        # HTTP availability probe inside individual tests. Keep automation warning checks intact.
        # Single-player automation uses neither EOS nor the editor storefront that requires it.
        $testArguments=@($project,'-unattended','-NoEOS','-DisablePlugins=Fab','-ini:Engine:[SystemSettings]:HomeScreen.EnableHomeScreen=0','-nop4','-culture=en','-nosound','-nosplash','-LogCmds=LogAutomationTest Log',"-ExecCmds=Automation RunTests $Tests",'-TestExit=Automation Test Queue Empty',"-ReportExportPath=$report","-abslog=$log")
        if($NullRHI){$testArguments+=@('-nullrhi','-Multiprocess')}
        $testStartedUtc=[datetime]::UtcNow
        & "$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" @testArguments
        $automationExitCode=$LASTEXITCODE
        $step=@{name='Automation';filter=$Tests;exitCode=$automationExitCode;report=$report;log=$log}
        $summary.steps+=$step
        if($automationExitCode -ne 0){throw "Automation process failed: $automationExitCode"}
        # UE can exit successfully when the queue is empty even if a test failed.
        $outcome=& (Join-Path $PSScriptRoot 'Get-AutomationOutcome.ps1') -ReportFile (Join-Path $report 'index.json') -NotBeforeUtc $testStartedUtc -RequiredFilters $requiredFilters
        $step.outcome=$outcome
        if(!$outcome.Passed){throw "Automation report rejected: $($outcome.Unsuccessful) unsuccessful, $($outcome.Incomplete) incomplete; missing filters: $($outcome.UnmatchedFilters -join ', '). $($outcome.FailedPaths -join ', ')"}
    }
    if(('Cook' -in $Steps) -or ('Package' -in $Steps)){
        $uat=@('BuildCookRun',"-project=$project",'-nop4','-platform=Win64','-clientconfig=Development','-cook','-unattended','-utf8output')
        if('Package' -in $Steps){$uat+=@('-build','-stage','-pak','-archive',('-archivedirectory='+(Join-Path $OutputDirectory 'Package')))}
        & "$EngineRoot\Engine\Build\BatchFiles\RunUAT.bat" @uat
        $summary.steps+=@{name='CookOrPackage';exitCode=$LASTEXITCODE}
        if($LASTEXITCODE -ne 0){throw "Cook/package failed: $LASTEXITCODE"}
    }
    $summary.result='PASS'
}catch{$summary.result='FAIL';$summary.error=$_.Exception.Message;throw}
finally{$summary.finishedAt=(Get-Date -Format o);$summary|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $OutputDirectory 'checks.json') -Encoding utf8}
