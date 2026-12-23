[CmdletBinding()]
param([ValidateSet('Update','Verify')][string]$Mode='Verify', [switch]$Import,[switch]$MeshOnly,[switch]$Showdown,[string]$Only='*')
. "$PSScriptRoot/Session.ps1"
$static='EditorToolset.StaticMeshToolset'
$source=Join-Path $PSScriptRoot '../../../../SourceArt/Weapons/Derived/Flight'
$cues=Get-Content (Join-Path $PSScriptRoot '../Cues.json') -Raw|ConvertFrom-Json -AsHashtable
$folder="$rootFX/Shared/Flight"
$master=Get-FxPath "$folder/M_EG_FlightInlay"
$code=(Get-Content "$PSScriptRoot/FlightInlay.ush" -Raw).Replace("`r`n","`n").Trim()
$update=$Mode -eq 'Update'
if ($Import -and !$update){throw 'Import requires Update'}
$editMaster=$update -and !$MeshOnly
if(!(Test-FxAsset $master)) {
    if(!$editMaster){throw 'No master for the flight bodies'}
    Confirm-FxFolder $folder
    $result=Invoke-FxOperation $materials CreateMaterial @{assetName='M_EG_FlightInlay';folderPath=$folder}
    if($result.refPath -cne $master.refPath){throw 'Failed to create inlay'}
}
if($editMaster){Set-FxProperties $master @{ShadingModel='MSM_Unlit';BlendMode='BLEND_Opaque';TwoSided=$false}}
$props=Get-FxProperties $master @('ShadingModel','BlendMode','TwoSided')
if ($props.ShadingModel -cne 'MSM_Unlit' -or $props.BlendMode -cne 'BLEND_Opaque' -or $props.TwoSided) {throw 'Inlay requires closed opaque solids'}
$graph=@(Invoke-FxOperation $materials GetExpressions @{materialOrFunction=$master})
function Get-InlayNode($Class,$X,$Y){
    $type="MaterialExpression$Class"
    $old=@($graph|Where-Object {$_.refPath -like "*:$($type)_*"})
    if($old.Count -eq 1){return $old[0]}
    if(!$editMaster -or $old.Count){throw "Unexpected $type count"}
    Invoke-FxOperation $materials AddExpression @{materialOrFunction=$master;expressionClass=@{refPath="/Script/Engine.$type"};x=$X;y=$Y}
}
$custom=Get-InlayNode 'Custom' -540 -190
$inputs=[ordered]@{UV=Get-InlayNode 'TextureCoordinate' -930 -360;Normal=Get-InlayNode 'PixelNormalWS' -930 -190;Eye=Get-InlayNode 'CameraVectorWS' -930 30}
$inputs.LocalPoint=Get-InlayNode 'LocalPosition' -930 222
$inputs.EyeLocal=Get-InlayNode 'Transform' -710 394
$inputs.Spine=Get-InlayNode 'VectorParameter' -930 570
if ($editMaster) {
    Set-FxProperties $inputs.Spine @{ParameterName='Spine';bUseCustomPrimitiveData=$true;PrimitiveDataIndex=0;DefaultValue=@{r=0.;g=0.;b=0.;a=0.}}
    Set-FxProperties $inputs.EyeLocal @{TransformSourceType='TRANSFORMSOURCE_World';TransformType='TRANSFORM_Local'}
    if ((Invoke-FxOperation $materials ConnectExpressions @{fromExpression=$inputs.Eye;fromOutputName='';toExpression=$inputs.EyeLocal;toInputName=''}) -eq $false){throw 'Missing local view direction'}
    if(((Get-FxProperties $custom 'Inputs').Inputs.inputName -join '|') -cne 'UV|Normal|Eye|LocalPoint|EyeLocal|Spine'){
        Set-FxProperties $custom @{Inputs=@()}
        Set-FxProperties $custom @{Inputs=@($inputs.Keys|ForEach-Object {@{inputName=$_}})}
    }
    Set-FxProperties $custom @{Description='FlightInlay';OutputType='CMOT_Float3';Code=$code}
    foreach ($key in $inputs.Keys){
        $out=if ($key -eq 'Spine'){'RGBA'}else{''}
        if ((Invoke-FxOperation $materials ConnectExpressions @{fromExpression=$inputs[$key];fromOutputName=$out;toExpression=$custom;toInputName=$key}) -eq $false){throw "No $key"}
    }
    if ((Invoke-FxOperation $materials ConnectToOutput @{expression=$custom;outputName='';materialProperty='MP_EmissiveColor'}) -eq $false){throw 'No emission'}
    Invoke-FxOperation $materials Recompile @{materialOrFunction=$master}|Out-Null
}
$axis=Get-FxProperties $inputs.EyeLocal @('TransformSourceType','TransformType')
$cfg=Get-FxProperties $inputs.Spine @('ParameterName','bUseCustomPrimitiveData','PrimitiveDataIndex')
$readAxis=@(Invoke-FxOperation $materials GetExpressionInputs @{materialOrFunction=$master;expression=$inputs.EyeLocal})
if ($axis.TransformSourceType -cne 'TRANSFORMSOURCE_World' -or $axis.TransformType -cne 'TRANSFORM_Local' -or
    $readAxis[0].expression.refPath -cne $inputs.Eye.refPath -or $cfg.ParameterName -cne 'Spine' -or !$cfg.bUseCustomPrimitiveData -or
    $cfg.PrimitiveDataIndex -ne 0) {throw 'Missing prop lighting link'}
$vars=Get-FxProperties $custom @('Code','Inputs','OutputType')
if ($vars.Code.Replace("`r`n","`n").Trim() -cne $code -or $vars.OutputType -cne 'CMOT_Float3' -or $vars.Inputs.Count -ne $inputs.Count){throw 'Stale inlay'}
foreach($entry in $vars.Inputs){
    if ($entry.input.expression.refPath -cne $inputs[$entry.inputName].refPath){throw "Stale pin $($entry.inputName)"}
}
if ((Invoke-FxOperation $materials GetPropertyInput @{material=$master;materialProperty='MP_EmissiveColor'}).expression.refPath -cne $custom.refPath){throw 'No live output'}
$stats=Invoke-FxOperation $materials GetStatistics @{material=$master}
if ($stats.num_pixel_shader_instructions -le 0){throw 'Shader compilation failed'}
if ($editMaster){Save-FxPackage $master}
"$Mode Inlay $($stats.num_pixel_shader_instructions) PS"
$specs=Get-Content "$PSScriptRoot/Flight.json" -Raw|ConvertFrom-Json -AsHashtable
if ($Showdown){
    $specs=Get-Content "$PSScriptRoot/ShowdownMeshes.json" -Raw|ConvertFrom-Json -AsHashtable
    $refs=(Get-Content "$PSScriptRoot/../../Campaign/DA_GameConfig_Default.json" -Raw|ConvertFrom-Json -AsHashtable).SceneAssets
    $folder="$rootFX/Shared/Showdown"
    if($update){Confirm-FxFolder $folder}
    if($specs.Count -ne 2){throw 'Two master releases required'}
}
$found=@{}
$keys=if ($Showdown) {$specs.Keys} else {$cues.Keys | Where-Object {$cues[$_].appearance.origin -ceq 'Flight'}|ForEach-Object {$_.Substring(12)}}
foreach($key in $keys){
    if (!($Only.Split(',')|Where-Object {$key -like $_})){continue}
    if(!$specs.ContainsKey($key)){throw "Missing geometry for $key"}
    $spec=$specs[$key]
    $name=$spec.name
    $mesh=Get-FxPath "$folder/$name"
    if ($Showdown){
        $expected=if ($key -ceq 'Showdown.Crystal'){'SM_Flight_RoseLyre'}elseif($key -ceq 'Showdown.Corruption'){'SM_Flight_VoidMandible'}else{throw "Unknown master $key"}
        if($name -cne $expected -or $refs[$name].refPath -cne $mesh.refPath){throw "Bad master assignment $key"}
    }else{
        $look=$cues["GameplayCue.$key"].appearance
        if($look.flightMesh.refPath -cne $mesh.refPath -or $spec.flat -ne $look.bSpinInPlane -or
           $spec.spin -ne $look.spinDegreesPerSecond){throw "Bad assignment $key"}
    }
    if ($found[$name] -or $name -cnotmatch '^SM_Flight_[A-Za-z]+$'){throw "Invalid prop $key"}
    $found[$name]=$true
    if ($Import) {
        $fbx=(Resolve-Path "$source/$name.fbx").Path
        if ((Get-FileHash $fbx).Hash -ne $spec.sha256){throw "Changed source: $name"}
        if ((Test-FxAsset $mesh) -and (Invoke-FxOperation $assets IsDirty @{assetPath=$mesh.refPath})){throw "Unsaved $name"}
        $argsMap=@{folderPath=$folder;assetName=$name;sourceFile=$fbx;bImportMaterials=$false;bImportTextures=$false
            bImportCollision=$false;bRecomputeNormals=$false;bCombineMeshes=$true;bReplaceExisting=$true;bSave=$false}
        $new=Invoke-FxOperation $static ImportFile $argsMap
        if ($new.refPath -cne $mesh.refPath){throw "Failed to import $name"}
    }
    # These are small, always-moving props. Keep all authored cuts in LOD0.
    if ($update -and (Invoke-FxOperation $static IsNaniteMesh @{mesh=$mesh})){
        Invoke-FxOperation $static SetNaniteEnabled @{mesh=$mesh;bEnabled=$false}|Out-Null
    }
    if ((Get-FxProperties $mesh 'NaniteSettings').NaniteSettings.bEnabled){throw "Unexpected Nanite $key"}
    $n=Invoke-FxOperation $static GetTriangleCount @{mesh=$mesh}
    $box=Invoke-FxOperation $static GetBounds @{mesh=$mesh}
    $slots=@(Invoke-FxOperation $static GetMaterialSlots @{mesh=$mesh})
    if ($n -ne $spec.triangles -or $n -lt 40 -or !$box.isValid -or $slots.Count -ne 1 -or $slots[0] -cne 'Inlay'){
        throw "Malformed geometry: $key $n"
    }
    $slot=@{mesh=$mesh;slotName='Inlay'}
    if ($update -and (Invoke-FxOperation $static SetMaterial ($slot+@{material=$master})) -eq $false){throw "Bind $name"}
    if ((Invoke-FxOperation $static GetMaterial $slot).refPath -cne $master.refPath){throw "Surface $name"}
    for($j=0;$j -lt 3;$j++){
        $dim=@('x','y','z')[$j]
        $size=$box.max[$dim]-$box.min[$dim]
        if ([Math]::Abs($size-$spec.dimensions[$j]) -gt .12 -or $size -lt 10){throw "Scale/axis $key.$dim = $size"}
    }
    if($update){ Save-FxPackage $mesh }
    "$Mode $key $name $n tris"
}
if(!$found.Count -or ($Only -eq '*' -and $found.Count -ne $specs.Count)){throw 'Incomplete flight manifest'}
"Bodies $($found.Count)"
