[CmdletBinding()]
param(
    [ValidateSet('Verify','Update')][string]$Mode='Verify',
    [string]$Receipt
)
. "$PSScriptRoot/../CombatFX/Session.ps1"
. "$PSScriptRoot/Elements.ps1"
$umg='UMGEditor.WidgetBlueprintEditorSubsystem'
$bp='BlueprintToolsets.BlueprintToolset'
$update=$Mode -eq 'Update'
$ui='/Game/Assets/UI'
$library="$ui/Textures/StigmataSelectionC20261105"
$art=(Get-Content "$PSScriptRoot/../../Campaign/DA_GameConfig_Default.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable).Style.Brushes
$summary=[ordered]@{}
function Set-SignetArt([string]$Key,$Box,$Image,[int]$Depth,$Tint=@(1.,1.,1.,1.)) {
    if (!$Image.refPath -or !(Test-FxAsset $Image)) {throw "Invalid $Key"}
    $fields=@{
        Visibility='HitTestInvisible';RenderOpacity=1.
        ColorAndOpacity=ConvertTo-FxColor $Tint
        Brush=@{drawAs='Image';imageType='FullColor';tintColor=(Get-BoardColor @(1.,1.,1.,1.))
                 resourceObject=$Image;imageSize=@{x=$Box[2];y=$Box[3]}}
    }
    Set-BoardElement $Key 'ContentPanel' '/Script/UMG.Image' $Box $Depth $fields
    $data=$summary["$kind.$Key"].fields
    if ($data.RenderOpacity -ne 1. -or $data.Brush.drawAs -cne 'Image'){throw "Unexpected $Key brush settings"}
    foreach($c in 'r','g','b','a'){
        if ([math]::Abs([double]$data.ColorAndOpacity[$c]-[double]$fields.ColorAndOpacity[$c]) -gt .001) {throw "$Key.$c"}
    }
}
foreach($kind in 'SignetCard','SignetShortcut'){
    $wbp=Get-FxPath "/Game/Blueprints/UI/Rewards/WBP_$kind"
    $refs=@{}
    foreach($item in (Invoke-FxOperation $umg GetWidgets @{widgetBlueprint=$wbp}).widgets){$refs[$item.widgetName]=$item}
    if ($kind -eq 'SignetCard') {
        $wanted=Get-Content "$PSScriptRoot/SignetGroups.json" -Raw -Encoding utf8|ConvertFrom-Json -AsHashtable
        $default=Invoke-FxOperation $bp GetDefaultObject @{blueprint=$wbp}
        if ($update) {
            # Epic MCP interprets resizing + modification as an ambiguous array delta.
            $previous=(Get-FxProperties $default @('Compositions')).Compositions
            if (@($previous|Where-Object {$_.choice -cnotin $wanted.choice}).Count) {throw 'Untracked group composition'}
            if ($previous.Count -ne $wanted.Count) {
                $missing=@($wanted|Where-Object {$_.choice -cnotin $previous.choice})
                Set-FxProperties $default @{Compositions=(@($previous)+$missing)}
            }
            Set-FxProperties $default @{Compositions=@($wanted);CornerLight=$art.T_StigmaC_SelectedCorners}
        }
        $sample=Get-FxProperties $default @('Compositions','CornerLight')
        if ($sample.CornerLight.refPath -cne $art.T_StigmaC_SelectedCorners.refPath -or
            $sample.Compositions.Count -ne $wanted.Count){throw 'Selection illustration data'}
        foreach($group in $wanted){
            $live=@($sample.Compositions|Where-Object choice -ceq $group.choice)
            if($live.Count -ne 1 -or $live[0].members.Count -ne $group.members.Count){throw "Group mismatch $($group.choice)"}
            for($i=0;$i -lt $group.members.Count;$i++){
                $spec=$group.members[$i];$part=$live[0].members[$i]
                foreach($k in 'art','crest'){
                    if($part[$k].refPath -cne $spec[$k].refPath -or !(Test-FxAsset $part[$k])){throw "Image $k"}
                }
                foreach($x in 'r','g','b','a'){
                    if ([math]::Abs($part.crop[$x]-$spec.crop[$x]) -gt .0001){throw "Crop $($group.choice) $i"}
                }
            }
        }
        $summary.Artwork=$sample
        $clean=Get-FxPath "$library/M_UI_StigmaPortraitClean"
        Set-SignetArt 'Portrait' @(-17,32,548,400) $clean -1
        Set-SignetArt 'LeftPortrait' @(11,83,231,350) $clean -2
        Set-SignetArt 'RightPortrait' @(272,83,231,350) $clean -2
        Set-SignetArt 'MiddlePortrait' @(139,69,236,364) $clean -1
        Set-SignetArt 'FocusGlow' @(-25,4,564,458) $art.T_StigmaC_FocusGlow -3
        Set-SignetArt 'Highlight' @(0,4,514,766) (Get-FxPath "$ui/Materials/M_UI_Cartouche") 5
        Set-SignetArt 'SelectedMark' @(427,432,55,54) $art.T_StigmaC_SelectedMarker 6
        Set-SignetArt 'ActivePlate' @(-31,481,576,60) $art.T_StigmaC_SelectionLightLine 6
        Set-SignetArt 'HoldRing' @(23,408,100,100) $art.T_StigmaC_ProgressRing 5
        Set-SignetArt 'HoldProgress' @(23,408,100,100) $art.M_UI_StigmaC_ProgressReveal 6
        Set-BoardBox $refs.LeftCrest @(110,367,33,33) 2
        Set-BoardBox $refs.RightCrest @(371,367,33,33) 2
        Set-BoardBox $refs.MiddleCrest @(240,367,34,34) 2
        Set-BoardBox $refs.Symbol @(46,431,54,54) 4
        Set-BoardBox $refs.SignetTitleFit @(124,417,293,50) 4
        Set-BoardBox $refs.SignetClass @(124,464,290,35) 4
        Set-BoardBox $refs.Engraving @(40,527,434,148) 4
        Set-BoardBox $refs.State @(37,677,440,36) 4
        Set-BoardBox $refs.ArtFade @(0,310,514,133) 0
        Set-BoardBox $refs.TextVeil @(0,441,514,324) 1
        $fields=@{Visibility='HitTestInvisible';RenderOpacity=1.;Text='长按铭刻';Justification='Center'
                  Style=@{refPath='/Game/Blueprints/UI/Styles/BP_Text_PearlName.BP_Text_PearlName_C'}}
        Set-BoardElement 'HoldLabel' 'ContentPanel' '/Script/CommonUI.CommonTextBlock' @(87,721,340,28) 7 $fields
    } else {
        Set-SignetArt 'Imprint' @(-14,-14,82,82) $art.T_StigmaC_ProgressRing 4
        Set-SignetArt 'Gleam' @(-18,14,90,26) $art.T_StigmaC_SelectionLightLine 5
    }
    if ($update) {
        if ((Invoke-FxOperation $umg CompileWidgetBlueprint @{widgetBlueprint=$wbp}) -eq $false){throw "Compile $kind"}
        if ((Invoke-FxOperation $assets SaveAsset @{assetPath=$wbp.refPath}) -eq $false){throw "Saving $kind failed"}
    }
    Write-Output "$Mode $kind $($refs.Count) widgets"
}
if($Receipt){$summary|ConvertTo-Json -Depth 85|Set-Content -LiteralPath $Receipt -Encoding utf8}
