[CmdletBinding()]
param(
    [ValidateRange(1024,65535)][int]$McpPort=8000,
    [ValidateSet('Update','Verify')][string]$Mode='Verify',
    [string]$Only='*'
)
# The project guard and list_toolsets are shared by every official MCP batch.
$ErrorActionPreference='Stop'
$manifest=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'Cues.json') -Encoding utf8 -Raw | ConvertFrom-Json -AsHashtable
. (Join-Path $PSScriptRoot '../../Optimization/Invoke-UnrealMcp.ps1') -Action List -McpPort $McpPort | Out-Null
$operations=@{}
function Invoke-EGCueTool([string]$Scope,[string]$Operation,[hashtable]$Fields) {
    if (!$operations.ContainsKey($Scope)) {
        if ($sets.content.text -notlike "*$Scope*") { throw "Missing toolset $Scope" }
        $desc=Invoke-Rpc 'tools/call' @{name='describe_toolsets';arguments=@{toolset_names=@($Scope);include_schemas=$true}}
        $operations[$Scope]=($desc.content[0].text|ConvertFrom-Json -Depth 90).toolsets.$Scope.tools.name
    }
    if ("$Scope.$Operation" -notin $operations[$Scope]) { throw "Missing $Scope.$Operation" }
    $r=Invoke-Rpc 'tools/call' @{name='call_tool';arguments=@{toolset_name=$Scope;tool_name=$Operation;arguments=$Fields}}
    if($r.content[0].text){($r.content[0].text|ConvertFrom-Json -AsHashtable -Depth 75).returnValue}
}

$gas='GASToolsets.GameplayCueToolset'
$bp='BlueprintToolsets.BlueprintToolset'
$object='EditorToolset.ObjectToolset'
$asset='EditorToolset.AssetToolset'
$folder='/Game/Blueprints/FX/GameplayCues'
if (!(Invoke-EGCueTool $asset Exists @{path=$folder})) {
    if ($Mode -ne 'Update') {throw "Missing $folder"}
    Invoke-EGCueTool $asset CreateFolder @{path=$folder}|Out-Null
}
$total=0
foreach($tag in $manifest.Keys) {
    if (!($Only.Split(',')|Where-Object {$tag -like $_})) {continue}
    $spec=$manifest[$tag]
    $name=$spec.asset
    if ($name -notmatch '^GCN_\w+$' -or "GameplayCue.$($name.Substring(4).Replace('_','.'))" -cne $tag -or
        $spec.appearance.system.refPath -notmatch '^/Game/Assets/[^.]+\.[^/]+$') {throw "Invalid cue entry $tag"}
    if ($spec.appearance.alliedSystem -and $spec.appearance.alliedSystem.refPath -notmatch '^/Game/Assets/[^.]+\.[^/]+$') {
        throw "Invalid team variant $tag"
    }
    if ($spec.appearance.origin -eq 'Weapon' -and !$spec.appearance.sockets.Count) {throw "Missing socket $tag"}
    if ($spec.appearance.origin -in 'Beam','Flight' -and !$spec.appearance.bFollow) {throw "Untracked cue $tag"}
    $pathMode=if ($spec.appearance.Contains('shotPath')){$spec.appearance.shotPath}else{'Ballistic'}
    $length=[double]$spec.appearance.spanLimit
    $duration=[double]$spec.appearance.contactHold
    if ($pathMode -ceq 'Ballistic') {
        if ($length -or $duration -or $spec.appearance.contactSystem) { throw "Unexpected stroke settings $tag" }
    } elseif ($pathMode -cnotin 'Skyfall','Chord','Paint' -or $spec.appearance.origin -cne 'Flight' -or
        (![double]::IsFinite($length)) -or $length -le 0 -or $length -gt 1250 -or
        (![double]::IsFinite($duration)) -or $duration -le 0 -or $duration -gt .25 -or
        $spec.appearance.contactSystem.refPath -cnotmatch '^/Game/Assets/FXs/Characters/\w+/Combat20261219/(NS_\w+)\.\1$' -or
        $spec.appearance.arcLift -or $spec.appearance.whileActive -or $spec.appearance.bSpinInPlane -or
        (($pathMode -ceq 'Chord') -ne ($spec.appearance.sockets.Count -gt 0)) -or
        ($pathMode -ceq 'Paint' -and $spec.appearance.bankLimitDegrees)) {
        throw "Invalid stroke geometry $tag"
    }
    if ($spec.appearance.arcLift -and ($spec.appearance.origin -ne 'Flight' -or
        ![double]::IsFinite([double]$spec.appearance.arcLift) -or $spec.appearance.arcLift -lt 0)){throw "Invalid arc $tag"}
    if ($spec.appearance.bankLimitDegrees -and ($spec.appearance.origin -ne 'Flight' -or $spec.appearance.bSpinInPlane -or
        ![double]::IsFinite([double]$spec.appearance.bankLimitDegrees) -or $spec.appearance.bankLimitDegrees -lt 0 -or
        $spec.appearance.bankLimitDegrees -gt 45)){throw "Invalid bank limit $tag"}
    if ($spec.appearance.origin -eq 'Flight') {
        if ($spec.loop -or $spec.appearance.flightMesh.refPath -cnotmatch '^/Game/Assets/FXs/Shared/Flight/(SM_Flight_\w+)\.\1$' -or
            !$spec.appearance.inlay -or !$spec.appearance.Contains('bSpinInPlane') -or !$spec.appearance.spinDegreesPerSecond){throw "Invalid physical prop $tag"}
    } elseif ($spec.appearance.flightMesh -or $spec.appearance.spinDegreesPerSecond -or $spec.appearance.bSpinInPlane) {
        throw "Unexpected flight mesh $tag"
    }
    $signet=if ($spec.appearance.signetMotion){$spec.appearance.signetMotion}else{'None'}
    if ($tag -like 'GameplayCue.Reward.Signet.*'){
        $stem='NS_Signet_'+$tag.Split('.')[-1]
        if ($signet -cnotin 'Spark','Shield','Cartridge','Growth','Frenzy','Brand','Haste' -or $spec.loop -or
            $spec.appearance.system.refPath -cne "/Game/Assets/FXs/Shared/Signets/$stem.$stem" -or
            $spec.appearance.impression.refPath -cne '/Game/Assets/FXs/Shared/Signets/NS_Engraving_Gild.NS_Engraving_Gild' -or
            $spec.appearance.enamel.a -le 0 -or $spec.appearance.enamel.a -gt 1 -or
            (($signet -cin 'Shield','Cartridge','Growth','Haste') -ne [bool]$spec.appearance.whileActive) -or
            (($signet -cin 'Shield','Cartridge','Frenzy') -ne [bool]$spec.appearance.discharge) -or
            ($spec.appearance.discharge -and $spec.appearance.discharge.refPath -cnotmatch '^/Game/Assets/FXs/Shared/Signets/(NS_Engraving_(Shell|Salvo|Siphon))\.\1$') -or
            ($signet -cne 'Spark' -and (!$spec.appearance.bFollow -or $spec.appearance.origin -cne 'Body'))) {
            throw "Invalid signet appearance $tag"
        }
    } elseif ($signet -cne 'None' -or $spec.appearance.impression -or $spec.appearance.enamel -or $spec.appearance.discharge) {
        throw "Signet-only properties on $tag"
    }
    $path="$folder/$name.$name"
    $arg=@{blueprint=@{refPath=$path}}
    if (!(Invoke-EGCueTool $asset Exists @{path=$path})) {
        if ($Mode -ne 'Update') {throw "Missing $path"}
        $created=Invoke-EGCueTool $gas CreateCueNotifyAsset @{cueTag=$tag;packagePath=$folder;assetName=$name;bIsActor=$spec.loop}
        if ($created -ne $path) {throw "Failed to create $name"}
    }
    $parent=(Invoke-EGCueTool $bp GetParent $arg).refPath
    $target=if($spec.loop){'/Script/ElyGambitPresentation.EGCombatZone'}else{'/Script/ElyGambitPresentation.EGCombatBurst'}
    $origin=if($spec.loop){'/Script/GameplayAbilities.GameplayCueNotify_Actor'}else{'/Script/GameplayAbilities.GameplayCueNotify_Static'}
    $compiler=$arg+@{bWarningsAsErrors=$true}
    if ($parent -ne $target) {
        if ($Mode -ne 'Update' -or $parent -ne $origin) { throw "Unexpected parent of $path - $parent" }
        Invoke-EGCueTool $bp SetParent ($arg+@{parentClass=@{refPath=$target}})|Out-Null
        Invoke-EGCueTool $bp CompileBlueprint $compiler | Out-Null
    }
    if ($Mode -eq 'Update') {
        $default=Invoke-EGCueTool $bp GetDefaultObject $arg
        $binding=@{signetMotion='None';discharge=$null;impression=$null;enamel=@{r=0;g=0;b=0;a=0};shotPath='Ballistic';contactSystem=$null;spanLimit=0;contactHold=0;arcLift=0;inlay=@{r=0;g=0;b=0;a=0};flightMesh=$null;spinDegreesPerSecond=0;bankLimitDegrees=0;bSpinInPlane=$false;sockets=@();alliedSystem=$null;whileActive=@{tagName='None'}}
        foreach($key in $spec.appearance.Keys){$binding[$key]=$spec.appearance[$key]}
        $fields=@{Appearance=$binding}
        Invoke-EGCueTool $object SetProperties @{instance=$default;values=($fields|ConvertTo-Json -Depth 12 -Compress)} | Out-Null
    }
    Invoke-EGCueTool $bp CompileBlueprint $compiler | Out-Null
    if ((Invoke-EGCueTool $bp GetParent $arg).refPath -ne $target) {throw "Class mismatch $tag"}
    $default=Invoke-EGCueTool $bp GetDefaultObject $arg
    $actual=Invoke-EGCueTool $object GetProperties @{instance=$default;properties=@('GameplayCueTag','Appearance')} | ConvertFrom-Json -AsHashtable
    if ($actual.GameplayCueTag.tagName -cne $tag -or $actual.Appearance.system.refPath -cne $spec.appearance.system.refPath) {
        throw "Tag or Niagara mismatch on $path - $($actual|ConvertTo-Json -Depth 10 -Compress)"
    }
    if (!$actual.Appearance.Contains('alliedSystem') -or !$actual.Appearance.Contains('sockets') -or
        $actual.Appearance.alliedSystem.refPath -cne $spec.appearance.alliedSystem.refPath -or
        $actual.Appearance.sockets.Count -ne $spec.appearance.sockets.Count -or
        ($actual.Appearance.sockets -join '|') -cne ($spec.appearance.sockets -join '|')) {
        throw "Team or socket binding mismatch $tag - $($actual.Appearance|ConvertTo-Json -Depth 8 -Compress)"
    }
    if (!$actual.Appearance.Contains('contactSystem') -or
        $actual.Appearance.contactSystem.refPath -cne $spec.appearance.contactSystem.refPath) {throw "Contact system mismatch $tag"}
    if ($actual.Appearance.shotPath -cne $pathMode -or !$actual.Appearance.Contains('spanLimit') -or
        !$actual.Appearance.Contains('contactHold')) {throw "Stroke binding mismatch $tag"}
    if (!$actual.Appearance.Contains('arcLift') -or !$actual.Appearance.Contains('flightMesh') -or $actual.Appearance.flightMesh.refPath -cne $spec.appearance.flightMesh.refPath -or
        !$actual.Appearance.Contains('bankLimitDegrees') -or
        [Math]::Abs([double]$actual.Appearance.bankLimitDegrees-[double]$spec.appearance.bankLimitDegrees) -gt .0001 -or
        !$actual.Appearance.Contains('spinDegreesPerSecond') -or !$actual.Appearance.Contains('bSpinInPlane') -or
        [bool]$actual.Appearance.bSpinInPlane -ne [bool]$spec.appearance.bSpinInPlane -or
        [Math]::Abs([double]$actual.Appearance.spinDegreesPerSecond-[double]$spec.appearance.spinDegreesPerSecond) -gt .0001){
        throw "Flight mesh mismatch $tag"
    }
    if (!$actual.Appearance.Contains('inlay')){throw "Missing inlay $tag"}
    foreach($channel in 'r','g','b','a'){
        $expectedChannel = if($spec.appearance.inlay){[double]$spec.appearance.inlay[$channel]}else{0.}
        if ([Math]::Abs([double]$actual.Appearance.inlay[$channel]-$expectedChannel) -gt .0001){throw "Inlay mismatch $tag"}
    }
    if ($actual.Appearance.signetMotion -cne $signet -or !$actual.Appearance.Contains('impression') -or
        !$actual.Appearance.Contains('discharge') -or !$actual.Appearance.Contains('enamel') -or
        $actual.Appearance.impression.refPath -cne $spec.appearance.impression.refPath -or
        $actual.Appearance.discharge.refPath -cne $spec.appearance.discharge.refPath) {throw "Signet CDO mismatch $tag"}
    foreach ($channel in 'r','g','b','a'){
        $desired=if ($spec.appearance.enamel){[double]$spec.appearance.enamel[$channel]}else{0.}
        if ([math]::Abs([double]$actual.Appearance.enamel[$channel]-$desired) -gt .0001){throw "Enamel mismatch $tag $channel"}
    }
    $expectedState=if ($spec.appearance.whileActive) {$spec.appearance.whileActive.tagName} else {'None'}
    if (!$actual.Appearance.Contains('whileActive') -or $actual.Appearance.whileActive.tagName -cne $expectedState) {
        throw "State tag mismatch $tag got $($actual.Appearance.whileActive|ConvertTo-Json -Compress) wanted $expectedState"
    }
    foreach($field in 'origin','bFollow') {
        if ($actual.Appearance[$field] -cne $spec.appearance[$field]) {throw "Binding mismatch $tag.$field"}
    }
    foreach($field in 'scale','height','referenceRadius','lifetime','arcLift','spanLimit','contactHold') {
        if ([Math]::Abs([double]$actual.Appearance[$field]-[double]$spec.appearance[$field]) -gt .0001){throw "Invalid cue $tag.$field"}
    }
    if ($Mode -eq 'Update') { Invoke-EGCueTool $asset SaveAsset @{assetPath=$path} | Out-Null }
    $total++
    Write-Output "Verified $tag"
}
if ($total -eq 0) { throw "No cues matched $Only" }
Write-Output "Total $total"
