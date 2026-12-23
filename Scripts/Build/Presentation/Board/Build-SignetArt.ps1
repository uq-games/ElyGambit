[CmdletBinding()]
param([ValidateSet('Verify','Update')][string]$Mode='Verify')
. "$PSScriptRoot/../CombatFX/Session.ps1"
$update=$Mode -eq 'Update'
$folder='/Game/Assets/UI/Textures/StigmataSelectionC20261105'
function Save-SignetResource($Obj) {
    if (!$Obj.refPath.StartsWith($folder+'/')) {throw "Unexpected selection resource"}
    if ((Invoke-FxOperation $assets SaveAsset @{assetPath=$Obj.refPath}) -eq $false){throw "Save $($Obj.refPath)"}
}
# Both white-on-black prints stay fully opaque in the source. Use additive materials.
# Shared runtime caps live in the same plan as the texture verification pass.
$budget=Get-Content "$PSScriptRoot/../../../Optimization/ReleaseTextures.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$limits=[ordered]@{SelectedCorners=$null;SelectedMarker=$null;ProgressRing=256;ProgressRingLightV2=256;SelectionLightLine=512}
foreach ($key in @('SelectedCorners','SelectedMarker')) {
    $item=$budget["$folder/T_StigmaC_$key"]
    if ($item.usage -ne 'ui' -or $item.sampling -ne 'minified' -or [int]$item.limit -le 0) {
        throw "Invalid selection texture budget for $key"
    }
    $limits[$key]=[int]$item.limit
}
foreach($key in $limits.Keys) {
    $t=Get-FxPath "$folder/T_StigmaC_$key"
    if (!(Test-FxAsset $t)){throw "No image $key"}
    $want=@{CompressionSettings='TC_BC7';MaxTextureSize=$limits[$key];SRGB=$true;CompressionNoAlpha=$false}
    if ($update) { Set-FxProperties $t $want }
    $actual=Get-FxProperties $t @($want.Keys)
    foreach($k in $want.Keys){if($actual[$k] -cne $want[$k]){throw "Wrong $key $k"}}
    if ($update) {Save-SignetResource $t}
    Write-Output "$Mode $key BC7 $($want.MaxTextureSize)"
}
foreach($name in 'StigmaPortraitClean','StigmaC_ProgressReveal'){
    $master=Get-FxPath "$folder/M_UI_$name"
    $graph=@(Invoke-FxOperation $materials GetExpressions @{materialOrFunction=$master})
    $old=Get-FxProperties $master @('MaterialDomain','BlendMode')
    if ($old.MaterialDomain -cne 'MD_UI') {throw 'Wrong domain'}
    $jobs=@{'Color,Alpha'='Silhouette';'UV,Crop'='PortraitCrop'}
    if ($name -eq 'StigmaC_ProgressReveal'){
        if($old.BlendMode -cne 'BLEND_Additive'){throw 'Ring needs additive blend'}
        $jobs=@{'UV,Progress,A'='Reveal'}
        $param=$graph|Where-Object {$_.refPath -like '*:MaterialExpressionScalarParameter_*'}
        if ((Get-FxProperties $param @('ParameterName')).ParameterName -cne 'Progress'){throw 'Expected Progress parameter'}
        $texture=$graph|Where-Object {$_.refPath -like '*:MaterialExpressionTextureSampleParameter2D_*'}
        if ((Get-FxProperties $texture @('Texture')).Texture.refPath -cne
          (Get-FxPath "$folder/T_StigmaC_ProgressRingLightV2").refPath){throw 'Missing ring texture'}
    }
    foreach($node in $graph){
        if ($node.refPath -notlike '*:MaterialExpressionCustom_*'){continue}
        $pins=(Get-FxProperties $node @('Inputs')).Inputs
        $signature=$pins.inputName -join ','
        if (!$jobs.Contains($signature)){continue}
        $file=$jobs[$signature]
        $shader=(Get-Content "$PSScriptRoot/$file.ush" -Raw -Encoding utf8).Replace([string][char]13,'').Trim()
        if (!$shader) {throw "Empty $file"}
        if ($update) { Set-FxProperties $node @{Code=$shader} }
        $live=Get-FxProperties $node @('Code','Inputs','OutputType')
        if ($live.Code.Replace([string][char]13,'').Trim() -cne $shader -or $live.OutputType -cne 'CMOT_Float1' -or
            ($live.Inputs.inputName -join ',') -cne $signature) {throw "Wrong shader $name $file"}
        foreach($pin in $live.Inputs){if(!$pin.input.expression.refPath){throw "Missing $file $($pin.inputName)"}}
        $jobs.Remove($signature)
        Write-Output "$Mode $file $signature"
    }
    if ($jobs.Count) {throw "Missing expression $name $($jobs.Keys)"}
    if ($update){
        Invoke-FxOperation $materials Recompile @{materialOrFunction=$master}|Out-Null
        Save-SignetResource $master
    }
}
