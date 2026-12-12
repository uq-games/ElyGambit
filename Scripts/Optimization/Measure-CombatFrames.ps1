[CmdletBinding(DefaultParameterSetName='Duration')]
param(
    [Parameter(Mandatory, Position=0)]
    [string[]] $Directory,
    [Parameter(ParameterSetName='Duration')]
    [ValidateRange(1,600)]
    [int] $FirstSeconds,
    [Parameter(Mandatory, ParameterSetName='Combat')]
    [switch] $FirstCombat
)

# Include every frame in the selected interval, including stalls. Never infer
# throughput by averaging reciprocal frame times.
$ErrorActionPreference = 'Stop'
foreach ($folder in $Directory) {
    $file = Join-Path $folder 'frames.csv'
    $rows = @(Import-Csv -LiteralPath $file)
    if (!$rows.Count) { throw "No frames in $file" }
    $endFrame = $rows.Count
    if ($FirstCombat) {
        $phases = @(Select-String -LiteralPath (Join-Path $folder 'run.log') -Pattern 'EGProfileNormalHealth frame=(\d+) stage=(\d+) phase=EEGMatchPhase::(\w+)')
        if ($phases.Count -lt 2 -or $phases[0].Matches[0].Value -ne 'EGProfileNormalHealth frame=0 stage=1 phase=EEGMatchPhase::Combat' -or
            $phases[1].Matches[0].Groups[2].Value -ne '1' -or $phases[1].Matches[0].Groups[3].Value -ne 'Settlement') {
            throw "Expected a complete first combat with -EGProfileNormalHealth in $folder"
        }
        $endFrame = [int]$phases[1].Matches[0].Groups[1].Value
        if ($endFrame -le 0 -or $endFrame -ge $rows.Count) { throw "Invalid settlement frame in $folder" }
    }
    $times = [double[]]::new($rows.Count)
    $total = 0.0
    $over50 = 0
    $over100 = 0
    $over60Budget = 0
    $over20 = 0
    $over30Budget = 0
    $units = [System.Collections.Generic.HashSet[int]]::new()
    $count = 0
    for ($i = 0; $i -lt $rows.Count; ++$i) {
        $row = $rows[$i]
        if ($row.frame -ne [string]$i -or $row.combat_units -notmatch '^\d+$') {
            throw "Missing or malformed frame $i in $file"
        }
        $ms = [double]::Parse($row.frame_ms, [Globalization.CultureInfo]::InvariantCulture)
        if ($ms -le 0 -or [double]::IsNaN($ms) -or [double]::IsInfinity($ms)) {
            throw "Invalid frame duration at frame $i in $file"
        }
        if ($i -ge $endFrame -or ($FirstSeconds -and $total -ge 1000 * $FirstSeconds)) { continue }
        $times[$count++] = $ms
        $total += $ms
        if ($ms -gt 1000.0 / 60) { ++$over60Budget }
        if ($ms -gt 20) { ++$over20 }
        if ($ms -gt 1000.0 / 30) { ++$over30Budget }
        if ($ms -gt 50) { ++$over50 }
        if ($ms -gt 100) { ++$over100 }
        [void]$units.Add([int]$row.combat_units)
    }
    if ($FirstSeconds -and $total -lt 1000 * $FirstSeconds) {
        throw "Less than $FirstSeconds seconds recorded in $file"
    }
    [array]::Sort($times, 0, $count)
    [pscustomobject]@{
        Directory = $folder
        Frames = $count
        CombatUnits = ($units | Sort-Object) -join ','
        Seconds = [math]::Round($total / 1000, 3)
        AverageFPS = [math]::Round(1000 * $count / $total, 2)
        MedianMs = [math]::Round(($times[[math]::Floor(($count-1)/2)] + $times[[math]::Floor($count/2)]) / 2, 2)
        P95Ms = [math]::Round($times[[math]::Ceiling(.95 * $count)-1], 2)
        P99Ms = [math]::Round($times[[math]::Ceiling(.99 * $count)-1], 2)
        MaxMs = [math]::Round($times[$count-1], 2)
        Over60FpsBudget = $over60Budget
        Over20Ms = $over20
        Over30FpsBudget = $over30Budget
        Over50Ms = $over50
        Over100Ms = $over100
    }
}
