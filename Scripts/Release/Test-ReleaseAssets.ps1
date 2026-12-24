[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$ContainerPath,
    [Parameter(Mandatory=$true)][string]$ReportPath,
    [switch]$VerifyPatch,
    [switch]$VerifyPackages,
    [string]$ManifestPath = (Join-Path $PSScriptRoot 'RequiredRuntimeAssets.json'),
    [string]$UnrealPakPath = 'G:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealPak.exe'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$ReportPath = [IO.Path]::GetFullPath($ReportPath)
if (Test-Path -LiteralPath $ReportPath) { throw "Report already exists: $ReportPath" }
if (!(Test-Path -LiteralPath (Split-Path $ReportPath -Parent) -PathType Container)) { throw 'Report directory does not exist.' }
if (!(Test-Path -LiteralPath $UnrealPakPath -PathType Leaf)) { throw 'UnrealPak was not found.' }
if (!(Test-Path -LiteralPath $ContainerPath -PathType Leaf) -or [IO.Path]::GetExtension($ContainerPath) -ine '.utoc') { throw 'An existing .utoc container index is required.' }
$container = (Resolve-Path -LiteralPath $ContainerPath).Path
$dataPath = [IO.Path]::ChangeExtension($container, '.ucas')
if (!(Test-Path -LiteralPath $dataPath -PathType Leaf)) { throw 'The corresponding .ucas container data file is missing.' }
$known = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot 'RequiredRuntimeAssets.json'))
if ([IO.Path]::GetFullPath($ManifestPath) -eq $known) {
    & python (Join-Path $PSScriptRoot 'runtime_assets.py')
    if ($LASTEXITCODE -ne 0) { throw 'Stale runtime manifest.' }
}
$manifest = Get-Content -LiteralPath $ManifestPath -Raw | ConvertFrom-Json
if ($manifest.version -ne 1 -or @($manifest.assets).Count -eq 0) { throw 'Unsupported or empty required-asset manifest.' }
$entries = [Collections.Generic.List[object]]::new()
$unique = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
foreach ($asset in $manifest.assets) {
    $package = [string]$asset.package
    $extension = [string]$asset.extension
    if ($package -notmatch '^/(Game|Engine)/[A-Za-z0-9_/]+$' -or $extension -notin @('.uasset','.umap')) { throw "Invalid package entry: $package$extension" }
    if (!$unique.Add($package)) { throw "Duplicate package entry: $package" }
    $mounted = if ($package.StartsWith('/Game/', [StringComparison]::OrdinalIgnoreCase)) {
        '../../../ElyGambit/Content/' + $package.Substring(6) + $extension
    } else {
        '../../../Engine/Content/' + $package.Substring(8) + $extension
    }
    $entries.Add([pscustomobject]@{ package=$package; container_path=$mounted; reason=[string]$asset.reason })
}

# UnrealPak reads the index only. A successful listing does not prove loading or gameplay.
$listing = @(& $UnrealPakPath $container -List 2>&1)
$listExitCode = $LASTEXITCODE
$indexed = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
foreach ($line in $listing) {
    if ("$line" -match 'LogIoStore: Display: "([^"]+)" offset:') { [void]$indexed.Add($Matches[1]) }
}
$usableListing = $listExitCode -eq 0 -and $indexed.Count -gt 0 -and (Get-Item -LiteralPath $dataPath).Length -gt 0
$results = @($entries | ForEach-Object {
    [ordered]@{ package=$_.package; container_path=$_.container_path; reason=$_.reason; present=($usableListing -and $indexed.Contains($_.container_path)) }
})
$missing = @($results | Where-Object { -not $_.present })
# UE's directory index can reuse a leaf name from another directory with
# different capitalization. The package name stored in the header must
# still match the authoring manifest and the UFS staging receipt exactly.
$packageReceipt = $null
if ($VerifyPackages) {
    $pakDir = Split-Path $container -Parent
    $globalToc = Join-Path $pakDir 'global.utoc'
    $playerRoot = [IO.Path]::GetFullPath((Join-Path $pakDir '../../..'))
    $ufs = Join-Path $playerRoot 'Manifest_UFSFiles_Win64.txt'
    $pakPath = [IO.Path]::ChangeExtension($container, '.pak')
    foreach ($path in ($globalToc,$ufs,$pakPath)) {
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Incomplete player input: $path" }
    }
    $proof = [IO.Path]::ChangeExtension($ReportPath, '.packages')
    if (Test-Path -LiteralPath $proof) { throw "Duplicate inspection: $proof" }
    $null = New-Item -ItemType Directory -Path $proof
    $described = Join-Path $proof 'Packages.txt'
    & $UnrealPakPath IoStore "-Describe=$globalToc" "-DumpToFile=$described" *> "$proof/describe.log"
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $described -PathType Leaf)) {
        throw "IoStore package description failed. Inspect $proof/describe.log"
    }
    $names = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($line in [IO.File]::ReadLines($described)) {
        if ($line -cmatch "^Package '([^']+)' Summary$" -and !$names.Add($Matches[1])) {
            throw "Duplicate IoStore package: $($Matches[1])"
        }
    }
    $staged = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($line in [IO.File]::ReadLines($ufs)) { [void]$staged.Add($line.Split([char]9)[0]) }
    $rawPaths = [Collections.Generic.HashSet[string]]::new($indexed, [StringComparer]::Ordinal)
    $caseVariants = @($entries | Where-Object { $indexed.Contains($_.container_path) -and !$rawPaths.Contains($_.container_path) })
    $missingIds = @($entries | Where-Object { !$names.Contains($_.package) })
    $unstaged = @($entries | Where-Object { !$staged.Contains($_.container_path.Substring(9)) })
    if ($missingIds.Count -or $unstaged.Count) {
        $failed = @($missingIds + $unstaged | ForEach-Object package | Sort-Object -Unique)
        throw "Package header or UFS path mismatch: $($failed -join ', ')"
    }
    & $UnrealPakPath $pakPath -Verify *> "$proof/pak.log"
    $pakCode = $LASTEXITCODE
    $checked = @(Select-String -LiteralPath "$proof/pak.log" -Pattern 'healthy, ([1-9][0-9]*) files checked')
    if ($pakCode -ne 0 -or $checked.Count -ne 1) { throw "Companion Pak integrity failed. Inspect $proof/pak.log" }
    $packageReceipt = [ordered]@{
        packageCount=$names.Count; exactHeaderCount=$entries.Count; exactUfsCount=$entries.Count
        directoryCaseVariants=@($caseVariants | ForEach-Object package)
        verifiedPakFiles=[int]$checked[0].Matches[0].Groups[1].Value
        description=$described; descriptionSha256=(Get-FileHash -LiteralPath $described -Algorithm SHA256).Hash
        ufsSha256=(Get-FileHash -LiteralPath $ufs -Algorithm SHA256).Hash
    }
}
$patchReceipt = $null
if ($VerifyPatch) {
    # Both channels have their own pinned public key and revision-zero base, never private keys or artwork.
    $pak = [IO.Path]::ChangeExtension($container, '.pak')
    if (!(Test-Path -LiteralPath $pak -PathType Leaf)) { throw "Expected companion Pak: $pak" }
    $projectRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
    $resources = Join-Path $projectRoot 'Plugins/EGLivePatch/Resources'
    $folder = [IO.Path]::ChangeExtension($ReportPath, '.channel')
    if (Test-Path -LiteralPath $folder) { throw "Duplicate inspection: $folder" }
    $null = New-Item -ItemType Directory -Path $folder
    & $UnrealPakPath $pak -Extract $folder '-Filter=*EGLivePatch/Resources/*' *> "$folder/unpack.txt"
    $extractResult = $LASTEXITCODE
    if ($extractResult) { throw "UnrealPak could not extract the channel inputs. Inspect $folder/unpack.txt" }
    $files = @(Get-ChildItem -LiteralPath $folder -File -Recurse | Where-Object FullName -ne (Join-Path $folder 'unpack.txt'))
    if ($files.Count -ne 4) { throw "Expected exactly four packaged channel inputs. Inspect $folder" }
    $pins = [ordered]@{}
    $channels = [ordered]@{}
    foreach ($issuer in 'Ed25519','Preview') {
        $baseline = Join-Path $resources $issuer
        foreach ($name in 'base.json','manifest.pub') {
            $entry = "$issuer/$name"
            $matching = @($files | Where-Object { $_.FullName.Replace('\','/').EndsWith('/EGLivePatch/Resources/' + $entry) })
            if ($matching.Count -ne 1) { throw "Missing or duplicate channel input $entry" }
            $expected = (Get-FileHash -LiteralPath (Join-Path $baseline $name) -Algorithm SHA256).Hash
            $pins[$entry] = (Get-FileHash -LiteralPath $matching[0].FullName -Algorithm SHA256).Hash
            if ($pins[$entry] -ne $expected) { throw "Packaged channel input differs: $entry" }
        }
        $verified = & python (Join-Path $projectRoot 'Scripts/LivePatch/livepatch.py') verify --public "$baseline/manifest.pub" --manifest "$baseline/base.json"
        if ($LASTEXITCODE) { throw "Invalid signed baseline for $issuer" }
        $channel = $verified | ConvertFrom-Json
        if ($channel.version -ne '1.0' -or $channel.revision -ne 0 -or $channel.product -ne 'ElyGambit') {
            throw 'Unexpected LivePatch channel.'
        }
        $channels[$issuer] = $channel
    }
    if ($pins['Ed25519/manifest.pub'] -eq $pins['Preview/manifest.pub']) { throw 'Preview needs a separate issuer.' }
    $patchReceipt = [ordered]@{pak=$pak; extractExitCode=$extractResult; sourceVerified=$channels.Ed25519; previewVerified=$channels.Preview; matchedSha256=$pins}
}
$report = [ordered]@{
    checkedUtc=[DateTimeOffset]::UtcNow.ToString('o')
    container=$container
    containerIndexSha256=(Get-FileHash -LiteralPath $container -Algorithm SHA256).Hash.ToLowerInvariant()
    dataFile=$dataPath
    dataBytes=(Get-Item -LiteralPath $dataPath).Length
    manifest=(Resolve-Path -LiteralPath $ManifestPath).Path
    manifestSha256=(Get-FileHash -LiteralPath $ManifestPath -Algorithm SHA256).Hash.ToLowerInvariant()
    unrealPakExitCode=$listExitCode
    indexedFileCount=$indexed.Count
    requiredCount=$results.Count
    missingCount=$missing.Count
    passed=($usableListing -and $missing.Count -eq 0)
    verifiedPackages=$packageReceipt
    verifiedPatch=$patchReceipt
    results=$results
    limitations='IoStore index and optional package headers, UFS names, companion Pak integrity and LivePatch inputs. Does not establish dependency closure, complete IoStore payload integrity, runtime behavior, visual acceptance or rights.'
}
[IO.File]::WriteAllText($ReportPath, ($report | ConvertTo-Json -Depth 8), [Text.UTF8Encoding]::new($false))
if (!$report.passed) {
    [Console]::Error.WriteLine("Release asset check failed: listing exit $listExitCode, indexed $($indexed.Count), missing $($missing.Count); report: $ReportPath")
    exit 1
}
Write-Host "Release asset check passed: $($results.Count) packages; report: $ReportPath"
