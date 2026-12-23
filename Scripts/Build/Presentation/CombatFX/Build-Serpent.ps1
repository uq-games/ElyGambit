[CmdletBinding()]
param([ValidateSet('Verify','Update')][string]$Mode='Verify')
# Independent skeletal surface. Shared Niagara parents and source character materials stay intact.
. "$PSScriptRoot/Build-Materials.ps1" -Mode $Mode -Only 'Serpent'
$folder="$rootFX/Characters/Mobius/Combat20261219"
$master=Get-FxPath "$folder/M_EG_Serpent"
$atlas=@('T_BOSS_320_Body_Color_A_Color','T_BOSS_320_Body_Color_B_Color','T_Boss_320_weapon_Color_Color')
$paints=@($atlas |ForEach-Object {Get-FxPath "/Game/Assets/Characters/Mobius/Textures/$_"})
if (!(Test-FxAsset $master)) {
    if (!$update){throw 'Missing serpent surface'}
    Confirm-FxFolder $folder
    $created=Invoke-FxOperation $materials CreateMaterial @{assetName='M_EG_Serpent';folderPath=$folder}
    if ($created.refPath -cne $master.refPath) {throw 'Unexpected surface package'}
}
$surface=@{ShadingModel='MSM_Unlit';BlendMode='BLEND_Translucent';TwoSided=$false;bUsedWithSkeletalMesh=$true}
if($update){Set-FxProperties $master $surface; Set-FxProperties $master @{bEnableResponsiveAA=$true}}
$surface.bEnableResponsiveAA=$true
$actual=Get-FxProperties $master @($surface.Keys)
foreach ($k in $surface.Keys) {if ($surface[$k] -cne $actual[$k]){throw "Serpent property $k"}}
$graph=@(Invoke-FxOperation $materials GetExpressions @{materialOrFunction=$master})
$seen=@{}
$base=Add-FxNode TextureSampleParameter2D -1350 -510
$phase=Add-FxNode ScalarParameter -1350 530
if($update){
    Set-FxProperties $base @{Texture=$paints[0];ParameterName='BaseTexture';SamplerType='SAMPLERTYPE_Color'}
    Set-FxProperties $phase @{DefaultValue=0.;ParameterName='Retract'}
}
$tex=Get-FxProperties $base @('Texture','ParameterName','SamplerType')
if($tex.Texture.refPath -cne $paints[0].refPath -or $tex.ParameterName -cne 'BaseTexture' -or
   $tex.SamplerType -cne 'SAMPLERTYPE_Color'){throw 'Incorrect body texture'}
$progress=Get-FxProperties $phase @('ParameterName','DefaultValue')
if($progress.ParameterName -cne 'Retract' -or $progress.DefaultValue -ne 0.){throw 'Incorrect exit phase'}
$channels=[ordered]@{Paint=$base;Eye=Add-FxNode CameraVectorWS -1350 -40;Normal=Add-FxNode PixelNormalWS -1350 140;
    VertexWS=Add-FxNode WorldPosition -1350 330;Retract=$phase}
$node=Add-FxNode Custom -780 -150
Set-FxShader $node "$PSScriptRoot/Serpent.ush" 'CMOT_Float4' $channels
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
if ($stats.num_pixel_shader_instructions -le 0 -or $stats.num_pixel_texture_samples -le 0) {throw 'No sampled paint in compiled material'}
if ($update) {Save-FxPackage $master}
for($i=0;$i -lt $atlas.Length;$i++){
    $miName="MI_EG_Serpent_$i"
    $mi=Get-FxPath "$folder/$miName"
    if (!(Test-FxAsset $mi)) {
        if(!$update){throw "$miName missing"}
        $result=Invoke-FxOperation $instances Create @{folderPath=$folder;assetName=$miName;parent=$master}
        if ($result.refPath -cne $mi.refPath) {throw "Wrong package for $miName"}
    }
    if ((Get-FxProperties $mi @('Parent')).Parent.refPath -cne $master.refPath) {throw "Parent mismatch $miName"}
    $source=Get-FxPath ("/Game/Assets/Characters/Mobius/Materials/MI_BOSS_320_Material_"+@('Body_01','Body_02','Weapon')[$i])
    $original=Invoke-FxOperation $instances GetTextureParameter @{instance=$source;name='BaseTexture'}
    if ($original.refPath -cne $paints[$i].refPath){throw "Source differs from atlas $i"}
    $pin=@{instance=$mi;name='BaseTexture'}
    if ($update){Invoke-FxOperation $instances SetTextureParameter ($pin+@{value=$paints[$i]})|Out-Null}
    $result=Invoke-FxOperation $instances GetTextureParameter $pin
    if($result.refPath -cne $paints[$i].refPath){throw "$miName lost its atlas"}
    if ($update){Save-FxPackage $mi}
    Write-Output "$Mode $miName $($result.refPath)"
}
Write-Output "$Mode Serpent $($seen.Count) expressions $($stats|ConvertTo-Json -Compress)"

