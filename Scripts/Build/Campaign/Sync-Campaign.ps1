[CmdletBinding()]
param(
    [ValidateRange(1024,65535)][int]$McpPort=8000,
    [ValidateSet('Verify','Initialize','Update')][string]$Mode='Verify',
    [string]$Only='*'
)
# Explicit opt-in to changes. Scoped to the authored campaign packages.
$ErrorActionPreference='Stop'
$sourceDir=$PSScriptRoot
$root=Split-Path (Split-Path (Split-Path $sourceDir -Parent) -Parent) -Parent
$writeAssets=$Mode -ne 'Verify'
$replace=$Mode -eq 'Update'
$filter=$Only.Split(',')
function Test-EGSelection([string]$Name) {
    foreach ($mask in $filter) { if ($Name -like $mask) { return $true } }
    return $false
}
. (Join-Path $root 'Scripts/Optimization/Invoke-UnrealMcp.ps1') -Action List -McpPort $McpPort | Out-Null
$discovered=@{}
function Invoke-EGAssetTool([string]$SetName,[string]$Operation,[hashtable]$Data) {
    $full="EditorToolset.${SetName}Toolset"
    if (!$discovered.ContainsKey($full)) {
        if ($sets.content.text -notlike "*$full*") { throw "Missing $full" }
        $desc=Invoke-Rpc 'tools/call' @{name='describe_toolsets';arguments=@{toolset_names=@($full);include_schemas=$true}}
        $discovered[$full]=($desc.content[0].text | ConvertFrom-Json -Depth 70).toolsets.$full.tools.name
    }
    if ($discovered[$full] -notcontains "$full.$Operation") { throw "Missing $Operation" }
    $out=Invoke-Rpc 'tools/call' @{name='call_tool';arguments=@{toolset_name=$full;tool_name=$Operation;arguments=$Data}}
    ($out.content[0].text | ConvertFrom-Json -Depth 60).returnValue
}

function Assert-EGValue($Expected,$Actual,[string]$Field) {
    if ($Actual -is [string] -and $Field -like 'Tables/DT_*') {
        if ($Actual -match '^NSLOCTEXT\("[^"]*",\s*"[^"]*",\s*(".*")\)$') {
            $Actual=$Matches[1] | ConvertFrom-Json
        } elseif ($Actual -match "^.+?'(/[^']+)'$" -and $Expected.refPath) {
            $Actual=[pscustomobject]@{refPath=$Matches[1]}
        } elseif ($Actual.StartsWith('/') -and $Expected.refPath) {
            $Actual=[pscustomobject]@{refPath=$Actual}
        }
    }
    if ($Expected -is [pscustomobject]) {
        foreach ($p in $Expected.PSObject.Properties) {
            if (!$Actual.PSObject.Properties[$p.Name]) { throw "Missing $Field.$($p.Name)" }
            Assert-EGValue $p.Value $Actual.($p.Name) "$Field.$($p.Name)"
        }
    } elseif ($Expected -is [array]) {
        if ($Expected.Length -ne $Actual.Length) { throw "Length mismatch at $Field expected $Expected actual $Actual" }
        for ($i=0; $i -lt $Expected.Length; ++$i) { Assert-EGValue $Expected[$i] $Actual[$i] "$Field[$i]" }
    } elseif ($Expected -is [double]) {
        # Table exports round their numeric cells to six significant figures.
        $precision = if ($Field -like "Tables/DT_*") { 0.000005 } else { 0.0000001 }
        if ($null -eq $Actual -or [Math]::Abs($Expected - $Actual) -gt [Math]::Max(0.000001,[Math]::Abs($Expected)*$precision)) { throw "Number mismatch at $Field expected $Expected actual $Actual" }
    } elseif ($Expected -cne $Actual) { throw "Value mismatch at $Field expected $Expected actual $Actual" }
}

function Get-EGRef([string]$Relative) {
    $leaf=$Relative.Split('/')[-1]
    return @{refPath="/Game/Blueprints/Data/$Relative.$leaf"}
}
function Get-EGInput([string]$Name) {
    return Get-Content (Join-Path $sourceDir "$Name.json") -Raw -Encoding utf8 | ConvertFrom-Json -Depth 80
}
function Test-EGWrite([string]$Name) {
    if ($Name -notmatch '^(Tables/(CT|DT)_\w+|(Heroes|Cards|Runs|Stigmata|Config|AbilitySets)/DA_\w+)$') {
        throw "Unexpected package $Name"
    }
    $exists=Test-Path (Join-Path $root "Content/Blueprints/Data/$Name.uasset")
    if ($replace -and !$exists) { $exists=Invoke-EGAssetTool Asset Exists @{path="/Game/Blueprints/Data/$Name"} }
    if (!$writeAssets -and !$exists) { throw "Missing $Name" }
    if ($writeAssets -and !$replace -and $exists) { throw "$Name exists. Use Update only to intentionally apply source data." }
    return $exists
}
function Save-EGData($Item) {
    if ($writeAssets) {
        $saved=Invoke-EGAssetTool Asset SaveAsset @{assetPath=$Item.refPath}
        if ($saved -eq $false) { throw "Unable to save $($Item.refPath)" }
    }
}
function Sync-EGDataTable([string]$Name,[string]$Struct) {
    $relative="Tables/$Name"
    if (!(Test-EGSelection $relative)) {return}
    $exists=Test-EGWrite $relative
    $inputData=Get-EGInput $Name
    $item=Get-EGRef $relative
    $query=@{dataTable=$item;rowNames=@($inputData.PSObject.Properties.Name)}
    if (!$exists) {
        Invoke-EGAssetTool DataTable Create @{folderPath='/Game/Blueprints/Data/Tables';assetName=$Name;schema=@{refPath="/Script/ElyGambitCore.$Struct"}} | Out-Null
    }
    $current=@(Invoke-EGAssetTool DataTable ListRows @{dataTable=$item})
    $newRows=@($query.rowNames | Where-Object {$_ -notin $current})
    $foreign=@($current | Where-Object {$_ -notin $query.rowNames})
    if ($foreign.Count -gt 0) { throw "Unrecognized rows in $relative $foreign" }
    if ($writeAssets) {
        if ($newRows.Count -gt 0) {Invoke-EGAssetTool DataTable AddRows @{dataTable=$item;rowNames=$newRows} | Out-Null}
        # DataTable uses the engine JSON importer, whose object fields are export-text strings.
        $values=$inputData | ConvertTo-Json -Depth 50 -Compress
        if ($Name -eq 'DT_StigmataCatalog') {
            $values=$values -replace '\{"refPath":"([^"]+)"\}', '"$1"'
        }
        Invoke-EGAssetTool DataTable SetRows @{dataTable=$item;values=$values} | Out-Null
    }
    $actual=Invoke-EGAssetTool DataTable GetRows $query | ConvertFrom-Json -Depth 50
    Assert-EGValue $inputData $actual $relative
    Save-EGData $item
    Write-Output "Verified $relative"
}
function Sync-EGCurves {
    $relative='Tables/CT_UnitGrowth'
    if (!(Test-EGSelection $relative)) {return}
    $exists=Test-EGWrite $relative
    $inputData=Get-EGInput 'CT_UnitGrowth'
    $item=Get-EGRef $relative
    if (!$exists) {
        Invoke-EGAssetTool CurveTable Create @{folderPath='/Game/Blueprints/Data/Tables';assetName='CT_UnitGrowth'} | Out-Null
    }
    $current=@(Invoke-EGAssetTool CurveTable ListRows @{curveTable=$item})
    # UCurveTableFactory creates a placeholder row. Only clean it in a table we just created.
    if (!$exists -and 'Curve' -in $current -and 'Curve' -notin $inputData.PSObject.Properties.Name) {
        Invoke-EGAssetTool CurveTable RemoveRow @{curveTable=$item;rowName='Curve'} | Out-Null
        $current=@(Invoke-EGAssetTool CurveTable ListRows @{curveTable=$item})
    }
    $foreign=@($current | Where-Object {$_ -notin $inputData.PSObject.Properties.Name})
    if ($foreign.Count -gt 0) { throw "Unexpected curve rows in $relative $foreign" }
    foreach ($row in $inputData.PSObject.Properties) {
        $query=@{curveTable=$item;rowName=$row.Name}
        if ($writeAssets) {
            if ($row.Name -notin $current) {Invoke-EGAssetTool CurveTable AddRow $query | Out-Null}
            Invoke-EGAssetTool CurveTable SetKeys ($query+@{keys=$row.Value}) | Out-Null
        }
        $actual=@(Invoke-EGAssetTool CurveTable GetKeys $query)
        Assert-EGValue $row.Value $actual "$relative.$($row.Name)"
    }
    Save-EGData $item
    Write-Output "Verified $relative"
}
function Sync-EGPrimary([string]$Name,[string]$Type,$Fields) {
    if (!(Test-EGSelection $Name)) {return}
    $item=Get-EGRef $Name
    $exists=Test-EGWrite $Name
    if (!$exists) {
        Invoke-EGAssetTool DataAsset Create @{folderPath="/Game/Blueprints/Data/$($Name.Split('/')[0])";assetName=$Name.Split('/')[1];assetType=@{refPath="/Script/ElyGambitCore.$Type"}} | Out-Null
    }
    if ($writeAssets) {
        # UE 5.9 accepts a resize only as a pure insert/remove. Changing the existing
        # element AND array length requires two in-memory edits, with one final save.
        if ($exists -and $Type -eq 'EGHeroDataAsset' -and $Fields.PresentationProfile) {
            $prior=Invoke-EGAssetTool Object GetProperties @{instance=$item;properties=@('PresentationProfile')} | ConvertFrom-Json -Depth 60
            $clear=@{}
            foreach ($field in 'audioEvents','motions','attackSequence','ultimateSequence') {
                $next=$Fields.PresentationProfile.PSObject.Properties[$field]
                if ($next -and $prior.PresentationProfile.$field.Count -gt 0 -and $prior.PresentationProfile.$field.Count -ne $next.Value.Count) {
                    $clear[$field]=@()
                }
            }
            # A settlement can acquire its first main-body track without changing
            # the motion count. Apply the same two-step rule to nested arrays.
            $motions=$Fields.PresentationProfile.motions
            if ($motions -and $prior.PresentationProfile.motions.Count -gt 0 -and !$clear.ContainsKey('motions')) {
                for ($m=0; $m -lt $motions.Count; $m++) {
                    $old=$prior.PresentationProfile.motions[$m].tracks
                    $updated=$motions[$m].tracks
                    if ($old.Count -ne $updated.Count) {
                        $clear.motions=@()
                        break
                    }
                    for ($t=0; $t -lt $updated.Count; $t++) {
                        if ($old[$t].materials.Count -ne $updated[$t].materials.Count) {
                            $clear.motions=@()
                            break
                        }
                    }
                    if ($clear.ContainsKey('motions')) {break}
                }
            }
            if ($clear.Count) {
                $values=@{PresentationProfile=$clear} | ConvertTo-Json -Depth 5 -Compress
                Invoke-EGAssetTool Object SetProperties @{instance=$item;values=$values} | Out-Null
            }
        }
        if ($exists -and $Type -eq 'EGAbilitySet') {
            $prior=Invoke-EGAssetTool Object GetProperties @{instance=$item;properties=@($Fields.PSObject.Properties.Name)} | ConvertFrom-Json -Depth 60
            $clear=@{}
            foreach ($field in 'Abilities','Effects') {
                if ($Fields.PSObject.Properties[$field] -and $prior.$field.Count -gt 0 -and $prior.$field.Count -ne $Fields.$field.Count) {
                    $clear[$field]=@()
                }
            }
            foreach ($field in 'Parameters','Tiers','Cues') {
                if (!$Fields.PSObject.Properties[$field]) {continue}
                $keys=@($Fields.$field.PSObject.Properties.Name)
                if ($prior.$field.PSObject.Properties.Name | Where-Object {$_ -notin $keys}) { $clear[$field]=@{} }
            }
            if ($clear.Count) {
                Invoke-EGAssetTool Object SetProperties @{instance=$item;values=($clear | ConvertTo-Json -Depth 5 -Compress)} | Out-Null
            }
        }
        Invoke-EGAssetTool Object SetProperties @{instance=$item;values=($Fields | ConvertTo-Json -Depth 60 -Compress)} | Out-Null
    }
    $actual=Invoke-EGAssetTool Object GetProperties @{instance=$item;properties=@($Fields.PSObject.Properties.Name)} | ConvertFrom-Json -Depth 60
    Assert-EGValue $Fields $actual $Name
    if ($Type -eq 'EGAbilitySet') {
        foreach ($field in 'Parameters','Tiers','Cues') {
            if (!$Fields.PSObject.Properties[$field]) {continue}
            $keys=@($Fields.$field.PSObject.Properties.Name)
            if ($actual.$field.PSObject.Properties.Name | Where-Object {$_ -notin $keys}) { throw "Residual entry in $Name.$field" }
        }
    }
    Save-EGData $item
    Write-Output "Verified $Name"
}

Sync-EGCurves
Sync-EGDataTable DT_UnitStats EGUnitStatsRow
Sync-EGDataTable DT_CampaignStages EGCampaignStageRow
Sync-EGDataTable DT_EnemyFormations EGEnemyFormationRow
$entries=Get-EGInput Catalog
foreach ($family in 'AbilitySets','Heroes','Cards','Stigmata') {
    foreach ($entry in $entries.PSObject.Properties) {
        if ($entry.Name.StartsWith("$family/")) {
            Sync-EGPrimary $entry.Name $entry.Value.type $entry.Value.fields
        }
    }
}
Sync-EGDataTable DT_StigmataCatalog EGStigmataCatalogRow
Sync-EGPrimary 'Runs/DA_Run_MainCampaign' 'EGRunDataAsset' (Get-EGInput 'DA_Run_MainCampaign')
Sync-EGPrimary 'Config/DA_GameConfig_Default' 'EGGameConfigDataAsset' (Get-EGInput 'DA_GameConfig_Default')
