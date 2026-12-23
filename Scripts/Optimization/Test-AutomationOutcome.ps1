[CmdletBinding()]
param([Parameter(Mandatory)][string]$OutputDirectory)
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$reader=Join-Path $PSScriptRoot 'Get-AutomationOutcome.ps1'
$cases=@(
    @{Name='success';State='Success';Failed=0;Pending=0;Expected=$true},
    @{Name='failed-test-zero-process-exit';State='Fail';Failed=1;Pending=0;Expected=$false},
    @{Name='incomplete-test';State='InProcess';Failed=0;Pending=1;Expected=$false},
    @{Name='aggregate-failure';State='Success';Failed=1;Pending=0;Expected=$false}
)
foreach($case in $cases){
    $path=Join-Path $OutputDirectory ($case.Name+'.json')
    @{failed=$case.Failed;notRun=0;inProcess=$case.Pending;tests=@(@{fullTestPath='Fixture.Example';state=$case.State})} |
        ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $path -Encoding utf8
    $outcome=& $reader -ReportFile $path
    if($outcome.Passed -ne $case.Expected){throw "Incorrect report verdict: $($case.Name)"}
}
$empty=Join-Path $OutputDirectory 'empty.json'
@{failed=0;tests=@()} | ConvertTo-Json | Set-Content -LiteralPath $empty -Encoding utf8
foreach($path in @($empty,(Join-Path $OutputDirectory 'missing.json'))){
    $rejected=$false
    try { & $reader -ReportFile $path | Out-Null } catch { $rejected=$true }
    if(!$rejected){throw "Invalid report accepted: $path"}
}
$stale=Join-Path $OutputDirectory 'success.json'
$freshnessBoundary=[datetime]::UtcNow
(Get-Item -LiteralPath $stale).LastWriteTimeUtc=$freshnessBoundary.AddHours(-1)
$rejected=$false
try { & $reader -ReportFile $stale -NotBeforeUtc $freshnessBoundary | Out-Null } catch { $rejected=$true }
if(!$rejected){throw 'Stale successful report accepted for a new run'}
$outcome=& $reader -ReportFile $stale -RequiredFilters @('^Fixture.Example$')
if(!$outcome.Passed){throw 'Exact selector failed to match its test'}
$outcome=& $reader -ReportFile $stale -RequiredFilters @('StartsWith:Fixture')
if(!$outcome.Passed){throw 'UE StartsWith selector failed to match its test'}
$outcome=& $reader -ReportFile $stale -RequiredFilters @('Fixture.Example','Fixture.Missing')
if($outcome.Passed -or $outcome.UnmatchedFilters.Count -ne 1){throw 'Partially matched test selection was accepted'}
[pscustomobject]@{Result='PASS';Cases=10;Scope='Automation verdict, freshness and every-selector coverage'}
