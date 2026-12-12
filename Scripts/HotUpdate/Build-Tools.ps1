[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$OutputRoot,
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath($OutputRoot)
$publisher = Join-Path $root 'publisher'
$key = Join-Path $publisher 'public.bin'
if (!(Test-Path -LiteralPath $key -PathType Leaf)) { throw 'Run publish.py <publisher> init first.' }
foreach ($tool in 'ElyLauncher','ElyPublisher') {
    $destination = if ($tool -eq 'ElyLauncher') { Join-Path $root 'Player' } else { $publisher }
    $options = @('--onefile','--windowed','--clean','--noconfirm','--name',$tool,
        '--specpath',"$root\build",'--workpath',"$root\build",'--distpath',$destination)
    if ($tool -eq 'ElyLauncher') {
        $options += @('--add-data',"$key;.","$PSScriptRoot\launcher.py")
    } else {
        $options += "$PSScriptRoot\console.py"
    }
    & $Python -m PyInstaller @options
    if ($LASTEXITCODE -ne 0) { throw "Cannot freeze $tool" }
}
