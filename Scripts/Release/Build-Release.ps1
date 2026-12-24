[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][ValidateSet('Build','Finalize')][string]$Action,
    [string]$OutputRoot = 'H:\UE5\ElyGambitReleases\1.0.0-ue59-final',
    [string]$Version = '1.0.0-ue59-final',
    [string]$EngineRoot = 'G:\Program Files\Epic Games\UE_5.9',
    [string]$ReuseCookedDirectory = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($Version -notmatch '^[A-Za-z0-9][A-Za-z0-9._-]*$') { throw 'Version may contain only letters, digits, dot, underscore and hyphen.' }
$projectRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$projectFile = Join-Path $projectRoot 'ElyGambit.uproject'
$OutputRoot = [IO.Path]::GetFullPath($OutputRoot)
$buildRecord = Join-Path $OutputRoot 'build-record.json'
$engineInfo = Get-Content -LiteralPath (Join-Path $EngineRoot 'Engine/Build/Build.version') -Raw | ConvertFrom-Json
$association = (Get-Content -LiteralPath $projectFile -Raw | ConvertFrom-Json).EngineAssociation
if ($engineInfo.MajorVersion -ne 5 -or $engineInfo.MinorVersion -ne 9 -or $association -ne '5.9') {
    throw 'ElyGambit requires its UE 5.9 engine and project association.'
}
$runtimeManifest = Join-Path $PSScriptRoot 'RequiredRuntimeAssets.json'
$releaseProof = Join-Path $PSScriptRoot 'check_release.py'
$sourceProof = Join-Path $PSScriptRoot 'runtime_assets.py'
$patchTool = Join-Path $projectRoot 'Scripts/LivePatch/livepatch.py'
$versionConfig = Join-Path $projectRoot 'Config/DefaultGame.ini'
$licenseSSL = Join-Path $EngineRoot 'Engine/Source/ThirdParty/Licenses/OpenSSL_License.txt'
$sourcePins = [ordered]@{}
foreach ($path in @($projectFile, $versionConfig, $runtimeManifest,
        (Join-Path $projectRoot 'Plugins/EGLivePatch/Resources/Ed25519/base.json'),
        (Join-Path $projectRoot 'Plugins/EGLivePatch/Resources/Ed25519/manifest.pub'))) {
    $sourcePins[[IO.Path]::GetFileName($path)] = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
}

foreach ($inputName in 'base.json','manifest.pub') {
    $sourcePins["Preview/$inputName"] = (Get-FileHash -LiteralPath (Join-Path $projectRoot "Plugins/EGLivePatch/Resources/Preview/$inputName") -Algorithm SHA256).Hash
}
function Test-ReleaseSources {
    & python $sourceProof
    if ($LASTEXITCODE -ne 0) { throw 'The IoStore manifest differs from source assets.' }
    & python $patchTool verify
    if ($LASTEXITCODE -ne 0) { throw 'Invalid signed LivePatch 1.0 baseline.' }
    $preview = Join-Path $projectRoot 'Plugins/EGLivePatch/Resources/Preview'
    & python $patchTool verify --manifest "$preview/base.json" --public "$preview/manifest.pub"
    if ($LASTEXITCODE -ne 0) { throw 'Invalid signed preview baseline.' }
}

function Write-Utf8File([string]$Path, [string]$Value) {
    [IO.File]::WriteAllText($Path, $Value, [Text.UTF8Encoding]::new($false))
}

if ($Action -eq 'Build') {
    if (Test-Path -LiteralPath $OutputRoot) { throw "Output already exists; choose a new directory: $OutputRoot" }
    $uat = Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat'
    if (!(Test-Path -LiteralPath $projectFile -PathType Leaf) -or !(Test-Path -LiteralPath $uat -PathType Leaf)) { throw 'Project or Unreal Automation Tool was not found.' }
    $versionLines = @(Get-Content -LiteralPath (Join-Path $projectRoot 'Config\DefaultGame.ini') | Where-Object { $_ -match '^\s*ProjectVersion\s*=' })
    if ($versionLines.Count -ne 1 -or $versionLines[0] -notmatch '^\s*ProjectVersion\s*=\s*(\S+)\s*$' -or $Matches[1] -ne $Version) { throw 'ProjectVersion in Config/DefaultGame.ini must match the requested version.' }
    Test-ReleaseSources
    if (!(Test-Path -LiteralPath $licenseSSL -PathType Leaf)) { throw 'UE OpenSSL license is missing.' }
    $pluginLicense = Join-Path $projectRoot 'Plugins\KawaiiPhysics\LICENSE'
    if (!(Test-Path -LiteralPath $pluginLicense -PathType Leaf)) { throw 'KawaiiPhysics license is missing.' }
    $normalizedProjectFile = $projectFile.Replace('/','\')
    $busy = @(Get-CimInstance Win32_Process | Where-Object {
        $_.Name -match '^(UnrealEditor.*|UnrealBuildTool.*|AutomationTool.*|dotnet.*|cmd.*)$' -and
        $_.CommandLine -and $_.CommandLine.Replace('/','\').IndexOf($normalizedProjectFile, [StringComparison]::OrdinalIgnoreCase) -ge 0
    })
    if ($busy.Count -gt 0) { throw 'The project editor or a matching build is running. Finish that session before starting.' }
    if ($ReuseCookedDirectory) {
        $ReuseCookedDirectory = [IO.Path]::GetFullPath($ReuseCookedDirectory)
        foreach ($requiredCook in @('ue.projectstore','ElyGambit\Metadata\DevelopmentAssetRegistry.bin')) {
            if (!(Test-Path -LiteralPath (Join-Path $ReuseCookedDirectory $requiredCook) -PathType Leaf)) { throw "Incomplete reusable cook: $requiredCook" }
        }
    }
    New-Item -ItemType Directory -Path $OutputRoot | Out-Null
    $cookDirectory = Join-Path $OutputRoot 'Cooked\Windows'
    $cookArgument = '-cook'
    if ($ReuseCookedDirectory) {
        New-Item -ItemType Directory -Path $cookDirectory | Out-Null
        Get-ChildItem -LiteralPath $ReuseCookedDirectory -Force | Copy-Item -Destination $cookDirectory -Recurse
        $cookArgument = '-skipcook'
    }
    Copy-Item -LiteralPath $pluginLicense -Destination (Join-Path $OutputRoot 'KawaiiPhysics.LICENSE')
    Copy-Item -LiteralPath $licenseSSL -Destination (Join-Path $OutputRoot 'OpenSSL.LICENSE')
    $argsUat = @('BuildCookRun', "-project=$projectFile", '-nop4', '-platform=Win64', '-clientconfig=Shipping',
        '-build', $cookArgument, '-stage', '-pak', '-iostore', '-compressed', '-package', '-archive',
        '-prereqs', '-unattended', '-utf8output', '-nocompileeditor', '-NoLiveCoding',
        '-AdditionalCookerOptions=-NoEOS -DisablePlugins=Fab -NoLiveCoding -culture=en',
        "-CookOutputDir=$cookDirectory", "-stagingdirectory=$OutputRoot\Stage", "-archivedirectory=$OutputRoot\Archive")
    $started = [DateTimeOffset]::UtcNow.ToString('o')
    Write-Utf8File (Join-Path $OutputRoot 'uat-arguments.json') ($argsUat | ConvertTo-Json)
    $exitCode = -1
    try {
        & $uat @argsUat *> (Join-Path $OutputRoot 'BuildCookRun.log')
        $exitCode = $LASTEXITCODE
    } finally {
        $record = [ordered]@{ project='ElyGambit'; version=$Version; channel='release-candidate'; platform='Win64'; configuration='Shipping'; startedUtc=$started; finishedUtc=[DateTimeOffset]::UtcNow.ToString('o'); uatExitCode=$exitCode }
        $record['engine'] = "5.9.$($engineInfo.PatchVersion)"
        $record['changelist'] = $engineInfo.Changelist
        $record['sourcePins'] = $sourcePins
        $record['reusedCookedDirectory'] = $ReuseCookedDirectory
        Write-Utf8File $buildRecord ($record | ConvertTo-Json -Depth 4)
    }
    if ($exitCode -ne 0) { throw "BuildCookRun failed ($exitCode). See $OutputRoot\BuildCookRun.log; preserve this output and retry in a new directory." }
    if (!$ReuseCookedDirectory) {
        & python $releaseProof --log (Join-Path $OutputRoot 'BuildCookRun.log') --report (Join-Path $OutputRoot 'cook-check.json')
        if ($LASTEXITCODE -ne 0) { throw 'The full UAT milestone or Cook diagnostic check failed.' }
    }
    Write-Host "Build complete: $OutputRoot\Archive. Test that archived game before Finalize."
    return
}

if (!(Test-Path -LiteralPath $buildRecord -PathType Leaf)) { throw 'Build record missing. Finalize only an output created by the Build action.' }
$record = Get-Content -LiteralPath $buildRecord -Raw | ConvertFrom-Json
if ($record.uatExitCode -ne 0 -or $record.version -ne $Version -or $record.platform -ne 'Win64' -or $record.configuration -ne 'Shipping') { throw 'The build did not succeed or the requested version does not match the build record.' }
if ($record.reusedCookedDirectory) { throw 'Finalize requires a complete fresh Cook. Reused Cook outputs are diagnostic only.' }
if ($record.changelist -ne $engineInfo.Changelist) { throw 'Selected engine differs from the build.' }
foreach ($key in $sourcePins.Keys) {
    if ($record.sourcePins.$key -ne $sourcePins[$key]) { throw "Release inputs changed after Cook: $key" }
}
Test-ReleaseSources
& python $releaseProof --log (Join-Path $OutputRoot 'BuildCookRun.log')
if ($LASTEXITCODE -ne 0) { throw 'Not a successful full Cook.' }
$archive = Join-Path $OutputRoot 'Archive'
if (!(Test-Path -LiteralPath $archive -PathType Container)) { throw 'Build archive not found.' }
$launchers = @(Get-ChildItem -LiteralPath $archive -Filter 'ElyGambit.exe' -File -Recurse)
if ($launchers.Count -ne 1) { throw "Expected one archived ElyGambit.exe, found $($launchers.Count)." }
$playerRoot = $launchers[0].Directory.FullName
& python $releaseProof --player $playerRoot
if ($LASTEXITCODE -ne 0) { throw 'Staged release files differ from the expected sources.' }
$containers = @(Get-ChildItem -LiteralPath (Join-Path $playerRoot 'ElyGambit\Content\Paks') -Filter 'ElyGambit-*.utoc' -File)
if ($containers.Count -ne 1) { throw 'Expected one project IoStore container.' }
$assetReport = Join-Path $OutputRoot ('asset-check-' + [Guid]::NewGuid().ToString('N') + '.json')
& (Join-Path $PSScriptRoot 'Test-ReleaseAssets.ps1') -ContainerPath $containers[0].FullName -ReportPath $assetReport -VerifyPatch -VerifyPackages -UnrealPakPath (Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealPak.exe')
if (!(Get-Content -LiteralPath $assetReport -Raw | ConvertFrom-Json).passed) { throw 'Runtime asset check failed.' }
foreach ($document in @('运行说明.txt','版本说明.txt')) {
    if (!(Test-Path -LiteralPath (Join-Path $playerRoot $document) -PathType Leaf) -or
        (Get-Item -LiteralPath (Join-Path $playerRoot $document)).Length -eq 0) { throw "Player document missing: $document" }
}
foreach ($required in @('Engine\Extras\Redist\en-us\vc_redist.x64.exe', 'ElyGambit\Content\ThirdPartyNotices\Fonts\FontSources.md', 'ElyGambit\Content\ThirdPartyNotices\Fonts\OFL-BarlowCondensed.txt', 'ElyGambit\Content\ThirdPartyNotices\Fonts\OFL-Cinzel.txt', 'ElyGambit\Content\ThirdPartyNotices\Fonts\OFL-LXGWWenKai.txt', 'ElyGambit\Content\ThirdPartyNotices\Fonts\OFL-NotoSansSC.txt', 'ElyGambit\Content\ThirdPartyNotices\Fonts\OFL-NotoSerifCJK.txt', 'ElyGambit\Content\ThirdPartyNotices\BossWall\Attribution.txt', 'ElyGambit\Content\ThirdPartyNotices\BossWall\HologramGlitchFree-LICENSE.txt', 'ElyGambit\Content\ThirdPartyNotices\Endings20261110\README.txt', 'ElyGambit\Content\Movies\Elysia\C2_Entry_Original20261107.mp4', 'ElyGambit\Content\Movies\Elysia\Ending20261110\CG_Flower.mp4', 'ElyGambit\Content\Movies\Elysia\Ending20261110\CG_RealmNight.mp4')) {
    if (!(Test-Path -LiteralPath (Join-Path $playerRoot $required) -PathType Leaf)) { throw "Required staged prerequisite, notice or movie is missing: $required" }
}
$pluginLicense = Join-Path $OutputRoot 'KawaiiPhysics.LICENSE'
if (!(Test-Path -LiteralPath $pluginLicense -PathType Leaf)) { throw 'The build-time KawaiiPhysics license copy is missing.' }
$zipPath = Join-Path $OutputRoot "ElyGambit-$Version-Win64.zip"
$manifestPath = Join-Path $OutputRoot "ElyGambit-$Version-SHA256SUMS.txt"
$metadataPath = Join-Path $OutputRoot "ElyGambit-$Version-metadata.json"
$zipHashPath = "$zipPath.sha256"
foreach ($path in @($zipPath,$manifestPath,$metadataPath,$zipHashPath,"$zipPath.partial")) {
    if (Test-Path -LiteralPath $path) { throw "Final output already exists: $path. Preserve it and use a new build directory." }
}
$files = @(Get-ChildItem -LiteralPath $playerRoot -File -Recurse | Where-Object {
    $_.Extension -notin @('.pdb','.log','.dmp','.map','.exp','.lib','.udebugsymbols','.key','.pem','.pfx') -and
        $_.FullName.Substring($playerRoot.Length) -notmatch '[\\/](?:Saved|Intermediate|\.git)[\\/]'
} | Sort-Object FullName)
if ($files.Count -eq 0) { throw 'Archived game is empty.' }
$metadata = [ordered]@{ project='ElyGambit'; version=$Version; channel='release-candidate'; platform='Win64'; configuration='Shipping'; engine=$record.engine; changelist=$record.changelist; builtUtc=$record.finishedUtc; packagedUtc=[DateTimeOffset]::UtcNow.ToString('o'); verification='Not asserted by packaging script; see separate acceptance evidence.' }
$metadataJson = ($metadata | ConvertTo-Json) + "`n"
$rootPrefix = $playerRoot.TrimEnd('\','/') + [IO.Path]::DirectorySeparatorChar
$entries = foreach ($file in $files) {
    $relative = $file.FullName.Substring($rootPrefix.Length).Replace('\','/')
    if ($relative -in @('RELEASE-METADATA.json','SHA256SUMS.txt')) { throw "Reserved archive name already exists: $relative" }
    [pscustomobject]@{ Name=$relative; Path=$file.FullName; Hash=(Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant() }
}
$pluginEntry = 'ThirdPartyNotices/KawaiiPhysics/LICENSE'
if (@($entries | Where-Object Name -eq $pluginEntry).Count -ne 0) { throw "Reserved archive name already exists: $pluginEntry" }
$entries = @($entries) + [pscustomobject]@{ Name=$pluginEntry; Path=$pluginLicense; Hash=(Get-FileHash -LiteralPath $pluginLicense -Algorithm SHA256).Hash.ToLowerInvariant() }
$sslEntry = 'ThirdPartyNotices/OpenSSL/LICENSE'
$sslFile = Join-Path $OutputRoot 'OpenSSL.LICENSE'
if (@($entries | Where-Object Name -eq $sslEntry).Count -ne 0) { throw "Reserved archive name already exists: $sslEntry" }
$entries += [pscustomobject]@{ Name=$sslEntry; Path=$sslFile; Hash=(Get-FileHash -LiteralPath $sslFile -Algorithm SHA256).Hash.ToLowerInvariant() }
$metadataBytes = [Text.UTF8Encoding]::new($false).GetBytes($metadataJson)
$sha = [Security.Cryptography.SHA256]::Create()
try { $metadataHash = ([BitConverter]::ToString($sha.ComputeHash($metadataBytes))).Replace('-','').ToLowerInvariant() } finally { $sha.Dispose() }
$manifest = (($entries | ForEach-Object { "$($_.Hash)  $($_.Name)" }) + "$metadataHash  RELEASE-METADATA.json") -join "`n"
$manifest += "`n"
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$partial = "$zipPath.partial"
$stream = [IO.File]::Open($partial, [IO.FileMode]::CreateNew, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
try {
    $zip = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create, $true)
    try {
        foreach ($item in $entries) {
            $compression = if ([IO.Path]::GetExtension($item.Name) -in @('.pak','.ucas','.utoc','.mp4','.zip')) { [IO.Compression.CompressionLevel]::NoCompression } else { [IO.Compression.CompressionLevel]::Optimal }
            $entry = $zip.CreateEntry($item.Name, $compression)
            $input = [IO.File]::Open($item.Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
            try { $output = $entry.Open(); try { $input.CopyTo($output) } finally { $output.Dispose() } } finally { $input.Dispose() }
        }
        foreach ($item in @(@('RELEASE-METADATA.json',$metadataJson), @('SHA256SUMS.txt',$manifest))) {
            $entry = $zip.CreateEntry($item[0], [IO.Compression.CompressionLevel]::Optimal)
            $writer = [IO.StreamWriter]::new($entry.Open(), [Text.UTF8Encoding]::new($false))
            try { $writer.Write($item[1]) } finally { $writer.Dispose() }
        }
    } finally { $zip.Dispose() }
} finally { $stream.Dispose() }
# Read every file back and compare against the manifest before delivering the ZIP.
$zip = [IO.Compression.ZipFile]::OpenRead($partial)
try {
    foreach ($item in $entries) {
        $entry = $zip.GetEntry($item.Name)
        if ($null -eq $entry) { throw "ZIP entry missing: $($item.Name)" }
        $input = $entry.Open(); $sha = [Security.Cryptography.SHA256]::Create()
        try { $actual = ([BitConverter]::ToString($sha.ComputeHash($input))).Replace('-','').ToLowerInvariant() } finally { $sha.Dispose(); $input.Dispose() }
        if ($actual -ne $item.Hash) { throw "ZIP verification failed: $($item.Name)" }
    }
    foreach ($item in @(@('RELEASE-METADATA.json',$metadataJson), @('SHA256SUMS.txt',$manifest))) {
        $entry = $zip.GetEntry($item[0])
        if ($null -eq $entry) { throw "ZIP entry missing: $($item[0])" }
        $reader = [IO.StreamReader]::new($entry.Open(), [Text.UTF8Encoding]::new($false))
        try { $actualText = $reader.ReadToEnd() } finally { $reader.Dispose() }
        if ($actualText -cne $item[1]) { throw "ZIP verification failed: $($item[0])" }
    }
} finally { $zip.Dispose() }
Write-Utf8File $manifestPath $manifest
Write-Utf8File $metadataPath $metadataJson
Move-Item -LiteralPath $partial -Destination $zipPath
$zipHash = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
Write-Utf8File $zipHashPath "$zipHash  $([IO.Path]::GetFileName($zipPath))`n"
Write-Host "Release candidate created and ZIP contents verified: $zipPath"
