[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$destination = [IO.Path]::GetFullPath($OutputDirectory)
$work = Join-Path $root ('Saved/UE59/Publisher-' + [Guid]::NewGuid().ToString('N'))
if (Test-Path -LiteralPath (Join-Path $destination '内容发布台.exe')) { throw 'Publisher already exists. Use a new destination.' }
$null = New-Item -ItemType Directory -Path $work
$pin = Join-Path $root 'Plugins/EGLivePatch/Resources/Preview'
$demo = Join-Path $PSScriptRoot 'Starfall'
$courtyard = Join-Path $root 'Docs/Showcase/01-courtyard.png'
& $Python -B (Join-Path $PSScriptRoot 'test_livepatch.py')
if ($LASTEXITCODE) { throw 'Publisher validation failed' }
# Only public trust anchors and signed demo content. No issuer workspace or private key.
$assets = @('--add-data', "$pin/manifest.pub;Preview", '--add-data', "$pin/base.json;Preview",
    '--add-data', "$demo/Starfall.png;Starfall", '--add-data', "$demo/offers.jsonl;Starfall", '--add-data', "$courtyard;.")
& $Python -B -m PyInstaller --onefile --windowed --noupx --name '内容发布台' --distpath $destination --specpath $work --workpath $work @assets (Join-Path $PSScriptRoot 'publisher.py')
if ($LASTEXITCODE) { throw 'PyInstaller failed' }
Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $destination '内容发布台.exe')
