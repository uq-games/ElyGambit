[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Destination,
    [string]$Python='python'
)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath($Destination)
$player=Join-Path $root 'Player'
$publisher=Join-Path $root 'Publisher'
$work=Join-Path $root 'Build'
$publicServer=Join-Path $root 'PublicServer'
if(Test-Path $publicServer){throw 'Use a fresh PublicServer output directory.'}
if (Test-Path "$player\editions") {throw 'Use a clean player destination without legacy editions.'}
New-Item -ItemType Directory -Force -Path $player,$publisher,$work|Out-Null
$env:PYTHONPATH=Split-Path -Parent $PSScriptRoot
Copy-Item -Recurse -Force -LiteralPath "$PSScriptRoot\editions" -Destination $publisher
Push-Location $PSScriptRoot
try {
    & $Python -c "from release_server import initialize, publish; from pathlib import Path; import sys; root=Path(sys.argv[1]); initialize(root); publish(root,1)" $publisher
    if($LASTEXITCODE){throw 'Key setup failed'}
    $options=@('--onefile','--windowed','--noconfirm','--specpath',$work,'--workpath',$work,'--paths',$env:PYTHONPATH,'--icon',"$PSScriptRoot\flower.ico")
    & $Python -m PyInstaller @options --name '往世之弈' --distpath $player --add-data "$publisher\public.bin;." --add-data "$PSScriptRoot\editions\1.json;editions" "$PSScriptRoot\editions.py"
    if($LASTEXITCODE){throw 'Player build failed'}
    & $Python -m PyInstaller @options --name '内容发布台' --distpath $publisher "$PSScriptRoot\release_server.py"
    if($LASTEXITCODE){throw 'Publisher build failed'}
    & $Python -c "from release_server import export_public; from pathlib import Path; import sys; export_public(Path(sys.argv[1]),Path(sys.argv[2]))" $publisher $publicServer
    if($LASTEXITCODE){throw 'Public server export failed'}
    Copy-Item -LiteralPath "$publisher\内容发布台.exe" -Destination $publicServer
    Copy-Item "$PSScriptRoot\Play.txt" "$player\游玩说明.txt" -Force
} finally {
    Pop-Location
}
