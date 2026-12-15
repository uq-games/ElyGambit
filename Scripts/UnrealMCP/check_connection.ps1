[CmdletBinding()]
param([ValidateRange(1024,65535)][int]$McpPort=8000)

# Read-only end-to-end check of Epic's official MCP; no editor Python execution.
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$projectFile = Join-Path $projectRoot 'ElyGambit.uproject'
$mcpUri = "http://127.0.0.1:$McpPort/mcp"
$listeners = @(Get-NetTCPConnection -LocalPort $McpPort -State Listen -ErrorAction SilentlyContinue)
if ($listeners.Count -eq 0) { throw 'Official Unreal MCP is not listening yet. Start the editor and wait for initialization.' }
$owners = @($listeners.OwningProcess | Select-Object -Unique)
if ($owners.Count -ne 1) { throw 'Ambiguous MCP listener ownership.' }
$editor = Get-CimInstance Win32_Process -Filter "ProcessId=$($owners[0])"
if ($editor.Name -ne 'UnrealEditor.exe' -or $editor.CommandLine -notlike "*$projectFile*") {
    throw 'The selected port is not hosted by this exact project editor. Refusing to query another service.'
}

$script:mcpHeaders = @{ Accept = 'application/json, text/event-stream' }
$script:mcpRequestId = 0
function Invoke-McpRequest([string]$Method, [hashtable]$Params, [switch]$Notification) {
    $request = @{ jsonrpc = '2.0'; method = $Method; params = $Params }
    if (-not $Notification) { $request.id = ++$script:mcpRequestId }
    $response = Invoke-WebRequest -Uri $mcpUri -Method Post -Headers $script:mcpHeaders -ContentType 'application/json' -Body ($request | ConvertTo-Json -Depth 30 -Compress) -TimeoutSec 180
    if ($response.Headers['Mcp-Session-Id']) {
        $script:mcpHeaders['Mcp-Session-Id'] = [string]@($response.Headers['Mcp-Session-Id'])[0]
    }
    if ($Notification) { return }
    $body = [string]$response.Content
    if ($body.TrimStart().StartsWith('{')) {
        $rpcResponse = $body | ConvertFrom-Json
    } else {
        $messages = @($body -split '\r?\n' | Where-Object { $_ -match '^data:\s*\{' } | ForEach-Object { ($_ -replace '^data:\s*', '') | ConvertFrom-Json })
        $rpcResponse = $messages | Where-Object { $_.id -eq $request.id } | Select-Object -Last 1
    }
    if (-not $rpcResponse) { throw "No JSON-RPC response for $Method" }
    if ($rpcResponse.error) { throw ($rpcResponse.error | ConvertTo-Json -Compress) }
    if ($rpcResponse.result.isError) { throw ($rpcResponse.result | ConvertTo-Json -Depth 20 -Compress) }
    return $rpcResponse.result
}

$init = Invoke-McpRequest 'initialize' @{ protocolVersion = '2025-11-25'; capabilities = @{}; clientInfo = @{ name = 'ElyGambit-MCP-ConnectionCheck'; version = '1.0' } }
# Some builds return empty serverInfo fields. Verify the actual
# hosting process and loaded Epic DLL rather than relying on a display name.
$officialModule = @((Get-Process -Id $editor.ProcessId).Modules | Where-Object {
    $_.FileName -like '*\Engine\Plugins\Experimental\ModelContextProtocol\Binaries\Win64\UnrealEditor-ModelContextProtocol.dll'
})
if ($officialModule.Count -ne 1) { throw 'The hosting editor has not loaded the official Epic MCP module.' }
if ($init.serverInfo.name -and $init.serverInfo.name -ne 'unreal-mcp') { throw 'Unexpected MCP server name.' }
$script:mcpHeaders['MCP-Protocol-Version'] = $init.protocolVersion
Invoke-McpRequest 'notifications/initialized' @{} -Notification
$tools = Invoke-McpRequest 'tools/list' @{}
foreach ($requiredTool in @('list_toolsets', 'describe_toolsets', 'call_tool')) {
    if ($requiredTool -notin $tools.tools.name) { throw "Missing official tool-search entry: $requiredTool" }
}
$toolsets = Invoke-McpRequest 'tools/call' @{ name = 'list_toolsets'; arguments = @{} }
$toolsetText = ($toolsets.content | Where-Object type -eq 'text').text -join "`n"
$sceneMatches = [regex]::Matches($toolsetText, '(?m)^- ([^:\r\n]+\.LevelToolset):')
if ($sceneMatches.Count -ne 1) { throw 'Cannot uniquely discover the official LevelToolset toolset.' }
$sceneToolsetName = $sceneMatches[0].Groups[1].Value
$sceneSchema = Invoke-McpRequest 'tools/call' @{ name = 'describe_toolsets'; arguments = @{ toolset_names = @($sceneToolsetName); include_schemas = $true } }
if (($sceneSchema | ConvertTo-Json -Depth 30) -notmatch 'GetCurrentLevel') { throw 'LevelToolset does not advertise GetCurrentLevel.' }
$currentLevel = Invoke-McpRequest 'tools/call' @{ name = 'call_tool'; arguments = @{ toolset_name = $sceneToolsetName; tool_name = 'GetCurrentLevel'; arguments = @{} } }
$report = [ordered]@{
    checkedAt = (Get-Date -Format o)
    endpoint = $mcpUri
    projectFile = $projectFile
    editorPid = $editor.ProcessId
    officialModule = $officialModule[0].FileName
    server = $init.serverInfo
    protocolVersion = $init.protocolVersion
    tools = @($tools.tools.name)
    toolsets = $toolsets
    sceneSchema = $sceneSchema
    currentLevel = $currentLevel
}
$reportDir = Join-Path $projectRoot 'Saved\UnrealMCP'
New-Item -ItemType Directory -Path $reportDir -Force | Out-Null
$reportPath = Join-Path $reportDir 'official_connection_check.json'
$report | ConvertTo-Json -Depth 50 | Set-Content -LiteralPath $reportPath -Encoding utf8
[pscustomobject]@{ Status = 'PASS'; Server = $init.serverInfo.name; Project = $projectFile; EditorPid = $editor.ProcessId; Tools = $tools.tools.name -join ', '; CurrentLevel = $currentLevel; Report = $reportPath } | ConvertTo-Json -Depth 12
