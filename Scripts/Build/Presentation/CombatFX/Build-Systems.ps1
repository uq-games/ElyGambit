[CmdletBinding()]
param([ValidateSet('Verify','Update')][string]$Mode='Verify',
      [string]$Only='*',
      [string]$Plan="$PSScriptRoot/Systems.json",
      [switch]$RebuildEmitters,
      [ValidateSet('Combat','Showdown','Signets')][string]$Collection='Combat',
      [string[]]$RefreshAxes=@())
. "$PSScriptRoot/Session.ps1"
$update=$Mode -eq 'Update'
$profiles=Get-Content "$PSScriptRoot/Readability.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$manifest=Get-Content $Plan -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable -Depth 50
if (!$update -and ($RefreshAxes.Count -or $RebuildEmitters)) {throw 'Rebuild and refresh require Update mode'}
if ($RefreshAxes.Count -and $RebuildEmitters) {throw 'Refresh is a targeted repair on existing emitters'}
$refreshSystems=@{}
foreach ($name in $RefreshAxes) {
    $split=$name.LastIndexOf('.')
    if ($split -le 0) {throw "Expected a system key and a layer name: $name"}
    $key=$name.Substring(0,$split)
    $part=$name.Substring($split+1)
    $refreshSystems[$key]=$true
    $match=@($manifest[$key].layers | Where-Object {$_.name -ceq $part -and ($_.flight -or $_.floor -or $Collection -eq 'Signets')})
    if ($match.Count -ne 1 -or !($Only.Split(',') | Where-Object {$key -like $_})) {
        throw "Unknown, unaligned or unselected layer: $name"
    }
}
# During an axis repair treat all other inputs, including material instances, as read-only.
$update=$update -and !$RefreshAxes.Count
$vector=@{refPath='/Script/CoreUObject.Vector3f'}
$enamel=@{refPath='/Script/CoreUObject.LinearColor'}
$paint=@{r=.76;g=.48;b=.25;a=1.}
$etching=$Collection -eq 'Signets'
$metals=@('Engrave','Silk','Inclusion','Jewel')
$templates=@{Engrave='SingleLoopingParticle';Silk='SingleLoopingParticle';Jewel='SingleLoopingParticle';Inclusion='SimpleSpriteBurst';StarSea='SingleLoopingParticle';Prism='SingleLoopingParticle';Crest='SingleLoopingParticle';Motes='SimpleSpriteBurst';Conductor='DynamicBeam';Veil='SingleLoopingParticle'}
function Get-FxNumber($Number,[string]$Type='NiagaraFloat') {
    @{struct=@{refPath="/Script/Niagara.$Type"};value=@{value=$Number}}
}
function Get-FxEnum([string]$Type,[int]$Number,[string]$Label) {
    @{struct=@{refPath='/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum'};value=@{
        enum=Get-FxPath "/Niagara/Enums/$Type";enumName="$($Type)::NewEnumerator$Number";displayName=$Label}}
}
function Get-FxVectorLink([string]$Name) {
    @{struct=@{refPath='/Script/NiagaraEditor.NiagaraExt_StackInputData_Linked'};value=@{linkedVariable=@{
      name=$Name;type=@{classStructOrEnum=$vector;bIsStatic=$false}}}}
}
function Test-FxInput($Observed,$Expected) {
    if ($Observed.struct.refPath -cne $Expected.struct.refPath) {return $false}
    $x=$Expected.value
    $y=$Observed.value
    if ($Expected.struct.refPath -ceq $vector.refPath) {
        foreach($component in 'x','y','z'){
            if ($null -eq $y[$component] -or [math]::Abs($y[$component] - $x[$component]) -gt .0001){return $false}
        }
        return $true
    }
    if ($Expected.struct.refPath -ceq $enamel.refPath) {
        foreach($c in 'r','g','b','a'){
            if ($null -eq $y[$c] -or [math]::Abs($y[$c] - $x[$c]) -gt .0001){return $false}
        }
        return $true
    }
    if ($x.enumName) { return $y.enumName -ceq $x.enumName }
    if ($x.linkedVariable) {return ($x.linkedVariable.name -ceq $y.linkedVariable.name -and
        $x.linkedVariable.type.classStructOrEnum.refPath -ceq $y.linkedVariable.type.classStructOrEnum.refPath)}
    return ($null -ne $y.value -and [math]::Abs([double]$x.value - [double]$y.value) -lt .0001)
}
function Set-FxStackField([string]$Stack,[string]$Module,[string]$Name,$Expected) {
    $key="$Module/$Name"
    $observed=$values[$key]
    if(Test-FxInput $observed $Expected){return}
    if ($update) {
        $pin=$emitter+@{scriptName=$Stack;moduleName=$Module;inputNameStack=@($Name)}
        $observed=Invoke-FxOperation $systems SetStackInputData @{stackInputRef=$pin;inputData=$Expected}
    }
    if(!(Test-FxInput $observed $Expected)) {
        throw "$assetName $($emitter.emitterName) $key mismatch. Got $($observed|ConvertTo-Json -Depth 10 -Compress)"
    }
}
function Get-FxInstance($Layer) {
    $miName='MI_'+$assetName.Substring(3)+'_'+$Layer.name
    $library=$shared
    if ($etching) {
        if($Layer.material -cnotin $metals -or $Layer.name -cnotmatch '^[A-Za-z][A-Za-z0-9]+$'){throw "Invalid signet layer"}
        $library="$rootFX/Shared/Signets"
    } elseif ($Layer.material -in $metals) {throw "Reserved signet material"}
    if ($Layer.material -eq 'Crest'){
        if($Collection -ne 'Showdown'){throw 'The duel master belongs to the showdown'}
        $library="$rootFX/Shared/Showdown"
    }
    $base=Get-FxPath "$library/M_EG_$($Layer.material)"
    $mi=Get-FxPath "$folder/$miName"
    if (!(Test-FxAsset $mi)) {
        if(!$update){throw "Instance missing $miName"}
        $result=Invoke-FxOperation $instances Create @{folderPath=$folder;assetName=$miName;parent=$base}
        if ($result.refPath -cne $mi.refPath) {throw "Wrong instance $miName"}
    }
    # Migrate just the domain floor from the previous combat-ring master.
    if ($update -and $entry -ceq 'Human.StarSea' -and $Layer.name -ceq 'FloorStarmap' -and
        $Layer.material -ceq 'StarSea' -and (Get-FxProperties $mi @('Parent')).Parent.refPath -ceq
        (Get-FxPath "$shared/M_EG_Prism").refPath) {
        Invoke-FxOperation $instances SetParent @{instance=$mi;parent=$base}|Out-Null
    }
    if ((Get-FxProperties $mi @('Parent')).Parent.refPath -cne $base.refPath) {throw "Parent mismatch $miName"}
    $vectors=[ordered]@{Ink=$Layer.ink;Light=$Layer.light;Design=$Layer.design;Motion=$Layer.motion}
    if ($Collection -ne 'Showdown') {
        $profile=$profiles[$spec.profile]
        $weight=if ($Layer.Contains('emphasis')) { [double]$Layer.emphasis } else { 1.0 }
        if (!$profile -or $weight -le 0 -or $weight -gt 1) {throw "Invalid intensity for $miName"}
        $vectors.Clarity=@($profile.saturation,$profile.emission,$profile.coverage,$weight)
    }
    foreach($name in $vectors.Keys){
        $arg=@{instance=$mi;name=$name}
        $expected=ConvertTo-FxColor $vectors[$name]
        $value=Invoke-FxOperation $instances GetVectorParameter $arg
        if ($update) {
            foreach ($c in 'r','g','b','a') {
                if ($null -eq $value -or $null -eq $value[$c] -or [math]::Abs($expected[$c]-$value[$c]) -gt .0001) {
                    Invoke-FxOperation $instances SetVectorParameter ($arg+@{value=$expected})|Out-Null
                    $value=Invoke-FxOperation $instances GetVectorParameter $arg
                    break
                }
            }
        }
        foreach($c in 'r','g','b','a') {
            if($null -eq $value[$c] -or [math]::Abs($expected[$c]-$value[$c]) -gt .0001){throw "$miName $name.$c mismatch $($value|ConvertTo-Json -Compress)"}
        }
    }
    if ($update){Save-FxPackage $mi}
    return $mi
}
function Set-FxRenderer($Layer,$Material,[int]$Order) {
    $target=@{rendererRef=($emitter+@{rendererIndex=0})}
    $props=@{Material=$Material;SortOrderHint=$Order;bCastShadows=$false}
    if ($Layer.material -in 'Veil','Jewel') {
        $mesh=Get-FxPath '/Engine/BasicShapes/Sphere'
        $units=[double]$Layer.units/100.
        $meshScale=@{x=$units;y=$units;z=$units}
        if ($Layer.wall) {
            if ($Layer.wall.Count -ne 2 -or $Layer.wall[0] -le 0 -or $Layer.wall[1] -le 0) {throw "Invalid divider dimensions"}
            $mesh=Get-FxPath '/Engine/BasicShapes/Cube'
            $meshScale.y=[double]$Layer.wall[0]/100.
            $meshScale.z=[double]$Layer.wall[1]/100.
        }
        $props.Remove('Material')
        $props.Meshes=@(@{Mesh=$mesh;Scale=$meshScale})
        if ($update) {
            Invoke-FxOperation $systems SetRendererData ($target+@{rendererData=@{propertyValues='{"bOverrideMaterials":true}'}})|Out-Null
        }
        $props.bOverrideMaterials=$true
        $props.OverrideMaterials=@(@{ExplicitMat=$Material})
    } elseif ($Layer.material -ne 'Conductor') {
        $props.Alignment=if ($Layer.flight -or $Layer.floor) {'CustomAlignment'} else {'Unaligned'}
        $props.FacingMode=if ($Layer.floor){'CustomFacingVector'}else{'FaceCamera'}
    }
    if ($update) {
        Invoke-FxOperation $systems SetRendererData ($target+@{rendererData=@{propertyValues=($props|ConvertTo-Json -Depth 9 -Compress)}})|Out-Null
    }
    $r=(Invoke-FxOperation $systems GetRendererData $target).propertyValues|ConvertFrom-Json -AsHashtable -Depth 75
    if ($Layer.material -in 'Veil','Jewel') {
        if ($r.Meshes.Count -ne 1 -or $r.Meshes[0].mesh.refPath -cne $mesh.refPath -or !$r.bOverrideMaterials -or
            $r.OverrideMaterials.Count -ne 1 -or $r.OverrideMaterials[0].explicitMat.refPath -cne $Material.refPath -or
            $r.SortOrderHint -ne $Order -or $r.bCastShadows) { throw "Mesh material mismatch $assetName" }
        foreach($axis in 'x','y','z') {
            if ([math]::Abs($r.Meshes[0].scale[$axis]-$meshScale[$axis]) -gt .0001){throw "Scale mismatch $assetName $axis"}
        }
    } elseif ($r.Material.refPath -cne $Material.refPath -or $r.bCastShadows -or $r.SortOrderHint -ne $Order -or
        ($props.Alignment -and ($r.Alignment -cne $props.Alignment -or $r.FacingMode -cne $props.FacingMode))) {
        throw "Wrong renderer on $assetName $($Layer.name) $($r.Material.refPath) $($r.Alignment)"
    }
}
function Set-FxLayer($Layer,[int]$Index,[string[]]$Present) {
    $material=Get-FxInstance $Layer
    $name=$Layer.name
    $emitter=@{system=$system;emitterName=$name}
    $ref=@{emitterRef=$emitter}
    if ($name -notin $Present) {
        if (!$update) {throw "No emitter $assetName $name"}
        $tpl=$templates[$Layer.material]
        $top=Invoke-FxOperation $systems AddEmitter ($emitter+@{templateEmitter=Get-FxPath "/Niagara/DefaultAssets/Templates/Emitters/$tpl"})
    } else { $top=Invoke-FxOperation $systems GetEmitterTopology $ref }
    if (!$top.bEnabled -or $top.emitterName -cne $name -or $top.rendererClasses.Count -ne 1) {throw "Topology mismatch $assetName $name"}
    $beam=$Layer.material -eq 'Conductor'
    $shell=$Layer.material -in 'Veil','Jewel'
    if ($shell -and $update -and $top.rendererClasses[0].refPath -ceq '/Script/Niagara.NiagaraSpriteRendererProperties') {
        Invoke-FxOperation $systems RemoveRenderer @{rendererRef=($emitter+@{rendererIndex=0})}|Out-Null
        Invoke-FxOperation $systems AddRenderer @{newRendererLocation=$emitter;
            rendererClass=@{refPath='/Script/Niagara.NiagaraMeshRendererProperties'}}|Out-Null
        $top=Invoke-FxOperation $systems GetEmitterTopology $ref
    }
    $renderer=if($beam){'Ribbon'}elseif($shell){'Mesh'}else{'Sprite'}
    if ($top.rendererClasses[0].refPath -cne "/Script/Niagara.Niagara$($renderer)RendererProperties"){throw "Renderer class mismatch $assetName $name"}
    $local=!$beam -and !$Layer.world
    $data=(Invoke-FxOperation $systems GetEmitterData $ref).propertyValues |ConvertFrom-Json -AsHashtable -Depth 80
    if($data.bLocalSpace -ne $local -and $update) {
        Invoke-FxOperation $systems SetEmitterData ($ref+@{emitterData=@{propertyValues=(@{bLocalSpace=$local}|ConvertTo-Json -Compress)}})|Out-Null
        $data=(Invoke-FxOperation $systems GetEmitterData $ref).propertyValues|ConvertFrom-Json -AsHashtable -Depth 80
    }
    if($data.bLocalSpace -ne $local) {throw "Local space $assetName $name"}
    $values=@{}
    foreach($module in Invoke-FxOperation $systems GetEmitterInputValues $ref){
        foreach($param in $module.inputs){$values["$($module.moduleName)/$($param.name)"]=$param.value}
    }
    Set-FxStackField EmitterUpdateScript EmitterState 'Life Cycle Mode' (Get-FxEnum ENiagaraEmitterLifeCycleMode 1 'Self')
    $loop=if($Layer.loop){Get-FxEnum ENiagara_EmitterStateOptions 0 'Infinite'}else{Get-FxEnum ENiagara_EmitterStateOptions 1 'Once'}
    Set-FxStackField EmitterUpdateScript EmitterState 'Loop Behavior' $loop
    $life=[double]$Layer.life
    $spawn=[double]$Layer.delay
    if ($life -le 0 -or $Layer.units -le 0 -or $Layer.count -lt 1) {throw "Invalid layer $assetName $name"}
    Set-FxStackField EmitterUpdateScript EmitterState 'Loop Duration' (Get-FxNumber ($life+$spawn))
    Set-FxStackField EmitterUpdateScript SpawnBurst_Instantaneous 'Spawn Count' (Get-FxNumber $Layer.count NiagaraInt32)
    Set-FxStackField EmitterUpdateScript SpawnBurst_Instantaneous 'Spawn Time' (Get-FxNumber $spawn)
    Set-FxStackField ParticleSpawnScript InitializeParticle Lifetime (Get-FxNumber $life)
    if ($beam) {
        Set-FxStackField EmitterUpdateScript BeamEmitterSetup 'Beam End' (Get-FxVectorLink 'User.BeamOffset')
        Set-FxStackField ParticleSpawnScript BeamWidth 'Beam Width' (Get-FxNumber $Layer.units)
    } elseif (!$shell) {
        Set-FxStackField ParticleSpawnScript InitializeParticle 'Uniform Sprite Size' (Get-FxNumber $Layer.units)
        if ($Layer.floor) {
            if ($Layer.flight) {throw "Floor layer conflicts with flight $assetName $name"}
            $axes=[ordered]@{'Particles.SpriteFacing'=@{x=0;y=0;z=1};'Particles.SpriteAlignment'=@{x=0;y=1;z=0}}
            $set=@($top.particleUpdateScript.modules |Where-Object { $_.bIsSetParametersModule -and 'Particles.SpriteFacing' -in $_.inputs.name })
            if (!$set.Count -and $update) {
                $defaults=foreach ($axis in $axes.Keys) {
                    @{variable=@{name=$axis;type=@{classStructOrEnum=$vector;bIsStatic=$false}};
                        defaultValue=@{struct=$vector;value=$axes[$axis]}}
                }
                $set=@(Invoke-FxOperation $systems AddSetParametersModule @{moduleLocationRef=($emitter+@{scriptName='ParticleUpdateScript'});parameters=$defaults})
            }
            if ($set.Count -ne 1){throw "Floor alignment $assetName $name"}
            foreach($axis in $axes.Keys){
                Set-FxStackField ParticleUpdateScript $set[0].moduleName $axis @{struct=$vector;value=$axes[$axis]}
            }
        }
        if ($Layer.flight) {
            $set=@($top.particleUpdateScript.modules |Where-Object { $_.bIsSetParametersModule -and 'Particles.SpriteAlignment' -in $_.inputs.name })
            if (!$set.Count -and $update){
                $set=@(Invoke-FxOperation $systems AddSetParametersModule @{moduleLocationRef=($emitter+@{scriptName='ParticleUpdateScript'});
                    parameters=@(@{variable=@{name='Particles.SpriteAlignment';type=@{classStructOrEnum=$vector;bIsStatic=$false}};
                      defaultValue=@{struct=$vector;value=@{x=0;y=1;z=0}}})})
            }
            if ($set.Count -ne 1){throw "Flight alignment $assetName $name"}
            Set-FxStackField ParticleUpdateScript $set[0].moduleName 'Particles.SpriteAlignment' (Get-FxVectorLink 'User.Flight')
        }
    }
    if ($etching) {
        $set=@($top.particleUpdateScript.modules |Where-Object { $_.bIsSetParametersModule -and 'Particles.Color' -in $_.inputs.name })
        $type=@{classStructOrEnum=$enamel;bIsStatic=$false}
        if (!$set.Count -and $update){
            $set=@(Invoke-FxOperation $systems AddSetParametersModule @{
                    moduleLocationRef=($emitter+@{scriptName='ParticleUpdateScript'})
                    parameters=@(@{variable=@{name='Particles.Color';type=$type};defaultValue=@{struct=$enamel;value=$paint}})})
        }
        if ($set.Count -ne 1){throw "Stamp color writer $assetName $name"}
        $link=@{struct=@{refPath='/Script/NiagaraEditor.NiagaraExt_StackInputData_Linked'}
                value=@{linkedVariable=@{name='User.Signet';type=$type}}}
        Set-FxStackField ParticleUpdateScript $set[0].moduleName 'Particles.Color' $link
    }
    Set-FxRenderer $Layer $material $Index
}
function Confirm-FxCompile($SystemRef) {
    $limit=(Get-Date).AddSeconds(90)
    do {
        $result=Invoke-FxOperation $systems GetSystemCompileState @{system=$SystemRef}
        if (!$result.bIsStale -and !$result.bIsCompiling) {break}
        Start-Sleep -Milliseconds 320
    } while((Get-Date) -lt $limit)
    if($result.bHasErrors -or $result.bHasWarnings -or $result.bIsStale -or $result.bIsCompiling -or
        $result.aggregateStatus -ne 'UpToDate') {
        throw "Compile state $($SystemRef.refPath) $($result|ConvertTo-Json -Depth 15 -Compress)"
    }
}
# SetStackInputData and GetSystemCompileState can both succeed while an earlier
# async compile is still the last published data set. The sprite renderer then
# silently discards the direction. Check its actual source before saving the NS.
function Confirm-FxBinding($Layer) {
    $source=@{system=$system;emitterName=$Layer.name}
    $target=@{rendererRef=($source+@{rendererIndex=0})}
    $attributes=[ordered]@{}
    if ($Layer.floor){$attributes.SpriteAlignment=@{struct=$vector;value=@{x=0;y=1;z=0}}}
    if ($etching){
        $attributes.Color=@{struct=@{refPath='/Script/NiagaraEditor.NiagaraExt_StackInputData_Linked'}
            value=@{linkedVariable=@{name='User.Signet';type=@{classStructOrEnum=$enamel;bIsStatic=$false}}}}
    }
    if ($Layer.flight){$attributes.SpriteAlignment=Get-FxVectorLink 'User.Flight'}
    if ($Layer.floor){$attributes.SpriteFacing=@{struct=$vector;value=@{x=0;y=0;z=1}}}
    $changed=$false
    foreach($axis in $attributes.Keys){
        $renderer=(Invoke-FxOperation $systems GetRendererData $target).propertyValues | ConvertFrom-Json -AsHashtable -Depth 75
        $binding=$renderer["$($axis)Binding"]
        if ($binding.dataSetName -cne $axis){throw "$assetName $($Layer.name) wrong binding $axis"}
        # A white template curve counts as a valid Color source. It also
        # masks a stale parameter binding, so republish the final assignment
        # even when the renderer has the variable in its data set.
        $repair="$entry.$($Layer.name)" -in $RefreshAxes -or ($update -and $etching -and $axis -ceq 'Color')
        if ($binding.bBindingExistsOnSource -and !$repair){continue}
        if (!$update -and !$repair){throw "$assetName $($Layer.name) missing compiled $axis"}
        $top=Invoke-FxOperation $systems GetEmitterTopology @{emitterRef=$source}
        $property="Particles.$axis"
        $set=@($top.particleUpdateScript.modules | Where-Object {$_.bIsSetParametersModule -and $property -in $_.inputs.name})
        if ($set.Count -ne 1){throw "$assetName $($Layer.name) missing parameter writer for $property"}
        $pin=@{stackInputRef=($source+@{scriptName='ParticleUpdateScript';moduleName=$set[0].moduleName;inputNameStack=@($property)})}
        $desired=$attributes[$axis]
        if (!(Test-FxInput (Invoke-FxOperation $systems GetStackInputData $pin) $desired)){
            throw "$assetName unexpected $property source"
        }
        # Invalidate the module in the editor, with a compile barrier on each
        # side of the edit. Never save the temporary value.
        try {
            $fresh=if ($axis -ceq 'Color') {@{struct=$enamel;value=@{r=.146;g=.237;b=.312;a=.417}}} else {@{struct=$vector;value=@{x=1;y=0;z=0}}}
            Invoke-FxOperation $systems SetStackInputData ($pin+@{inputData=$fresh}) | Out-Null
            Start-Sleep -Milliseconds 450
            Confirm-FxCompile $system
        } finally {
            $out=Invoke-FxOperation $systems SetStackInputData ($pin+@{inputData=$desired})
            if (!(Test-FxInput $out $desired)){throw "$assetName could not restore $property"}
            Start-Sleep -Milliseconds 450
            Confirm-FxCompile $system
        }
        $changed=$true
    }
    if ($changed) {
        Start-Sleep -Milliseconds 450
        Confirm-FxCompile $system
        $renderer=(Invoke-FxOperation $systems GetRendererData $target).propertyValues | ConvertFrom-Json -AsHashtable -Depth 75
        foreach ($axis in $attributes.Keys) {
            if (!$renderer["$($axis)Binding"].bBindingExistsOnSource) {throw "$assetName $($Layer.name) recompile did not publish $axis"}
        }
    }
}
$completed=0
# The intro and elimination effects predate the Combat20261219 templates.
# Preserve their sprite art, duration, User.BoardScale inputs and trigger timing.
function Sync-FxCorruption {
    $library="$rootFX/Shared/BoardPolish20261109/CorruptionManifestation20261210"
    $sequence=Get-Content -LiteralPath "$PSScriptRoot/Corruption.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
    if (($sequence.Keys | Sort-Object) -join ',' -cne 'NS_CorruptionDissolve,NS_CorruptionManifest') {
        throw 'Expected both corruption sequences'
    }
    foreach ($assetName in $sequence.Keys) {
        $system=Get-FxPath "$library/$assetName"
        $parts=$sequence[$assetName]
        $summary=Invoke-FxOperation $systems GetSystemSummary @{system=$system}
        if ((($summary.emitters.emitterName | Sort-Object) -join ',') -cne (($parts.Keys | Sort-Object) -join ',')) {
            throw "Unexpected corruption layers $assetName"
        }
        foreach ($name in $parts.Keys) {
            $emitter=@{system=$system;emitterName=$name}
            $sample=$parts[$name]
            $values=@{}
            foreach ($module in Invoke-FxOperation $systems GetEmitterInputValues @{emitterRef=$emitter}) {
                foreach ($pin in $module.inputs) {$values["$($module.moduleName)/$($pin.name)"]=$pin.value}
            }
            if ($sample.count -le 0 -or $sample.color.Length -ne 4) {throw "Bad corruption recipe $name"}
            $amount=Get-FxNumber $sample.count NiagaraInt32
            $shade=@{struct=$enamel;value=(ConvertTo-FxColor $sample.color)}
            Set-FxStackField EmitterUpdateScript SpawnBurst_Instantaneous 'Spawn Count' $amount
            Set-FxStackField ParticleSpawnScript InitializeParticle Color $shade
        }
        Confirm-FxCompile $system
        if ($update) {Save-FxPackage $system}
        Write-Output "$Mode $assetName emitters=$($parts.Count)"
    }
}

if ($Collection -eq 'Combat' -and $Only -eq '*' -and !$RebuildEmitters -and !$RefreshAxes.Count) {
    Sync-FxCorruption
}
foreach($entry in $manifest.Keys) {
    if (!($Only.Split(',')|Where-Object {$entry -like $_})){continue}
    $spec=$manifest[$entry]
    $assetName=$spec.package.Split('/')[-1]
    $folder=$spec.package.Substring(0,$spec.package.LastIndexOf('/'))
    if ($Collection -eq 'Showdown'){
        if($folder -cne "$rootFX/Shared/Showdown" -or $assetName -cnotmatch '^NS_Showdown_(Rose|Thorn)(Draw|Hit|Wake)$'){throw "Unsafe showdown package $entry"}
    } elseif ($etching) {
        if($folder -cne "$rootFX/Shared/Signets" -or $assetName -cnotmatch '^NS_(Signet_[A-Za-z]+|Engraving_(Gild|Shell|Salvo|Siphon))$' -or
            $assetName -cne ('NS_'+$entry.Replace('.','_'))){throw "Unsafe signet package $entry"}
    } elseif ($assetName -notmatch '^NS_\w+$' -or $folder -notlike "$rootFX/*/Combat20261219") {throw "Non-release package $entry"}
    $system=Get-FxPath $spec.package
    if (!(Test-FxAsset $system)) {
        if (!$update){throw "System missing $assetName"}
        Confirm-FxFolder $folder
        $created=Invoke-FxOperation $systems CreateNiagaraSystem @{assetName=$assetName;assetPath=$folder;
            templateSystem=Get-FxPath '/Niagara/DefaultAssets/DefaultSystem'}
        if ($created.refPath -cne $system.refPath){throw "Unexpected path for $assetName"}
    }
    $current=Invoke-FxOperation $systems GetSystemSummary @{system=$system}
    $names=@($spec.layers.name)
    if($names.Count -ne @($names|Sort-Object -Unique).Count){throw "Duplicate emitter $entry"}
    $present=@()
    foreach($item in $current.emitters) {
        if($item.emitterName -in $names -and !$RebuildEmitters){$present+=$item.emitterName}
        elseif($update){
            Invoke-FxOperation $systems RemoveEmitter @{emitterRef=@{system=$system;emitterName=$item.emitterName}}|Out-Null
        } else {throw "Unexpected emitter $entry $($item.emitterName)"}
    }
    if ($etching) {
        $params=(Invoke-FxOperation $systems GetUserVariables @{system=$system}).userVariables
        $legacy=@($params | Where-Object {$_.name -in
            'User.Color','User.Color001','User.ShockWave_Radius','User.FlareLocation','User.LifeTime','User.PositionOffsetCore',
            'User.BoardScale','User.Particles.Lifetime','User.BallOffset','User.Phase2Delay','User.FloorBox_Size',
            'User.RockSize','User.Shockwave_Size','User.SpawnRate_BigRock','User.Phase2_Delay','User.Scale','User.SkeletalMesh'})
        if ($legacy.Count -and $update) {
            $old=@($legacy|ForEach-Object {@{name=$_.name;type=$_.type}})
            Invoke-FxOperation $systems RemoveUserVariables @{system=$system;variablesToRemove=$old} | Out-Null
        }
        if ($update -and 'User.Signet' -notin $params.name) {
            $value=@{name='User.Signet';type=@{classStructOrEnum=$enamel;bIsStatic=$false}
                defaultValue=@{struct=$enamel;value=$paint}}
            Invoke-FxOperation $systems AddUserVariables @{system=$system;variablesToAdd=@($value)}|Out-Null
        }
        $params=(Invoke-FxOperation $systems GetUserVariables @{system=$system}).userVariables
        if ($params.Count -ne 1 -or $params[0].name -cne 'User.Signet' -or
              $params[0].type.classStructOrEnum.refPath -cne $enamel.refPath) {
            throw "Expected User.Signet in $entry, found $($params.name)"
        }
    }
    $variables=@{}
    if ($spec.layers.flight -contains $true){$variables['User.Flight']=@{x=0;y=1;z=0}}
    if ('Conductor' -in $spec.layers.material){$variables['User.BeamOffset']=@{x=480;y=0;z=0}}
    foreach($key in $variables.Keys) {
        $inputVar=@{name=$key;type=@{classStructOrEnum=$vector;bIsStatic=$false};
            defaultValue=@{struct=$vector;value=$variables[$key]}}
        if ($update -and $key -notin $current.userVariables.name){
            Invoke-FxOperation $systems AddUserVariables @{system=$system;variablesToAdd=@($inputVar)}|Out-Null
        }
        $vars=(Invoke-FxOperation $systems GetUserVariables @{system=$system}).userVariables
        $match=@($vars|Where-Object name -eq $key)
        if($match.Count -ne 1 -or $match[0].type.classStructOrEnum.refPath -ne $vector.refPath){throw "User parameter $entry $key"}
    }
    $order=0
    foreach($layer in $spec.layers){Set-FxLayer $layer $order $present; ++$order}
    Confirm-FxCompile $system
    foreach($layer in $spec.layers){
        if ($layer.flight -or $layer.floor -or $etching){Confirm-FxBinding $layer}
    }
    if ($etching) {
        $finalParams=(Invoke-FxOperation $systems GetUserVariables @{system=$system}).userVariables
        if ($finalParams.Count -ne 1 -or $finalParams[0].name -cne 'User.Signet' -or
            $finalParams[0].type.classStructOrEnum.refPath -cne $enamel.refPath){
            throw "An emitter exposed an unexpected variable in $entry $($finalParams.name)"
        }
    }
    if ($update -or $refreshSystems[$entry]){Save-FxPackage $system}
    ++$completed
    Write-Output "$Mode $entry $assetName layers=$order"
}
if(!$completed){throw "Nothing matched $Only"}
Write-Output "Total $completed"
