[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ReportFile,
    [datetime]$NotBeforeUtc=[datetime]::MinValue,
    [string[]]$RequiredFilters=@()
)

$ErrorActionPreference = 'Stop'
if (!(Test-Path -LiteralPath $ReportFile -PathType Leaf)) {
    throw "Automation report is missing: $ReportFile"
}
if ((Get-Item -LiteralPath $ReportFile).LastWriteTimeUtc -lt $NotBeforeUtc.ToUniversalTime()) {
    throw "Automation report predates this invocation: $ReportFile"
}
$report = Get-Content -LiteralPath $ReportFile -Raw | ConvertFrom-Json
$tests = @($report.tests)
if ($tests.Count -eq 0 -or $null -eq $tests[0]) {
    throw 'Automation ran no reported tests; a process exit code cannot establish success.'
}
$unsuccessful = @($tests | Where-Object { $_.state -ne 'Success' -or [string]::IsNullOrWhiteSpace($_.fullTestPath) })
$incomplete = [int]$report.notRun + [int]$report.inProcess
$unmatched=@()
foreach($selector in $RequiredFilters){
    $pattern=$selector.Trim()
    if(!$pattern){continue}
    if($pattern.StartsWith('Group:',[StringComparison]::OrdinalIgnoreCase)){
        throw 'Group selectors require an explicit expanded expectation list.'
    }
    $fromStart=$false; $fromEnd=$false
    if($pattern.StartsWith('StartsWith:',[StringComparison]::OrdinalIgnoreCase)){
        $pattern=$pattern.Substring(11).TrimStart().TrimEnd('.')+'.'
        $fromStart=$true
    }else{
        if($pattern.StartsWith('^')){$fromStart=$true;$pattern=$pattern.Substring(1)}
        if($pattern.EndsWith('$')){$fromEnd=$true;$pattern=$pattern.Substring(0,$pattern.Length-1)}
    }
    $matches=@($tests | Where-Object {
        $name=[string]$_.fullTestPath
        if($fromStart -and $fromEnd){$name.Equals($pattern,[StringComparison]::OrdinalIgnoreCase)}
        elseif($fromStart){$name.StartsWith($pattern,[StringComparison]::OrdinalIgnoreCase)}
        elseif($fromEnd){$name.EndsWith($pattern,[StringComparison]::OrdinalIgnoreCase)}
        else{$name.IndexOf($pattern,[StringComparison]::OrdinalIgnoreCase) -ge 0}
    })
    if($matches.Count -eq 0){$unmatched+=$selector}
}
[pscustomobject]@{
    Passed = ($unsuccessful.Count -eq 0 -and [int]$report.failed -eq 0 -and $incomplete -eq 0 -and $unmatched.Count -eq 0)
    Total = $tests.Count
    Successful = @($tests | Where-Object state -eq 'Success').Count
    Unsuccessful = $unsuccessful.Count
    Incomplete = $incomplete
    FailedPaths = @($unsuccessful | ForEach-Object { $_.fullTestPath })
    UnmatchedFilters = $unmatched
    ReportFile = [IO.Path]::GetFullPath($ReportFile)
}
