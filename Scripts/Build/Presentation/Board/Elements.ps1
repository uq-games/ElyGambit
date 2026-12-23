# Reuse only the authored CanvasPanel with its verified slot, class and parent.
function Get-BoardColor($Rgba) {
    @{specifiedColor=(ConvertTo-FxColor $Rgba);colorUseRule='UseColor_Specified'}
}
function Set-BoardBox($Item,$Box,[int]$Depth,[double]$Anchor=0.) {
    $layout=@{
        offsets=@{left=$Box[0];top=$Box[1];right=$Box[2];bottom=$Box[3]}
        anchors=@{minimum=@{x=$Anchor;y=0};maximum=@{x=$Anchor;y=0}}
        alignment=@{x=$Anchor;y=0}
    }
    if ($Item.slot.refPath -notlike '*CanvasPanelSlot_*') {throw "Canvas slot required $($Item.widgetName)"}
    if($update) {Set-FxProperties $Item.slot @{LayoutData=$layout;ZOrder=$Depth;bAutoSize=$false}}
    $actual=Get-FxProperties $Item.slot @('LayoutData','ZOrder','bAutoSize')
    foreach($field in 'left','top','right','bottom') {
        if([math]::Abs($actual.LayoutData.offsets[$field]-$layout.offsets[$field]) -gt .01){throw "Wrong $field for $($Item.widgetName)"}
    }
    if($actual.bAutoSize -or $actual.ZOrder -ne $Depth -or $actual.LayoutData.alignment.x -ne $Anchor -or
       $actual.LayoutData.anchors.minimum.x -ne $Anchor -or $actual.LayoutData.anchors.maximum.x -ne $Anchor) {
       throw "Wrong depth or anchors on $($Item.widgetName)"
    }
    $summary["$kind.$($Item.widgetName)"]=$actual
}
function Set-BoardElement([string]$Key,[string]$Parent,[string]$Class,$Box,[int]$Depth,$Properties,[double]$Anchor=0.) {
    $owner=$refs[$Parent].widget
    if(!$owner.refPath){throw "Missing parent $Parent"}
    # An unfulfilled native BindWidgetOptional is reported as an inherited
    # name with no object or slot. It is still missing from the authored tree.
    if($update -and (!$refs[$Key] -or ($refs[$Key].bInherited -and !$refs[$Key].widget.refPath))) {
        $refs[$Key]=Invoke-FxOperation $umg CreateAndAddWidget @{
            widgetBlueprint=$wbp;widgetClass=@{refPath=$Class};widgetDisplayName=$Key;parentWidget=$owner
        }
    }
    $item=$refs[$Key]
    if(!$item -or $item.widgetName -cne $Key -or $item.parent.refPath -cne $owner.refPath -or
        $item.widgetClassPath.refPath -cne ($Class -replace '_C$','')) {
        throw "Missing/mismatched $kind.$Key ($($item.widgetClassPath.refPath) / $($item.widgetName))"
    }
    if ($update) {Set-FxProperties $item.widget $Properties}
    Set-BoardBox $item $Box $Depth $Anchor
    $live=Get-FxProperties $item.widget @($Properties.Keys)
    if($live.Visibility -cne $Properties.Visibility){throw "Unexpected visibility $Key"}
    if($Properties.Brush -and $live.Brush.resourceObject.refPath -cne $Properties.Brush.resourceObject.refPath){
        throw "Brush missing $Key"
    }
    if($Properties.Style -and $live.Style.refPath -cne $Properties.Style.refPath){throw "Style missing $Key"}
    if($Properties.Font -and ($live.Font.size -ne $Properties.Font.size -or
       $live.Font.fontObject.refPath -cne $Properties.Font.fontObject.refPath -or $live.Text -cne $Properties.Text)){
        throw "Text/font mismatch $Key $($live.Text)"
    }
    $summary["$kind.$Key"].fields=$live
}
function Set-BoardText([string]$Key,[string]$Parent,$Box,[string]$Caption,[int]$Size,$Ink,
                       [string]$Justify='Center',[int]$Depth=2,[string]$Font='F_EG_WenKaiScreen') {
    $fields=@{
        Text=$Caption;Visibility='HitTestInvisible';Justification=$Justify
        ColorAndOpacity=(Get-BoardColor $Ink)
        ShadowColorAndOpacity=(ConvertTo-FxColor @(0.,.002,.006,.84));ShadowOffset=@{x=1;y=1}
        Font=@{fontObject=(Get-FxPath "$ui/Fonts/$Font");size=$Size;typefaceFontName='None'}
    }
    if($Key -eq 'SkipAfterImpact'){$fields.Visibility='Hidden'}
    Set-BoardElement $Key $Parent '/Script/CommonUI.CommonTextBlock' $Box $Depth $fields
}
function Set-BoardArt([string]$Key,[string]$Parent,$Box,$Brush,[int]$Depth=0) {
    if(!$Brush.refPath -or !(Test-FxAsset $Brush)){throw "Missing art $Key"}
    $fields=@{Visibility='HitTestInvisible';Brush=@{drawAs='Image';imageType='FullColor'
        tintColor=(Get-BoardColor @(1.,1.,1.,1.));resourceObject=$Brush;imageSize=@{x=$Box[2];y=$Box[3]}}}
    if($Key -eq 'BoughtCrest') {
        $fields.Brush.tintColor=Get-BoardColor @(.72,.70,.82,.90)
    }
    if($Key -in 'SkipPlate','DeltaPlate','DealBack'){$fields.Visibility='Hidden'}
    Set-BoardElement $Key $Parent '/Script/UMG.Image' $Box $Depth $fields
}
function Set-BoardRegion([string]$Key,[string]$Parent,$Box,[int]$Depth=3) {
    $button=@{Visibility='SelfHitTestInvisible';Caption='';Style=@{refPath='/Game/Blueprints/UI/Styles/BP_Button_PearlRegion.BP_Button_PearlRegion_C'}}
    Set-BoardElement $Key $Parent $btn $Box $Depth $button
}

# Keep the existing MVVM bindings to Warning and WarningVisible. Only the text
# appearance and placement belong here. Count stays centered when the hand is full.
function Set-BoardOverflow {
    $notice=$refs.Overflow
    if($notice.parent.refPath -cne $refs.HandTray.widget.refPath -or
       $notice.widgetClassPath.refPath -cne '/Script/CommonUI.CommonTextBlock'){throw 'Unexpected hand warning'}
    $styles='/Game/Blueprints/UI/Styles'
    $target="$styles/BP_Text_HandOverflow"
    $style=Get-FxPath $target
    $blueprints='BlueprintToolsets.BlueprintToolset'
    if(!(Test-FxAsset $style)) {
        if(!$update){throw 'Missing overflow caption style'}
        Invoke-FxOperation $assets Duplicate @{path="$styles/BP_Text_Salmon";newPath=$target}|Out-Null
    }
    $face=Get-FxPath '/Game/Assets/UI/Fonts/F_EG_Rounded'
    $class=@{refPath=$style.refPath+'_C'}
    if($update) {
        $default=Invoke-FxOperation $blueprints GetDefaultObject @{blueprint=$style}
        Set-FxProperties $default @{
            Font=@{fontObject=$face;typefaceFontName='None';size=16;letterSpacing=0
                outlineSettings=@{outlineSize=2;bApplyOutlineToDropShadows=$false
                    outlineColor=(ConvertTo-FxColor @(.006,.002,.015,1.))}}
            Color=(ConvertTo-FxColor @(1.,.81,.49,1.))
            bUsesDropShadow=$true
            ShadowOffset=@{x=0;y=1.5}
            ShadowColor=(ConvertTo-FxColor @(.004,.001,.016,.93))
        }
        Invoke-FxOperation $blueprints CompileBlueprint @{blueprint=$style;bWarningsAsErrors=$true}|Out-Null
        if((Invoke-FxOperation $assets SaveAsset @{assetPath=$style.refPath}) -eq $false){throw "Save failed $target"}
        Set-FxProperties $notice.widget @{Style=$class;Justification='Left'}
    }
    Set-BoardBox $notice @(376,-9,592,29) 3 .5
    $layout=$summary["$kind.Overflow"].LayoutData
    if($layout.anchors.minimum.y -ne 0 -or $layout.anchors.maximum.y -ne 0 -or $layout.alignment.y -ne 0){
        throw 'The overflow caption must share the hand tray row'
    }
    $cdo=Invoke-FxOperation $blueprints GetDefaultObject @{blueprint=$style}
    $ink=Get-FxProperties $cdo @('Font','Color','bUsesDropShadow','ShadowOffset','ShadowColor')
    $text=Get-FxProperties $notice.widget @('Style','Justification','RenderOpacity')
    if($ink.Font.fontObject.refPath -cne $face.refPath -or $ink.Font.size -ne 16 -or
       $ink.Font.outlineSettings.outlineSize -ne 2 -or $ink.Font.outlineSettings.outlineColor.a -lt .99 -or
       $ink.Color.g -lt .79 -or !$ink.bUsesDropShadow -or $text.Style.refPath -cne $class.refPath -or
       $text.Justification -cne 'Left' -or $text.RenderOpacity -lt .95){throw 'Overflow notice contrast or binding style'}
    $summary["$kind.Overflow"].fields=$text
    $summary["$kind.Overflow"].ink=$ink
}
