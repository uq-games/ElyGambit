[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$CsvPath,
      [Parameter(Mandatory=$true)][string]$OutputPath)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $OutputPath){throw 'Choose a new summary path.'}
$rows=@(Import-Csv -LiteralPath $CsvPath)
if(!$rows.Count){throw 'No captured frames.'}
if('msBetweenPresents' -notin $rows[0].PSObject.Properties.Name){throw 'Expected PresentMon 1.x CSV schema.'}
$streams=@($rows | Group-Object ProcessID,SwapChainAddress | ForEach-Object {
    $samples=@($_.Group | Where-Object { [double]$_.msBetweenPresents -gt 0 } | ForEach-Object { [double]$_.msBetweenPresents } | Sort-Object)
    if($samples.Count){
        $mean=($samples | Measure-Object -Average).Average
        [pscustomobject]@{
            processId=$_.Group[0].ProcessID;application=$_.Group[0].Application
            swapChain=$_.Group[0].SwapChainAddress;samples=$samples.Count
            meanMs=[math]::Round($mean,3);meanFps=[math]::Round(1000/$mean,2)
            p95Ms=[math]::Round($samples[[math]::Ceiling($samples.Count*.95)-1],3)
            maxMs=[math]::Round($samples[-1],3)
            dropped=@($_.Group | Where-Object Dropped -eq '1').Count
        }
    }
})
$summary=[ordered]@{source=[IO.Path]::GetFullPath($CsvPath);scope='Per swap-chain presentation intervals, including stalls and dropped frames; not isolated GPU duration. Excludes nonpositive initial intervals.';streams=$streams}
$summary | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $OutputPath -Encoding utf8
$streams | Format-Table
