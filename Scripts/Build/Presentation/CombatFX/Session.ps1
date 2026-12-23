# Serial Epic MCP authoring. Run only in the verified game's editor and never save unrelated packages.
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '../../../Optimization/Invoke-UnrealMcp.ps1') -Action List | Out-Null
$schemas=@{}
$assets='EditorToolset.AssetToolset'
$materials='EditorToolset.MaterialToolset'
$instances='EditorToolset.MaterialInstanceToolset'
$objects='EditorToolset.ObjectToolset'
$systems='NiagaraToolsets.NiagaraToolset_System'
$rootFX='/Game/Assets/FXs'
$shared="$rootFX/Shared/Combat20261219"
function Invoke-FxOperation([string]$Scope,[string]$Operation,[hashtable]$Fields) {
    if (!$schemas.ContainsKey($Scope)) {
        if ($sets.content[0].text -notlike "*$Scope*"){throw "Missing toolset $Scope"}
        $desc=Invoke-Rpc 'tools/call' @{name='describe_toolsets';arguments=@{toolset_names=@($Scope);include_schemas=$true}}
        $schemas[$Scope]=($desc.content[0].text|ConvertFrom-Json -Depth 95).toolsets.$Scope.tools.name
    }
    if ("$Scope.$Operation" -notin $schemas[$Scope]) {throw "Missing tool $Scope.$Operation"}
    try {
        $r=Invoke-Rpc 'tools/call' @{name='call_tool';arguments=@{toolset_name=$Scope;tool_name=$Operation;arguments=$Fields}}
    } catch {
        throw "$Scope.$Operation failed: $($_.Exception.Message)"
    }
    if ($r.content[0].text) {
        $data=$r.content[0].text|ConvertFrom-Json -AsHashtable -Depth 99
        if ($data.Contains('returnValue')) {$data.returnValue} else {$data}
    }
}
function Get-FxPath([string]$Path) {
    if(!$Path.StartsWith('/') -or $Path.Contains('.')){ throw "Expected package name $Path" }
    @{refPath="$Path.$($Path.Split('/')[-1])"}
}
function Get-FxProperties($Object,$Names) {
    Invoke-FxOperation $objects GetProperties @{instance=$Object;properties=@($Names)}|ConvertFrom-Json -AsHashtable -Depth 95
}
function Set-FxProperties($Object,$Values) {
    Invoke-FxOperation $objects SetProperties @{instance=$Object;values=($Values|ConvertTo-Json -Depth 80 -Compress)}|Out-Null
}
function Test-FxAsset($Object) {
    Invoke-FxOperation $assets Exists @{path=$Object.refPath}
}
function Confirm-FxFolder($Path) {
    if ($Path -notlike "$rootFX/*"){throw "Unexpected folder $Path"}
    if (!(Invoke-FxOperation $assets Exists @{path=$Path})) {
        if(!(Invoke-FxOperation $assets CreateFolder @{path=$Path})){throw "Folder creation failed $Path"}
    }
}
function Save-FxPackage($Object) {
    if ($Object.refPath -notlike "$rootFX/*") {throw 'Wrong asset root'}
    if ((Invoke-FxOperation $assets SaveAsset @{assetPath=$Object.refPath}) -eq $false) {throw "Save failed $($Object.refPath)"}
}
function ConvertTo-FxColor([array]$RGBA) {
    if ($RGBA.Length -ne 4){throw "Expected linear RGBA"}
    @{r=$RGBA[0];g=$RGBA[1];b=$RGBA[2];a=$RGBA[3]}
}
