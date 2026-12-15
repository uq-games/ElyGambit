[CmdletBinding()]
param(
    [ValidateRange(1024,65535)][int]$McpPort=8000,
    [ValidateSet('List','Describe','Call')][string]$Action='List',
    [string]$Toolset,
    [string]$Tool,
    [string]$ArgumentsJson='{}',
    [string]$OutputPath
)
$ErrorActionPreference='Stop'
$projectRoot=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$projectFile=Join-Path $projectRoot 'ElyGambit.uproject'
$owners=@(Get-NetTCPConnection -LocalPort $McpPort -State Listen -ErrorAction Stop | Select-Object -ExpandProperty OwningProcess -Unique)
if($owners.Count -ne 1){throw 'Expected one official MCP listener.'}
$editor=Get-CimInstance Win32_Process -Filter "ProcessId=$($owners[0])"
if($editor.Name -ne 'UnrealEditor.exe' -or $editor.CommandLine -notlike "*$projectFile*"){throw 'MCP is not hosted by this ElyGambit editor.'}
$script:headers=@{Accept='application/json, text/event-stream'}
$script:requestId=0
function Invoke-Rpc([string]$Method,[hashtable]$Params,[switch]$Notification){
    for ($attempt=0; ; ++$attempt) {
        try {
            return Invoke-EditorRpcOnce $Method $Params -Notification:$Notification
        } catch {
            # Only retry an explicit editor refusal before execution. Never replay on a timeout.
            if ($attempt -ge 8 -or $_.Exception.Message -notlike '*Not run:*slow task*This call made no changes*') { throw }
            Start-Sleep -Milliseconds ([Math]::Min(2000,200*($attempt+1)))
        }
    }
}
function Invoke-EditorRpcOnce([string]$Method,[hashtable]$Params,[switch]$Notification){
    $request=@{jsonrpc='2.0';method=$Method;params=$Params}
    if(!$Notification){$request.id=++$script:requestId}
    $response=Invoke-WebRequest -Uri "http://127.0.0.1:$McpPort/mcp" -Method Post -Headers $script:headers -ContentType 'application/json' -Body ($request|ConvertTo-Json -Depth 80 -Compress) -TimeoutSec 180
    if($response.Headers['Mcp-Session-Id']){$script:headers['Mcp-Session-Id']=[string]@($response.Headers['Mcp-Session-Id'])[0]}
    if($Notification){return}
    $body=[string]$response.Content
    if($body.TrimStart().StartsWith('{')){$result=$body|ConvertFrom-Json}
    else{$result=@($body -split '\r?\n'|Where-Object {$_ -match '^data:\s*\{'}|ForEach-Object {($_ -replace '^data:\s*','')|ConvertFrom-Json})|Where-Object id -eq $request.id|Select-Object -Last 1}
    if(!$result){throw "No response for $Method"}
    if($result.error){throw ($result.error|ConvertTo-Json -Compress)}
    if($result.result.isError){throw ($result.result|ConvertTo-Json -Depth 20 -Compress)}
    return $result.result
}
$init=Invoke-Rpc 'initialize' @{protocolVersion='2025-11-25';capabilities=@{};clientInfo=@{name='ElyGambit-Validation';version='1.0'}}
$script:headers['MCP-Protocol-Version']=$init.protocolVersion
Invoke-Rpc 'notifications/initialized' @{} -Notification
$sets=Invoke-Rpc 'tools/call' @{name='list_toolsets';arguments=@{}}
$result=$sets
if($Action -ne 'List'){
    if(!$Toolset){throw 'An exact discovered toolset is required.'}
    $schema=Invoke-Rpc 'tools/call' @{name='describe_toolsets';arguments=@{toolset_names=@($Toolset);include_schemas=$true}}
    $result=$schema
    if($Action -eq 'Call'){
        if(!$Tool){throw 'A discovered tool name is required.'}
        $argsObject=ConvertFrom-Json -InputObject $ArgumentsJson -AsHashtable
        $result=Invoke-Rpc 'tools/call' @{name='call_tool';arguments=@{toolset_name=$Toolset;tool_name=$Tool;arguments=$argsObject}}
    }
}
if($OutputPath){$result|ConvertTo-Json -Depth 90|Set-Content -LiteralPath $OutputPath -Encoding utf8}
$result.content|Where-Object type -eq text|ForEach-Object text
