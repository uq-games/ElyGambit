# Launch the archived bootstrapper as a player would. No synthetic input, no change to normal player settings.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$PlayerRoot,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [ValidateSet('Campaign','Display','ResumeDisplay')][string]$Scenario = 'Campaign',
    [string]$ReuseProfile
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PlayerRoot = (Resolve-Path -LiteralPath $PlayerRoot).Path
$launcher = Join-Path $PlayerRoot 'ElyGambit.exe'
$game = Join-Path $PlayerRoot 'ElyGambit\Binaries\Win64\ElyGambit-Win64-Shipping.exe'
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
if ((Test-Path -LiteralPath $OutputDirectory) -or !$OutputDirectory.Trim()) { throw 'Use a fresh recording folder.' }
foreach ($file in @($launcher, $game)) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Not a packaged player: $file" }
}
if (@(Get-Process -Name 'ElyGambit','ElyGambit-Win64-Shipping','UnrealEditor','UnrealEditor-Cmd' -ErrorAction SilentlyContinue).Count) {
    throw 'Use a standalone session without another game or editor.'
}
if ($Scenario -eq 'ResumeDisplay') {
    if (!$ReuseProfile -or !(Test-Path -LiteralPath $ReuseProfile -PathType Container)) { throw 'Specify the previous display profile.' }
    $dir = (Resolve-Path -LiteralPath $ReuseProfile).Path
    $old = Get-Content -LiteralPath (Join-Path (Split-Path $dir -Parent) 'launch.json') -Encoding utf8 -Raw | ConvertFrom-Json
    if ($old.scenario -ne 'Display' -or !$old.fresh -or $old.userDir -ne $dir -or $old.gameExitCode -ne 0) {
        throw 'Resume only a successful isolated display profile.'
    }
} else {
    if ($ReuseProfile) { throw 'Campaign and Display use a new profile.' }
    $dir = Join-Path $OutputDirectory 'Profile'
}
$null = New-Item -ItemType Directory -Path $OutputDirectory
if ($Scenario -ne 'ResumeDisplay') { $null = New-Item -ItemType Directory -Path $dir }
$fresh = @(Get-ChildItem -LiteralPath $dir -Force).Count -eq 0
$flags = @('-EGMeasure', ('-UserDir="' + $dir.Replace('\','/') + '"'))
if ($Scenario -eq 'Campaign') { $flags += @('-windowed','-ResX=1920','-ResY=1080','-ForceRes','-d3d12') }
$receipt = [ordered]@{
    version=1; scenario=$Scenario; userDir=$dir; fresh=$fresh; launcher=$launcher; game=$game; arguments=$flags
    requestUtcTicks=0; launcherPid=$null; launcherStartUtcTicks=$null; gamePid=$null; gameStartUtcTicks=$null
    launcherExitCode=$null; gameExitCode=$null; gameEndUtcTicks=$null
}
function Write-LaunchReceipt {
    [IO.File]::WriteAllText((Join-Path $OutputDirectory 'launch.json'), ($receipt | ConvertTo-Json -Depth 5),
                            [Text.UTF8Encoding]::new($false))
}

# The visible application is the game being evaluated. Run-time user interaction is manual.
$receipt.requestUtcTicks = [datetime]::UtcNow.Ticks
$bootstrapper = Start-Process -FilePath $launcher -ArgumentList $flags -WorkingDirectory $PlayerRoot -PassThru
$receipt.launcherPid = $bootstrapper.Id
$receipt.launcherStartUtcTicks = $bootstrapper.StartTime.ToUniversalTime().Ticks
Write-LaunchReceipt
$instance = $null
$until = [datetime]::UtcNow.AddMinutes(2)
do {
    $matchesGame = @(Get-Process -Name 'ElyGambit-Win64-Shipping' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -eq $game -and $_.StartTime.ToUniversalTime().Ticks -ge $receipt.requestUtcTicks })
    if ($matchesGame.Count -eq 1) {
        $instance = $matchesGame[0]
        break
    }
    Start-Sleep -Milliseconds 250
} while ([datetime]::UtcNow -lt $until)
if (!$instance) { throw 'No unique Shipping process. Inspect the launcher and any visible message.' }
# Open a process handle before the player exits so that Windows still provides the exit status.
$null = $instance.Handle
$receipt.gamePid = $instance.Id
$receipt.gameStartUtcTicks = $instance.StartTime.ToUniversalTime().Ticks
Write-LaunchReceipt
Write-Host "Shipping started. Launcher $($bootstrapper.Id), game $($instance.Id). Record $OutputDirectory"
$instance.WaitForExit()
$receipt.gameExitCode = $instance.ExitCode
$receipt.gameEndUtcTicks = $instance.ExitTime.ToUniversalTime().Ticks
Write-LaunchReceipt
$bootstrapper.WaitForExit()
$receipt.launcherExitCode = $bootstrapper.ExitCode
$receipt.launcherSha256 = (Get-FileHash -LiteralPath $launcher -Algorithm SHA256).Hash.ToLowerInvariant()
$receipt.gameSha256 = (Get-FileHash -LiteralPath $game -Algorithm SHA256).Hash.ToLowerInvariant()
Write-LaunchReceipt
if ($instance.ExitCode -ne 0 -or $bootstrapper.ExitCode -ne 0) { throw 'The player did not exit normally.' }
if ($Scenario -eq 'Campaign') {
    & python (Join-Path $PSScriptRoot 'measure_player.py') $OutputDirectory
    if ($LASTEXITCODE) { throw 'Standalone evidence checks failed.' }
}
