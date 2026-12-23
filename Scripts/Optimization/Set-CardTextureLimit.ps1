# Run against the project's official Unreal MCP listener. Read-only without -Apply.
# Only small inventory/drag art. Inspection portraits and full-screen UI retain their source resolution.
[CmdletBinding()]
param([switch]$Apply, [int]$Port = 8000)
$ErrorActionPreference = 'Stop'
$cards = @(
    'Aponia/T_Card_Aponia', 'Eden/T_Card_Eden', 'Elysia/T_Card_Elysia',
    'FuHua/T_Card_Hua', 'FuHuaEnhanced/T_Card_HuaEnhanced',
    'Griseo/T_Card_Griseo', 'GriseoAdult/T_Card_GriseoAdult',
    'Mobius/T_Card_Mobius', 'Pardofelis/T_Card_Pardo', 'VillV/T_Card_VillV'
)
# Reuse project verification, initialization and one serial MCP session.
. (Join-Path $PSScriptRoot 'Invoke-UnrealMcp.ps1') -McpPort $Port -Action List | Out-Null
$names = @('EditorToolset.ObjectToolset', 'EditorToolset.AssetToolset', 'EditorToolset.TextureToolset')
Invoke-Rpc 'tools/call' @{name='describe_toolsets'; arguments=@{toolset_names=$names; include_schemas=$true}} | Out-Null
function Invoke-CardTool([string]$SetName, [string]$Operation, [hashtable]$Parameters) {
    $reply = Invoke-Rpc 'tools/call' @{name='call_tool'; arguments=@{
        toolset_name=$SetName; tool_name=$Operation; arguments=$Parameters
    }}
    return ($reply.content.text | ConvertFrom-Json).returnValue
}
function Get-CardLimit([hashtable]$Instance) {
    $value = Invoke-CardTool $names[0] GetProperties @{instance=$Instance; properties=@('MaxTextureSize')}
    return ($value | ConvertFrom-Json).MaxTextureSize
}
foreach ($card in $cards) {
    $path = "/Game/Assets/Cards/$card"
    $instance = @{refPath="$path.$(Split-Path $path -Leaf)"}
    $before = Get-CardLimit $instance
    $size = Invoke-CardTool $names[2] GetSize @{texture=$instance}
    if ($Apply -and $before -eq 0 -and $size.x -eq 2400 -and $size.y -eq 3360) {
        Invoke-CardTool $names[0] SetProperties @{instance=$instance; values='{"MaxTextureSize":2048}'} | Out-Null
        $size = Invoke-CardTool $names[2] GetSize @{texture=$instance}
        if ((Get-CardLimit $instance) -ne 2048 -or $size.x -ne 1200 -or $size.y -ne 1680) {
            throw "Unexpected texture settings. Did not save $path"
        }
        Invoke-CardTool $names[1] SaveAsset @{assetPath=$path} | Out-Null
    }
    [pscustomobject]@{Card=$card; PreviousLimit=$before; Limit=(Get-CardLimit $instance); Width=$size.x; Height=$size.y}
}
