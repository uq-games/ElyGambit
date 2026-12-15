[CmdletBinding()]
param(
    [ValidateRange(1024,65535)][int]$McpPort=8000,
    [ValidateSet('Update','Verify')][string]$Mode='Verify',
    [string]$Only='*'
)
# The project guard and list_toolsets are shared by every official MCP batch.
$ErrorActionPreference='Stop'
$manifest=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'Cues.json') -Encoding utf8 -Raw | ConvertFrom-Json -AsHashtable
. (Join-Path $PSScriptRoot '../../Optimization/Invoke-UnrealMcp.ps1') -Action List -McpPort $McpPort | Out-Null
$operations=@{}
function Invoke-EGCueTool([string]$Scope,[string]$Operation,[hashtable]$Fields) {
    if (!$operations.ContainsKey($Scope)) {
        if ($sets.content.text -notlike "*$Scope*") { throw "Missing toolset $Scope" }
        $desc=Invoke-Rpc 'tools/call' @{name='describe_toolsets';arguments=@{toolset_names=@($Scope);include_schemas=$true}}
        $operations[$Scope]=($desc.content[0].text|ConvertFrom-Json -Depth 90).toolsets.$Scope.tools.name
    }
    if ("$Scope.$Operation" -notin $operations[$Scope]) { throw "Missing $Scope.$Operation" }
    $r=Invoke-Rpc 'tools/call' @{name='call_tool';arguments=@{toolset_name=$Scope;tool_name=$Operation;arguments=$Fields}}
    if($r.content[0].text){($r.content[0].text|ConvertFrom-Json -AsHashtable -Depth 75).returnValue}
}

$gas='GASToolsets.GameplayCueToolset'
$bp='BlueprintToolsets.BlueprintToolset'
$object='EditorToolset.ObjectToolset'
$asset='EditorToolset.AssetToolset'
$folder='/Game/Blueprints/FX/GameplayCues'
if (!(Invoke-EGCueTool $asset Exists @{path=$folder})) {
    if ($Mode -ne 'Update') {throw "Missing $folder"}
    Invoke-EGCueTool $asset CreateFolder @{path=$folder}|Out-Null
}
$total=0
foreach($tag in $manifest.Keys) {
    if (!($Only.Split(',')|Where-Object {$tag -like $_})) {continue}
    $spec=$manifest[$tag]
    $name=$spec.asset
    if ($name -notmatch '^GCN_\w+$' -or "GameplayCue.$($name.Substring(4).Replace('_','.'))" -cne $tag -or
        $spec.appearance.system.refPath -notmatch '^/Game/Assets/[^.]+\.[^/]+$') {throw "Invalid cue entry $tag"}
    $path="$folder/$name.$name"
    $arg=@{blueprint=@{refPath=$path}}
    if (!(Invoke-EGCueTool $asset Exists @{path=$path})) {
        if ($Mode -ne 'Update') {throw "Missing $path"}
        $created=Invoke-EGCueTool $gas CreateCueNotifyAsset @{cueTag=$tag;packagePath=$folder;assetName=$name;bIsActor=$spec.loop}
        if ($created -ne $path) {throw "Failed to create $name"}
    }
    $parent=(Invoke-EGCueTool $bp GetParent $arg).refPath
    $target=if($spec.loop){'/Script/ElyGambitPresentation.EGCombatZone'}else{'/Script/ElyGambitPresentation.EGCombatBurst'}
    $origin=if($spec.loop){'/Script/GameplayAbilities.GameplayCueNotify_Actor'}else{'/Script/GameplayAbilities.GameplayCueNotify_Static'}
    $compiler=$arg+@{bWarningsAsErrors=$true}
    if ($parent -ne $target) {
        if ($Mode -ne 'Update' -or $parent -ne $origin) { throw "Unexpected parent of $path - $parent" }
        Invoke-EGCueTool $bp SetParent ($arg+@{parentClass=@{refPath=$target}})|Out-Null
        Invoke-EGCueTool $bp CompileBlueprint $compiler | Out-Null
    }
    if ($Mode -eq 'Update') {
        $default=Invoke-EGCueTool $bp GetDefaultObject $arg
        $fields=@{Appearance=$spec.appearance}
        Invoke-EGCueTool $object SetProperties @{instance=$default;values=($fields|ConvertTo-Json -Depth 12 -Compress)} | Out-Null
    }
    Invoke-EGCueTool $bp CompileBlueprint $compiler | Out-Null
    if ((Invoke-EGCueTool $bp GetParent $arg).refPath -ne $target) {throw "Class mismatch $tag"}
    $default=Invoke-EGCueTool $bp GetDefaultObject $arg
    $actual=Invoke-EGCueTool $object GetProperties @{instance=$default;properties=@('GameplayCueTag','Appearance')} | ConvertFrom-Json -AsHashtable
    if ($actual.GameplayCueTag.tagName -cne $tag -or $actual.Appearance.system.refPath -cne $spec.appearance.system.refPath) {
        throw "Tag or Niagara mismatch on $path - $($actual|ConvertTo-Json -Depth 10 -Compress)"
    }
    foreach($field in 'origin','bFollow') {
        if ($actual.Appearance[$field] -cne $spec.appearance[$field]) {throw "Binding mismatch $tag.$field"}
    }
    foreach($field in 'scale','height','referenceRadius','lifetime') {
        if ([Math]::Abs([double]$actual.Appearance[$field]-[double]$spec.appearance[$field]) -gt .0001){throw "Invalid cue $tag.$field"}
    }
    if ($Mode -eq 'Update') { Invoke-EGCueTool $asset SaveAsset @{assetPath=$path} | Out-Null }
    $total++
    Write-Output "Verified $tag"
}
if ($total -eq 0) { throw "No cues matched $Only" }
Write-Output "Total $total"
