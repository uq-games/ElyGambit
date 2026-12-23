[CmdletBinding()]
param([ValidateSet('Verify','Update')][string]$Mode='Verify')
. "$PSScriptRoot/Session.ps1"
# Only the private playing surface is a write target. Preserve both outputs
# of the original diffuse path and keep all environment materials independent.
$level = 'EditorToolset.LevelToolset'
$actors = 'EditorToolset.ActorToolset'
$boardPath = '/Game/Assets/Maps/Gameplay/L_ElysianBoard_7x7'
if ((Invoke-FxOperation $level GetCurrentLevel @{}) -cne $boardPath){throw 'Open the gameplay map first'}
$scene = Get-FxPath $boardPath
$file = '/Game/Assets/Environments/Board/Materials/M_ElysianBoardMuted'
$actor = @(Invoke-FxOperation $level FindActors @{filter=@{name='SM_Stage_Elysion_Boss_Ground';bLoadedOnly=$true}}|
    Where-Object label -eq 'SM_Stage_Elysion_Boss_Ground')
if ($actor.Count -ne 1){throw 'Missing board component'}
$root = Invoke-FxOperation $actors GetRootComponent @{actor=@{refPath=$actor[0].actorPath}}
$binding = Get-FxProperties $root @('StaticMesh','OverrideMaterials')
if ($binding.StaticMesh.refPath -notlike '*.SM_ElysianBoard_Circular7x7_RestoredDetail' -or
    $binding.OverrideMaterials.Count -ne 1 -or
    $binding.OverrideMaterials[0].refPath.Split('.')[-1] -notin 'M_Stage_Elysion_Boss_Ground','M_ElysianBoardMuted'){
    throw 'Unexpected level material'
}
$grid=Invoke-FxOperation $level FindActors @{filter=@{name='ChessBoard';bLoadedOnly=$true}}|Where-Object label -eq 'ChessBoard'
$layout=Get-FxProperties @{refPath=$grid.actorPath} @('Rows','Columns','CellWidth','CellDepth')
$transform=Invoke-FxOperation $actors GetActorTransform @{actor=@{refPath=$grid.actorPath}}
if ($layout.Rows -ne 7 -or $layout.Columns -ne 7 -or [Math]::Abs($layout.CellWidth-499.96054) -gt .01 -or
    [Math]::Abs($layout.CellDepth-500.67874) -gt .01 -or [Math]::Abs($transform.translation.x+6.92953125) -gt .01 -or
    [Math]::Abs($transform.translation.y-3.73640625) -gt .01 -or $transform.rotation.yaw -ne 0) {throw 'Unexpected board frame'}
$master = Get-FxPath $file
$graph = Invoke-FxOperation $materials GetExpressions @{materialOrFunction=$master}
$prop = @{material=$master;materialProperty='MP_BaseColor'}
$light = $graph|Where-Object {$_.refPath -like '*:MaterialExpressionCustom_14'}
$base = (Invoke-FxOperation $materials GetPropertyInput $prop).expression
$tex = $graph | Where-Object {$_.refPath -like '*:MaterialExpressionTextureSample_6'}
$uv = $graph|Where-Object {$_.refPath -like '*:MaterialExpressionWorldPosition_*'}
if (!$uv -and $Mode -eq 'Update'){
    $uv=Invoke-FxOperation $materials AddExpression @{materialOrFunction=$master;expressionClass=@{refPath='/Script/Engine.MaterialExpressionWorldPosition'};x=-1130;y=-350}
}
$glaze = $null
foreach ($expr in ($graph | Where-Object {$_.refPath -like '*:MaterialExpressionCustom_*'})) {
    if ((Get-FxProperties $expr 'Description').Description -ceq 'ElysianPorcelain'){ $glaze = $expr }
}
if (!$tex -or !$uv -or $light.refPath -notlike '*Custom_14' -or ($base.refPath -cne $tex.refPath -and $base.refPath -cne $glaze.refPath)){
    throw 'Unexpected floor graph'
}
$body = (Get-Content "$PSScriptRoot/Porcelain.ush" -Raw).Replace("`r`n","`n").Trim()
if ($Mode -eq 'Update') {
    if (!$glaze) {
        $glaze=Invoke-FxOperation $materials AddExpression @{materialOrFunction=$master;expressionClass=@{refPath='/Script/Engine.MaterialExpressionCustom'};x=-770;y=-470}
    }
    if (((Get-FxProperties $glaze 'Inputs').Inputs.inputName -join '|') -cne 'Albedo|BoardWS'){
        Set-FxProperties $glaze @{Inputs=@()}
        Set-FxProperties $glaze @{Description='ElysianPorcelain';OutputType='CMOT_Float3';Inputs=@(@{inputName='Albedo'},@{inputName='BoardWS'})}
    }
    Set-FxProperties $glaze @{Code=$body}
    foreach($edge in @(@($tex,'RGB',$glaze,'Albedo'),@($uv,'',$glaze,'BoardWS'),@($glaze,'',$light,'Base'))){
        if((Invoke-FxOperation $materials ConnectExpressions @{fromExpression=$edge[0];fromOutputName=$edge[1];toExpression=$edge[2];toInputName=$edge[3]}) -eq $false){
            throw "Bad connection to $($edge[3])"
        }
    }
    if ((Invoke-FxOperation $materials ConnectToOutput @{expression=$glaze;outputName='';materialProperty=$prop.materialProperty}) -eq $false){
        throw 'Bad base color'
    }
    if ((Invoke-FxOperation $materials ConnectToOutput @{expression=$light;outputName='';materialProperty='MP_EmissiveColor'}) -eq $false){
        throw 'Bad ambient light'
    }
    Invoke-FxOperation $materials Recompile @{materialOrFunction=$master}|Out-Null
}
if (!$glaze) {throw 'Floor finish missing'}
$surface=Get-FxProperties $glaze @('Inputs','OutputType','Code')
$linked=(Get-FxProperties $light 'Inputs').Inputs|Where-Object inputName -eq 'Base'
if ($surface.Code.Replace("`r`n","`n").Trim() -cne $body -or $surface.OutputType -cne 'CMOT_Float3' -or
    $surface.Inputs[0].input.expression.refPath -cne $tex.refPath -or $surface.Inputs[1].input.expression.refPath -cne $uv.refPath -or
    $linked.input.expression.refPath -cne $glaze.refPath -or (Invoke-FxOperation $materials GetPropertyInput $prop).expression.refPath -cne $glaze.refPath) {
    throw 'Floor graph or code drift'
}
$stats = Invoke-FxOperation $materials GetStatistics @{material=$master}
if ($stats.num_pixel_shader_instructions -le 0) {throw 'Missing floor shader'}
if ($Mode -eq 'Update' -and (Invoke-FxOperation $assets SaveAsset @{assetPath=$master.refPath}) -eq $false){throw 'Save failed'}
if ((Invoke-FxOperation $materials GetPropertyInput @{material=$master;materialProperty='MP_EmissiveColor'}).expression.refPath -cne $light.refPath){throw 'Bad emissive'}
if ($Mode -eq 'Update' -and $binding.OverrideMaterials[0].refPath -cne $master.refPath) {
    if (Invoke-FxOperation $assets IsDirty @{assetPath=$scene.refPath}){throw 'Level already modified'}
    Set-FxProperties $root @{OverrideMaterials=@($master)}
    if ((Invoke-FxOperation $level SaveCurrentLevel @{}) -eq $false){throw 'Cannot save board override'}
}
if ((Get-FxProperties $root 'OverrideMaterials').OverrideMaterials[0].refPath -cne $master.refPath){throw 'No board override'}
"$Mode $file $($stats.num_pixel_shader_instructions) PS"
