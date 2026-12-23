# Apply import build settings through the project's official UE MCP server. Source pixels stay unchanged.
[CmdletBinding()]
param(
    [ValidateSet('Verify','Update','Inspect')][string]$Mode='Verify',
    [ValidateRange(1024,65535)][int]$McpPort=8000,
    [string]$Only='*',
    [string]$Report
)
$ErrorActionPreference='Stop'
$plan=Get-Content "$PSScriptRoot/ReleaseTextures.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
. "$PSScriptRoot/Invoke-UnrealMcp.ps1" -Action List -McpPort $McpPort | Out-Null
$object='EditorToolset.ObjectToolset'
$asset='EditorToolset.AssetToolset'
$texture='EditorToolset.TextureToolset'
$scopes=@($object,$asset,$texture)
foreach ($full in $scopes) {
    if ($sets.content.text -notlike "*$full*") { throw "Missing toolset $full" }
}
$description=Invoke-Rpc 'tools/call' @{name='describe_toolsets';arguments=@{toolset_names=$scopes;include_schemas=$true}}
$catalog=($description.content[0].text|ConvertFrom-Json -Depth 90).toolsets
function Invoke-TextureOperation([string]$Scope,[string]$Op,[hashtable]$Fields) {
    if ("$Scope.$Op" -notin $catalog.$Scope.tools.name) {throw "Missing $Scope.$Op"}
    $reply=Invoke-Rpc 'tools/call' @{name='call_tool';arguments=@{toolset_name=$Scope;tool_name=$Op;arguments=$Fields}}
    if ($reply.content[0].text) {($reply.content[0].text|ConvertFrom-Json -AsHashtable -Depth 80).returnValue}
}
$properties=@('MaxTextureSize','NeverStream','CompressionSettings','MipGenSettings','PowerOfTwoMode',
    'ResizeDuringBuildX','ResizeDuringBuildY','LODGroup','SRGB','Filter','CompressionNoAlpha','LODBias')
function Read-TextureFields($Instance) {
    Invoke-TextureOperation $object GetProperties @{instance=$Instance;properties=$properties}|ConvertFrom-Json -AsHashtable
}
function Read-TextureExtent($Instance,[int]$Cap=65536,[string]$RebuildMips='') {
    $timeout=(Get-Date).AddSeconds(45)
    do {
        $size=Invoke-TextureOperation $texture GetSize @{texture=$Instance}
        # A texture compiling asynchronously has a temporary 32x32 placeholder.
        $major=[Math]::Max([int]$size.x,[int]$size.y)
        if ($major -gt 32 -and $major -le $Cap) {return $size}
        if ($major -eq 0 -and $RebuildMips) {
            # An intermediate build triggered by a change to the resize mode can remain empty.
            # Rebuild once after both dimensions exist. Never save a placeholder resource.
            Write-TextureFields $Instance @{MipGenSettings='TMGS_Sharpen1'}
            Start-Sleep -Milliseconds 650
            Write-TextureFields $Instance @{MipGenSettings=$RebuildMips}
            $RebuildMips=''
        }
        Start-Sleep -Milliseconds 300
    } while ((Get-Date) -lt $timeout)
    throw "No ready resource within $Cap for $($Instance.refPath). Last extent $major."
}
function Write-TextureFields($Instance,$Fields) {
    Invoke-TextureOperation $object SetProperties @{instance=$Instance;values=($Fields|ConvertTo-Json -Compress)}|Out-Null
}
function Confirm-TextureFields($Actual,$Expected,$Path) {
    foreach ($key in $Expected.Keys) {
        if (!$Actual.Contains($key) -or $Expected[$key] -cne $Actual[$key]) {
            throw "$Path $key required $($Expected[$key]) actual $($Actual[$key])"
        }
    }
}
if ($Report -and (Test-Path -LiteralPath $Report)) { throw "Use a new report location. $Report" }
$number=0
foreach ($path in $plan.Keys) {
    if (!($Only.Split(',') | Where-Object {$path -like $_})) {continue}
    $job=$plan[$path]
    $cap=[int]$job.limit
    $id=@{refPath=$path+'.'+($path.Split('/')[-1])}
    $before=Read-TextureFields $id
    $from=Read-TextureExtent $id
    $expected=@{MaxTextureSize=$cap;NeverStream=$false}
    if ($job.usage -ne 'vfx') {
        # Round only to a BC block. Padding to a square would break existing UVs.
        $factor=[Math]::Min(1.0, $cap/[Math]::Max([int]$from.x,[int]$from.y))
        $expected.PowerOfTwoMode='ResizeToSpecificResolution'
        $expected.ResizeDuringBuildX=[Math]::Max(4,[int](4*[Math]::Round($from.x*$factor/4)))
        $expected.ResizeDuringBuildY=[Math]::Max(4,[int](4*[Math]::Round($from.y*$factor/4)))
        $expected.CompressionSettings='TC_BC7'
        if ($job.sampling -eq 'screen') {
            # Direct Slate artwork. Keep a single BC7 level to avoid a second downsample in the UI shader.
            $expected.MipGenSettings='TMGS_NoMipmaps'
            $expected.Filter='TF_Bilinear'
        } elseif ($job.sampling -eq 'minified') {
            # Card art and high-contrast icons can appear at less than 1/5 of their built dimensions.
            $expected.MipGenSettings='TMGS_Sharpen4'
            $expected.Filter='TF_Trilinear'
        } elseif ($job.sampling) {
            throw "Unknown sampling policy $($job.sampling) for $path"
        } else {
            $expected.MipGenSettings='TMGS_Sharpen2'
        }
    }
    $changed=$false
    $after=$before
    $to=$from
    if ($Mode -eq 'Update') {
        $change=@{}
        foreach ($key in $expected.Keys) {
            if ($before[$key] -cne $expected[$key]) {$change[$key]=$expected[$key]}
        }
        if ($change.Count) {
            if ($change.ContainsKey('PowerOfTwoMode')) {
                # ResizeDuringBuild depends on an EditCondition evaluated before a batch.
                Write-TextureFields $id @{PowerOfTwoMode=$change.PowerOfTwoMode}
                $change.Remove('PowerOfTwoMode')
            }
            if ($change.Count) {Write-TextureFields $id $change}
            $to=Read-TextureExtent $id $cap $expected.MipGenSettings
            $after=Read-TextureFields $id
            $changed=$true
        }
    }
    if ($Mode -ne 'Inspect') {
        Confirm-TextureFields $after $expected $path
        if ($to.x -gt $cap -or $to.y -gt $cap -or ($job.usage -ne 'vfx' -and
            ($to.x -ne $expected.ResizeDuringBuildX -or $to.y -ne $expected.ResizeDuringBuildY))) {
            throw "Built dimensions on $path were $($to.x)x$($to.y)"
        }
        if ($after.SRGB -ne $before.SRGB -or $after.CompressionNoAlpha -ne $before.CompressionNoAlpha) {
            throw "Color or alpha semantics changed on $path"
        }
        if ($changed) {
            $package=Join-Path $projectRoot (('Content/'+$path.Substring(6))+'.uasset')
            $priorHash=(Get-FileHash -LiteralPath $package).Hash
            # SaveAsset has a void result on the 5.9 EditorToolset. Verify the disk write.
            $saved=Invoke-TextureOperation $asset SaveAsset @{assetPath=$path}
            if ($saved -eq $false -or $priorHash -eq (Get-FileHash -LiteralPath $package).Hash) {
                throw "Save failed $path"
            }
        }
    }
    $number++
    $row=[ordered]@{path=$path;usage=$job.usage;changed=$changed;before=$before;from=$from;after=$after;to=$to}
    if ($Report) {$row|ConvertTo-Json -Depth 10 -Compress|Add-Content -LiteralPath $Report -Encoding utf8}
    Write-Output "$number $path $($from.x)x$($from.y) -> $($to.x)x$($to.y) changed=$changed"
}
if (!$number) {throw "No textures matched $Only"}
Write-Output "Total $number"
