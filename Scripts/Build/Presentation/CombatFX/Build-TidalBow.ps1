[CmdletBinding()]
param([ValidateSet('Verify','Update')][string]$Mode='Verify',[switch]$Rebake)
. "$PSScriptRoot/Build-Materials.ps1" -Mode $Mode -Only 'TidalBow'
$name='TidalBow'
$folder="$rootFX/Characters/Elysia/Combat20261219"
$master=Get-FxPath "$folder/M_EG_TidalBow"
$field=Get-FxPath "$folder/T_EG_TidalField"
$source='/Game/Assets/Characters/ElysiaHerrscherOfHuman/Combat20261101/HumanCharge20261107'
$paint=Get-FxPath "$source/Textures/T_IceBow_SourceColor"
$mesh=Get-FxPath "$source/Meshes/SK_C2_IceBow_TwoUV"
$texScope='EditorToolset.TextureToolset'
$slots=@(Invoke-FxOperation 'EditorToolset.SkeletalMeshToolset' GetMaterialSlots @{mesh=$mesh})
if($slots.Count -ne 1 -or $slots[0] -cne 'Avatar_Elysia_C2_Material_IceBow'){throw 'Bow slot layout has changed'}
$raw=(Resolve-Path "$PSScriptRoot/../../../../SourceArt/Weapons/Derived/T_EG_TidalField.png").Path
if((Get-FileHash $raw).Hash -ne 'd098afbcb7809bcd1fac495522cf010542b89123297e4d12f87d53b1d43df8ba'){throw 'Field source changed'}
if(!(Test-FxAsset $field) -or $Rebake) {
    if(!$update){throw 'Missing baked bow field'}
    Confirm-FxFolder $folder
    $loaded=Invoke-FxOperation $texScope ImportFile @{folderPath=$folder;assetName='T_EG_TidalField';sourceFile=$raw;bReplaceExisting=[bool]$Rebake;bSave=$false}
    if($loaded.refPath -cne $field.refPath){throw ('Unexpected field asset '+($loaded|ConvertTo-Json -Depth 5 -Compress))}
}
$flags=@{SRGB=$false;CompressionSettings='TC_BC7';AddressX='TA_Clamp';AddressY='TA_Clamp';MaxTextureSize=512}
if($update){Set-FxProperties $field $flags}
$actual=Get-FxProperties $field @($flags.Keys)
foreach($k in $flags.Keys){if($flags[$k] -cne $actual[$k]){throw "Field $k"}}
$size=Invoke-FxOperation $texScope GetSize @{texture=$field}
if($size.x -ne 512 -or $size.y -ne 512){throw 'Incorrect field size'}
if ($update){Save-FxPackage $field}
if (!(Test-FxAsset $master)) {
    if (!$update){throw 'Missing glass bow'}
    $created=Invoke-FxOperation $materials CreateMaterial @{assetName='M_EG_TidalBow';folderPath=$folder}
    if ($created.refPath -cne $master.refPath) {throw 'Unexpected surface package'}
}
$surface=@{ShadingModel='MSM_Unlit';BlendMode='BLEND_Translucent';TwoSided=$true;bUsedWithSkeletalMesh=$true}
if($update){Set-FxProperties $master $surface; Set-FxProperties $master @{bEnableResponsiveAA=$true}}
$surface.bEnableResponsiveAA=$true
$actual=Get-FxProperties $master @($surface.Keys)
foreach ($k in $surface.Keys) {if ($surface[$k] -cne $actual[$k]){throw "TidalBow property $k"}}
$graph=@(Invoke-FxOperation $materials GetExpressions @{materialOrFunction=$master})
$seen=@{}
$channels=[ordered]@{}
foreach($i in 0,1) {
    $sample=Add-FxNode TextureSampleParameter2D -1350 (-940 + 452*$i)
    $prop=@{Texture=@($paint,$field)[$i];ParameterName=@('Pearl','TidalField')[$i]
            ConstCoordinate=$i;MipValueMode=@('TMVM_None','TMVM_MipBias')[$i]
            SamplerType=@('SAMPLERTYPE_Color','SAMPLERTYPE_LinearColor')[$i]}
    if($update){Set-FxProperties $sample $prop}
    if($i -eq 1) {
        if($update){Set-FxProperties $sample @{ConstMipValue=-1}}
        $prop['ConstMipValue']=-1
    }
    $actual=Get-FxProperties $sample @($prop.Keys)
    if($actual.Texture.refPath -cne $prop.Texture.refPath){throw "Incorrect map $i"}
    foreach($k in $prop.Keys){
        if($k -eq 'Texture'){continue}
        if($actual[$k] -cne $prop[$k]){throw "Lost map property $i $k"}
    }
    $channels[@('Paint','Field')[$i]]=$sample
}
$channels.Eye=Add-FxNode CameraVectorWS -1350 -20
$channels.Normal=Add-FxNode PixelNormalWS -1350 170
$channels.Clock=Add-FxNode Time -1350 360
$node=Add-FxNode Custom -780 -150
Set-FxShader $node "$PSScriptRoot/TidalBow.ush" 'CMOT_Float4' $channels
$rgb=Add-FxNode ComponentMask -270 -180
$alpha=Add-FxNode ComponentMask -270 120
if($update) {
    Set-FxProperties $rgb @{R=$true;G=$true;B=$true;A=$false}
    Set-FxProperties $alpha @{R=$false;G=$false;B=$false;A=$true}
    Connect-FxNodes $node '' $rgb ''
    Connect-FxNodes $node '' $alpha ''
}
Set-FxOutput $rgb MP_EmissiveColor
Set-FxOutput $alpha MP_Opacity
if ($update){
    Invoke-FxOperation $materials LayoutExpressions @{materialOrFunction=$master}|Out-Null
    Invoke-FxOperation $materials Recompile @{materialOrFunction=$master}|Out-Null
}
$stats=Invoke-FxOperation $materials GetStatistics @{material=$master}
if ($stats.num_pixel_shader_instructions -le 0 -or $stats.num_pixel_texture_samples -lt 2 -or $stats.num_uv_scalars -lt 4) {throw 'Lost UV channels'}
if ($update) {Save-FxPackage $master}
Write-Output "$Mode TidalBow $($seen.Count) expressions $($stats|ConvertTo-Json -Compress)"
