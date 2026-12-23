[CmdletBinding()]
param([ValidateSet('Verify','Update')][string]$Mode='Verify', [string]$Receipt)
. "$PSScriptRoot/../CombatFX/Session.ps1"
. "$PSScriptRoot/Elements.ps1"
$umg='UMGEditor.WidgetBlueprintEditorSubsystem'
$kind='SettingsModal'
$update=$Mode -eq 'Update'
$wbp=Get-FxPath "/Game/Blueprints/UI/Modals/WBP_$kind"
$btn='/Game/Blueprints/UI/Common/WBP_ActionButton.WBP_ActionButton_C'
$summary=[ordered]@{}
$refs=@{}
foreach($row in (Invoke-FxOperation $umg GetWidgets @{widgetBlueprint=$wbp}).widgets){
    $refs[$row.widgetName]=$row
}

function Set-SettingsPanel {
    $slot=$refs.Window.slot
    $layout=@{offsets=@{left=0;top=0;right=770;bottom=786}
        anchors=@{minimum=@{x=.5;y=.5};maximum=@{x=.5;y=.5}};alignment=@{x=.5;y=.5}}
    if($update){Set-FxProperties $slot @{LayoutData=$layout;bAutoSize=$false}}
    $live=Get-FxProperties $slot @('LayoutData','bAutoSize')
    $box=$live.LayoutData
    if($live.bAutoSize -or $box.offsets.right -ne 770 -or $box.offsets.bottom -ne 786 -or
       $box.offsets.left -ne 0 -or $box.offsets.top -ne 0){throw 'Wrong settings box'}
    foreach($p in $box.anchors.minimum,$box.anchors.maximum,$box.alignment){
        if($p.x -ne .5 -or $p.y -ne .5){throw 'Settings must remain centered'}
    }
    $summary["$kind.Window"]=$live
}

function Set-SettingsCaption($Key,$Box,$Text,$Style,[string]$Align='Left') {
    $fields=@{Text=$Text;Visibility='HitTestInvisible';Style=$Style;Justification=$Align}
    Set-BoardElement $Key 'Window' '/Script/CommonUI.CommonTextBlock' $Box 1 $fields
    $live=$summary["$kind.$Key"].fields
    if($live.Text -cne $Text -or $live.Justification -ne $Align){throw "Settings label $Key"}
}

function Set-SettingsButton($Key,$Box,$Text) {
    $fields=@{Caption=$Text;Visibility='SelfHitTestInvisible'
        Style=@{refPath='/Game/Blueprints/UI/Styles/BP_Button_Secondary.BP_Button_Secondary_C'}}
    Set-BoardElement $Key 'Window' $btn $Box 1 $fields
    if($summary["$kind.$Key"].fields.Caption -cne $Text){throw "Settings action $Key"}
}

# Keep the four original MVVM sources, the modal stack, the title and the background.
Set-SettingsPanel
$body=(Get-FxProperties $refs.MasterTitle.widget @('Style')).Style
$muted=(Get-FxProperties $refs.ActiveVersion.widget @('Style')).Style
if(!$body.refPath -or !$muted.refPath){throw 'No existing text styles'}
$top=135
foreach($key in 'Master','Music','Effect','Voice'){
    Set-BoardBox $refs["${key}Title"] @(64,($top+3),150,39) 0
    Set-BoardBox $refs["${key}Volume"] @(219,$top,396,45) 0
    Set-BoardBox $refs["${key}Percent"] @(622,($top+4),84,39) 0
    $top+=63
}
$line=Get-FxProperties $refs.Divider.widget @('Brush','ColorAndOpacity','Visibility')
Set-BoardElement 'VideoDivider' 'Window' '/Script/UMG.Image' @(64,389,642,1) 0 $line
Set-SettingsCaption 'WindowTitle' @(64,413,168,39) '窗口模式' $body
Set-SettingsCaption 'ResolutionTitle' @(64,479,168,39) '分辨率' $body
Set-SettingsButton 'WindowChoice' @(265,405,441,54) '窗口化  ›'
Set-SettingsButton 'ResolutionChoice' @(265,471,441,54) '1920 × 1080  ›'
Set-SettingsCaption 'VideoHint' @(59,536,652,41) '点击切换画面选项，应用后可预览 15 秒' $muted 'Center'
Set-BoardBox $refs.Divider @(64,588,642,1) 0
Set-BoardBox $refs.ActiveVersion @(65,606,365,43) 0
Set-BoardBox $refs.OpenUpdates @(-54,602,143,50) 0 1.
Set-SettingsButton 'ApplyDisplay' @(64,684,306,62) '应用画面'
Set-BoardBox $refs.CloseSettings @(400,684,306,62) 1
if($update){
    if((Invoke-FxOperation $umg CompileWidgetBlueprint @{widgetBlueprint=$wbp}) -eq $false){throw 'Settings compile failed'}
    if((Invoke-FxOperation $assets SaveAsset @{assetPath=$wbp.refPath}) -eq $false){throw 'Settings save failed'}
}
if($Receipt){$summary|ConvertTo-Json -Depth 85 |Set-Content -LiteralPath $Receipt -Encoding utf8}
Write-Output "$Mode $kind $($refs.Count) widgets"
