[CmdletBinding()]
param(
    [ValidateSet('Verify','Update')][string]$Mode='Verify',
    [string]$Only='*',
    [string]$Receipt
)
. "$PSScriptRoot/../CombatFX/Session.ps1"
$umg='UMGEditor.WidgetBlueprintEditorSubsystem'
$update=$Mode -eq 'Update'
$ui='/Game/Assets/UI'
$btn='/Game/Blueprints/UI/Common/WBP_ActionButton.WBP_ActionButton_C'
$configuration=Get-Content "$PSScriptRoot/../../Campaign/DA_GameConfig_Default.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$art=$configuration.Style.Brushes
$tiers=$configuration.Balance.CorruptionTiers
$white=@(.96,.99,.99,1.)
$pearl=@(1.,.90,.70,1.)
$mint=@(.22,1.,.68,1.)
$muted=@(.64,.76,.79,1.)
$summary=[ordered]@{}
. "$PSScriptRoot/Elements.ps1"
foreach($kind in 'ShopCard','BoardHUD'){
    if(!($Only.Split(',') | Where-Object {$kind -like $_})){continue}
    $wbp=Get-FxPath "/Game/Blueprints/UI/Board/WBP_$kind"
    $refs=@{}
    foreach($item in (Invoke-FxOperation $umg GetWidgets @{widgetBlueprint=$wbp}).widgets){$refs[$item.widgetName]=$item}
    if($kind -eq 'ShopCard'){
        # All backs use the original moth print. No effect layer receives a pointer.
        Set-BoardArt 'BoughtCrest' 'Sold' @(0,0,270,378) $art.card_back_02 1
        $soldCaption=@{Visibility='HitTestInvisible';Text='已购入';Justification='Center'
            Style=@{refPath='/Game/Blueprints/UI/Styles/BP_Text_PearlLegend.BP_Text_PearlLegend_C'}}
        Set-BoardElement 'Bought' 'Sold' '/Script/CommonUI.CommonTextBlock' @(35,285,200,48) 2 $soldCaption
        Set-BoardArt 'DealBack' 'ContentPanel' @(0,0,270,378) $art.card_back_01 2
        Set-BoardElement 'Taint' 'Face' '/Script/UMG.CanvasPanel' @(0,0,270,378) 3 @{Visibility='Hidden'}
        # Full source proportions, room above the crown, feet clear of the name rail.
        Set-BoardArt 'TaintFigure' 'Taint' @(16,17,238,297.4046) $art.T_Card_Corruption_Chibi -1
        Set-BoardArt 'TaintRim' 'Taint' @(0,0,270,378) (Get-FxPath "$ui/Materials/M_UI_CorruptionCard")
        Set-BoardArt 'TaintSeed' 'Taint' @(18,10,44,44) $art.T_UI_CorruptionSeed 1
        Set-BoardArt 'TaintPadlock' 'Taint' @(151,23,19,20) $art.T_UI_SM_LockClosed 1
        Set-BoardText 'TaintReason' 'Taint' @(170,19,83,31) '不可购买' 14 $mint
    }else{
        Set-BoardOverflow
        Set-BoardBox $refs.PhasePlate1 @(371,-5,183,79) -2
        Set-BoardBox $refs.PressureHeading @(384,21,83,38) 0
        Set-BoardBox $refs.Pressure @(465,21,50,38) 0
        Set-BoardBox $refs.Threat @(389,50,145,4) 0
        if($update){Set-FxProperties $refs.Threat.widget @{Visibility='HitTestInvisible';FillColorAndOpacity=(ConvertTo-FxColor $mint);BorderPadding=@{x=0;y=0}}}
        Set-BoardArt 'ThreatArrow' 'Phase' @(514,24,23,22) (Get-FxPath "$ui/Materials/M_UI_CorruptionArrow") 1
        Set-BoardRegion 'PressureButton' 'Phase' @(370,12,188,48) 4
        # The header remains operable above the black sheet. Numbers retain the top layer.
        Set-BoardElement 'PressureSheet' 'PlaySurface' '/Script/UMG.CanvasPanel' @(129,0,586,448) 4 @{Visibility='Hidden'} .5
        Set-BoardArt 'PressureLacquer' 'PressureSheet' @(0,0,586,448) (Get-FxPath "$ui/Materials/M_UI_CorruptionPanel") -1
        Set-BoardRegion 'PressureSurface' 'PressureSheet' @(9,56,568,331) 0
        Set-BoardArt 'ThreatFlow' 'PressureSheet' @(29,56,528,46) (Get-FxPath "$ui/Materials/M_UI_CorruptionFlow") 1
        if($tiers.Count -ne 6){throw 'Expected six supported encounter levels'}
        for($i=0;$i -le $tiers.Count;$i++){
            $point=47+82*$i
            $value=if($i -eq $tiers.Count){$configuration.Balance.MaxCorruption}else{$tiers[$i].StartAt}
            Set-BoardText "Threshold$i" 'PressureSheet' @(($point-34),94,68,31) "$value" 15 $muted
            if($i -lt $tiers.Count){Set-BoardRegion "Tier$i" 'PressureSheet' @(($point-34),59,68,67)}
        }
        Set-BoardText 'PressureTier' 'PressureSheet' @(38,131,240,42) '当前  ·  侵染' 21 $mint 'Left'
        Set-BoardText 'PressureResult' 'PressureSheet' @(278,137,270,34) '胜 -5    败 +5' 16 $pearl 'Right'
        foreach($axis in @(@('Attack','敌方攻击',37),@('Defense','敌方防御',211),@('Health','敌方生命',385))){
            Set-BoardText ($axis[0]+'Title') 'PressureSheet' @($axis[2],184,164,32) $axis[1] 15 $muted
            Set-BoardText ('Pressure'+$axis[0]) 'PressureSheet' @($axis[2],216,164,49) '+2%' 26 $pearl
        }
        Set-BoardText 'PressureArmy' 'PressureSheet' @(39,277,512,32) '常规编队' 16 $white 'Left'
        Set-BoardText 'PressureStore' 'PressureSheet' @(39,312,512,33) '商店未污染' 16 $white 'Left'
        Set-BoardText 'PressureNote' 'PressureSheet' @(35,346,516,32) '点击节点预览各档变化' 14 $muted
        $pill=Get-FxPath "$ui/Materials/M_UI_ShowdownPlate"
        Set-BoardArt 'DeltaPlate' 'Phase' @(274,10,110,49) $pill -3
        Set-BoardArt 'SkipPlate' 'Phase' @(218,64,222,34) $pill -1
        Set-BoardText 'SkipAfterImpact' 'Phase' @(152,66,353,31) '空格或单击跳过' 15 $pearl
        if((Get-FxProperties $refs.FloatingNumbers.slot @('ZOrder')).ZOrder -lt 100){throw 'Numbers below top'}
    }
    if ($update) {
        $ok=Invoke-FxOperation $umg CompileWidgetBlueprint @{widgetBlueprint=$wbp}
        if($ok -eq $false){throw "Compile $kind"}
        if((Invoke-FxOperation $assets SaveAsset @{assetPath=$wbp.refPath}) -eq $false){throw "Saving $kind failed"}
    }
    Write-Output "$Mode $kind $($refs.Count) widgets"
}
if($Receipt){$summary|ConvertTo-Json -Depth 85|Set-Content -LiteralPath $Receipt -Encoding utf8}
