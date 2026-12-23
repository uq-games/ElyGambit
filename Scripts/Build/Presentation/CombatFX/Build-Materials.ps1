[CmdletBinding()]
param([ValidateSet('Verify','Update')][string]$Mode='Verify',
      [string]$Only='*',
      [ValidateSet('Combat','Showdown','Signets')][string]$Collection='Combat')
. "$PSScriptRoot/Session.ps1"
$update=$Mode -eq 'Update'

. "$PSScriptRoot/ShaderGraph.ps1"
$masterList=@('Prism','Motes','Conductor','Veil','StarSea')
if ($Collection -eq 'Showdown') {
    $masterList=@('Crest')
    $shared="$rootFX/Shared/Showdown"
}
if ($Collection -eq 'Signets') {
    $masterList=@('Engrave','Silk','Inclusion','Jewel')
    $shared="$rootFX/Shared/Signets"
}
foreach ($name in $masterList) {
    if (!($Only.Split(',') | Where-Object {$name -like $_})) {continue}
    $master=Get-FxPath "$shared/M_EG_$name"
    if (!(Test-FxAsset $master)) {
        if (!$update){throw "Missing master $name"}
        Confirm-FxFolder $shared
        $asset=Invoke-FxOperation $materials CreateMaterial @{assetName="M_EG_$name";folderPath=$shared}
        if ($asset.refPath -cne $master.refPath) { throw "Created $($asset.refPath)" }
    }
    $usage=switch ($name) {'Conductor' {'bUsedWithNiagaraRibbons'} 'Veil' {'bUsedWithNiagaraMeshParticles'} 'Jewel' {'bUsedWithNiagaraMeshParticles'} default {'bUsedWithNiagaraSprites'}}
    $options=@{ShadingModel='MSM_Unlit';BlendMode='BLEND_Translucent';TwoSided=($name -notin 'Veil','Jewel')}
    $options[$usage]=$true
    if($update) {
        Set-FxProperties $master $options
        Set-FxProperties $master @{bEnableResponsiveAA=$true}
    }
    $options.bEnableResponsiveAA=$true
    $actual=Get-FxProperties $master @($options.Keys)
    foreach($prop in $options.Keys){if($actual[$prop] -cne $options[$prop]){throw "Mismatched $name $prop $($actual[$prop])"}}
    $graph=@(Invoke-FxOperation $materials GetExpressions @{materialOrFunction=$master})
    $seen=@{}
    $nodes=[ordered]@{UV=Add-FxNode TextureCoordinate -1350 -520;Age=Add-FxNode ParticleRelativeTime -1350 -340}
    if ($Collection -eq 'Signets') { $nodes.Gauge=Add-FxNode ParticleColor -1350 -760 }
    if ($name -in 'Motes','Inclusion') { $nodes.Seed=Add-FxNode ParticleRandom -1350 -170 }
    if ($name -in 'Veil','Jewel') { $nodes.Eye=Add-FxNode CameraVectorWS -1350 -160; $nodes.Normal=Add-FxNode PixelNormalWS -1350 0 }
    if ($name -eq 'StarSea') {
        # Keep the original domain's textures off the common combat sprite shader.
        $ocean='/Game/Assets/Characters/ElysiaHerrscherOfHuman/Combat20261101/HumanOriginRebuild20261107/Textures'
        $ty=-1140
        foreach ($part in 'Cloud','Star','Mask') {
            $source=Get-FxPath "$ocean/T_C2_StarSea_$part"
            if (!(Test-FxAsset $source)) {throw "Missing domain texture $part"}
            $texture=Add-FxNode TextureObject -1350 $ty
            if ($update){ Set-FxProperties $texture @{Texture=$source;SamplerType='SAMPLERTYPE_Color'} }
            $actual=Get-FxProperties $texture @('Texture','SamplerType')
            if($actual.Texture.refPath -cne $source.refPath -or $actual.SamplerType -cne 'SAMPLERTYPE_Color') {
                throw "Unexpected star sea sampler $part"
            }
            $nodes[$part+'Map']=$texture
            $ty+=200
        }
    }
    $base=[ordered]@{Ink=@(1.,.025,.21,1.);Light=@(1.,.63,.87,.92);Design=@(0.,5.,0.,1.);Motion=@(0.,.8,.4,0.)}
    if ($Collection -ne 'Showdown') {
        # One vector per effect instance. Read independently of particle Color / signet state.
        $base.Clarity=@(.55,.40,.5,1.)
    }
    $y=180
    foreach($label in $base.Keys) {
        $v=Add-FxNode VectorParameter -1350 $y
        if($update){Set-FxProperties $v @{ParameterName=$label;DefaultValue=ConvertTo-FxColor $base[$label]}}
        if ((Get-FxProperties $v @('ParameterName')).ParameterName -cne $label) {throw "Missing parameter $label"}
        $nodes[$label]=$v
        $y+=300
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
    if ($name -in 'Prism','Motes','Crest','StarSea') {
        $movement=if ($name -in 'Prism','Crest','StarSea') {[ordered]@{Motion=$nodes.Motion}} else {
            $copy=[ordered]@{}
            foreach ($channel in $nodes.Keys) { if ($channel -ne 'Clarity') { $copy[$channel]=$nodes[$channel] } }
            $copy
        }
        $movement.VertexWS=Add-FxNode WorldPosition -1350 950
        $movement.PivotWS=Add-FxNode ParticlePositionWS -1350 1160
    }
    if($name -in 'Prism','Crest','StarSea') {
        $wpo=Add-FxNode Custom -800 690
        Set-FxShader $wpo "$PSScriptRoot/Elevation.ush" 'CMOT_Float3' $movement
        Set-FxOutput $wpo MP_WorldPositionOffset
    }
    if($name -eq 'Veil') {
        $movement=[ordered]@{Direction=Add-FxNode VertexNormalWS -1350 1440;Age=$nodes.Age;Motion=$nodes.Motion}
        $wpo=Add-FxNode Custom -800 690
        Set-FxShader $wpo "$PSScriptRoot/Expand.ush" 'CMOT_Float3' $movement
        Set-FxOutput $wpo MP_WorldPositionOffset
    }
    if($name -eq 'Motes') {
        $wpo=Add-FxNode Custom -800 690
        Set-FxShader $wpo "$PSScriptRoot/Motion.ush" 'CMOT_Float3' $movement
        Set-FxOutput $wpo MP_WorldPositionOffset
    }
    if ($name -in 'Engrave','Silk','Inclusion') {
        if ($name -eq 'Inclusion') {
            $pins=[ordered]@{Gauge=$nodes.Gauge;Motion=$nodes.Motion;Age=$nodes.Age;Seed=$nodes.Seed}
            $offset='Tumbling'
        } else {
            $pins=[ordered]@{Gauge=$nodes.Gauge;Design=$nodes.Design;Motion=$nodes.Motion;Age=$nodes.Age}
            $offset='Setting'
        }
        $pins.VertexWS=Add-FxNode WorldPosition -1350 950
        $pins.PivotWS=Add-FxNode ParticlePositionWS -1350 1160
        $wpo=Add-FxNode Custom -800 690
        Set-FxShader $wpo "$PSScriptRoot/$offset.ush" 'CMOT_Float3' $pins
        Set-FxOutput $wpo MP_WorldPositionOffset
    }
    if ($update) {
        Invoke-FxOperation $materials LayoutExpressions @{materialOrFunction=$master}|Out-Null
        Invoke-FxOperation $materials Recompile @{materialOrFunction=$master}|Out-Null
    }
    $stats=Invoke-FxOperation $materials GetStatistics @{material=$master}
    if ($stats.num_pixel_shader_instructions -le 0) {throw "No compiled shader $name"}
    if ($update) { Save-FxPackage $master }
    Write-Output "$Mode $name $($seen.Count) expressions $($stats|ConvertTo-Json -Compress)"
}
