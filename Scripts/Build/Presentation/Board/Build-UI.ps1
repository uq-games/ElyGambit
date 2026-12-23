[CmdletBinding()]
param(
    [ValidateSet('Verify','Update')][string]$Mode='Verify',
    [string]$Only='*'
)
# UI domain. The cartouche samples the existing corner decoration.
. "$PSScriptRoot/../CombatFX/Session.ps1"
. "$PSScriptRoot/../CombatFX/ShaderGraph.ps1"
$update=$Mode -eq 'Update'
$directory='/Game/Assets/UI/Materials'
foreach ($name in 'CorruptionCard','CorruptionPanel','CorruptionFlow','CorruptionArrow','ShowdownPlate','Cartouche') {
    if (!($Only.Split(',') | Where-Object {$name -like $_})) {continue}
    $master=Get-FxPath "$directory/M_UI_$name"
    if (!(Test-FxAsset $master)) {
        if (!$update){throw "Missing UI material $name"}
        $asset=Invoke-FxOperation $materials CreateMaterial @{assetName="M_UI_$name";folderPath=$directory}
        if ($asset.refPath -cne $master.refPath) { throw "Created $($asset.refPath)" }
    }
    $options=@{MaterialDomain='MD_UI';BlendMode='BLEND_Translucent'}
    if ($name -eq 'Cartouche'){$options.BlendMode='BLEND_Additive'}
    if($update){Set-FxProperties $master $options}
    $actual=Get-FxProperties $master @($options.Keys)
    foreach($prop in $options.Keys){if($actual[$prop] -cne $options[$prop]){throw "Mismatched $name $prop"}}
    $graph=@(Invoke-FxOperation $materials GetExpressions @{materialOrFunction=$master})
    $seen=@{}
    $nodes=[ordered]@{UV=Add-FxNode TextureCoordinate -1350 -520; Clock=Add-FxNode Time -1350 -290}
    $v=Add-FxNode VectorParameter -1350 -90
    if($update){Set-FxProperties $v @{ParameterName='State';DefaultValue=ConvertTo-FxColor @(.42,.333,1.,0.)}}
    if ((Get-FxProperties $v @('ParameterName')).ParameterName -cne 'State') {throw "Missing UI state $name"}
    $nodes.State=$v
    if ($name -eq 'Cartouche') {
        $print=Add-FxNode TextureObjectParameter -1350 240
        $source=Get-FxPath '/Game/Assets/UI/Textures/StigmataSelectionC20261105/T_StigmaC_SelectedCorners'
        if ($update) {Set-FxProperties $print @{ParameterName='SelectedCorners';Texture=$source;SamplerType='SAMPLERTYPE_Color'}}
        $live=Get-FxProperties $print @('Texture','ParameterName','SamplerType')
        if ($live.Texture.refPath -cne $source.refPath -or $live.ParameterName -cne 'SelectedCorners' -or
            $live.SamplerType -cne 'SAMPLERTYPE_Color'){throw "Selection print mismatch"}
        $nodes.Corners=$print
    }
    $node=Add-FxNode Custom -800 -280
    Set-FxShader $node "$PSScriptRoot/$name.ush" 'CMOT_Float4' $nodes
    $rgb=Add-FxNode ComponentMask -270 -260
    $alpha=Add-FxNode ComponentMask -270 70
    if ($update) {
        Set-FxProperties $rgb @{R=$true;G=$true;B=$true;A=$false}
        Set-FxProperties $alpha @{R=$false;G=$false;B=$false;A=$true}
        Connect-FxNodes $node '' $rgb ''
        Connect-FxNodes $node '' $alpha ''
    }
    Set-FxOutput $rgb MP_EmissiveColor
    Set-FxOutput $alpha MP_Opacity
    if ($update) {
        Invoke-FxOperation $materials LayoutExpressions @{materialOrFunction=$master}|Out-Null
        Invoke-FxOperation $materials Recompile @{materialOrFunction=$master}|Out-Null
    }
    $stats=Invoke-FxOperation $materials GetStatistics @{material=$master}
    if ($update -and (Invoke-FxOperation $assets SaveAsset @{assetPath=$master.refPath}) -eq $false) {
        throw "Save failed $name"
    }
    Write-Output "$Mode $name $($seen.Count) expressions $($stats|ConvertTo-Json -Compress)"
}
