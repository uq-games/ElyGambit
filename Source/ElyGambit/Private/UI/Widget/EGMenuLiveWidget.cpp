#include "UI/Widget/EGMenuLiveWidget.h"
#include "UI/Widget/EGOpeningWidget.h"
#include "UI/EGVisualStyle.h"
#include "UI/EGCardPresentation.h"
#include "Game/EGDemoGameMode.h"
#include "Data/EGCardDefinition.h"
#include "Data/EGHeroDefinition.h"
#include "Presentation/EGOpeningPresentation.h"
#include "Components/BackgroundBlur.h"
#include "Components/ProgressBar.h"
#include "Misc/CommandLine.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace
{
void Position(UWidget* W, float X, float Y, float Left, float Top, float Width, float Height, float AlignX=.5f)
{
    auto* S = CastChecked<UCanvasPanelSlot>(W->Slot);
    S->SetAnchors(FAnchors(X,Y));
    S->SetAlignment(FVector2D(AlignX,.5f));
    S->SetPosition(FVector2D(Left,Top));
    S->SetSize(FVector2D(Width,Height));
}
void Skin(UButton* B, FLinearColor Fill, FLinearColor Ink, FLinearColor Border, float Radius)
{
    FButtonStyle Style;
    Style.SetNormal(FEGVisualStyle::Rounded(Fill, Radius, Border, 1.25f));
    Style.SetHovered(FEGVisualStyle::Rounded(FMath::Lerp(Fill,Ink,.14f), Radius, Ink, 2.f));
    Style.SetPressed(FEGVisualStyle::Rounded(FMath::Lerp(Fill,Ink,.24f), Radius, Ink, 2.f));
    B->SetStyle(Style);
    CastChecked<UTextBlock>(B->GetContent())->SetColorAndOpacity(FSlateColor(Ink));
}
FLinearColor Hex(const FString& S)
{
    return FLinearColor::FromSRGBColor(FColor::FromHex(S));
}
bool ColorValid(const FString& S)
{
    if (S.Len()!=6) return false;
    for (TCHAR C : S) if (!FChar::IsHexDigit(C)) return false;
    return true;
}
}

void UEGMenuLiveWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
    WidgetTree->RootWidget = Root;
    Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto Image = [&]()
    {
        auto* W = WidgetTree->ConstructWidget<UImage>();
        W->SetVisibility(ESlateVisibility::HitTestInvisible);
        Root->AddChildToCanvas(W);
        return W;
    };
    for (int32 Index=0;Index<2;++Index)
    {
        UImage* W=Image();
        auto* S=CastChecked<UCanvasPanelSlot>(W->Slot);
        S->SetAnchors(FAnchors(0.f,0.f,1.f,1.f));
        S->SetOffsets(FMargin(0));
        if (Index == 0) { Previous=W; W->SetRenderOpacity(0.f); }
        else { Art=W; W->SetRenderOpacity(0.f); }
    }
    auto Label = [&](const FString& Text,int32 Size)
    {
        auto* W=WidgetTree->ConstructWidget<UTextBlock>();
        W->SetText(FText::FromString(Text));
        W->SetFont(FEGVisualStyle::Font(Size));
        W->SetJustification(ETextJustify::Center);
        W->SetVisibility(ESlateVisibility::HitTestInvisible);
        return W;
    };
    auto Button = [&](const FString& Text,int32 Size)
    {
        auto* W=WidgetTree->ConstructWidget<UButton>();
        auto* Inner=CastChecked<UButtonSlot>(W->AddChild(Label(Text,Size)));
        Inner->SetHorizontalAlignment(HAlign_Center);
        Inner->SetVerticalAlignment(VAlign_Center);
        Root->AddChildToCanvas(W);
        return W;
    };
    const FLinearColor Navy(.009f,.015f,.036f,.92f);
    int32 Port=0;
    if(FParse::Value(FCommandLine::Get(),TEXT("EGPort="),Port) && Port>0 && Port<=65535 &&
       FParse::Value(FCommandLine::Get(),TEXT("EGSession="),Token) && Token.Len()==32)
        Endpoint=FString::Printf(TEXT("http://127.0.0.1:%d/"),Port);
    Details=Button(TEXT("更新内容"),18);
    Position(Details,1,0,-144,76,182,54);
    Skin(Details,Navy,Hex(TEXT("FFE9F3")),FLinearColor(1,1,1,.45f),26);
    Details->OnClicked.AddDynamic(this,&ThisClass::OpenNotes);
    Notice=Image();
    Notice->SetBrush(FEGVisualStyle::Rounded(Navy,18.f,FLinearColor(1,1,1,.25f),1.f));
    Position(Notice,1,0,-317,162,528,90);
    Update=Button(TEXT("立即更新"),17);
    Position(Update,1,0,-149,162,152,54);
    Skin(Update,Hex(TEXT("FFE2EF")),Hex(TEXT("352038")),FLinearColor::Transparent,23);
    Update->OnClicked.AddDynamic(this,&ThisClass::UpdateClicked);
    Progress=WidgetTree->ConstructWidget<UProgressBar>();
    Root->AddChildToCanvas(Progress);
    Position(Progress,1,0,-399,188,304,6);
    Progress->SetFillColorAndOpacity(Hex(TEXT("A8ECED")));
    auto* Footer=Image();
    Footer->SetBrush(FEGVisualStyle::Rounded(Navy,22));
    Position(Footer,1,1,-126,-57,146,46);
    Edition=Label(TEXT("Ver. 1.0"),17);
    Root->AddChildToCanvas(Edition);
    Position(Edition,1,1,-126,-57,144,46);
    Status=Label(TEXT(""),16);
    Status->SetShadowOffset(FVector2D(1,1));
    Status->SetShadowColorAndOpacity(FLinearColor::Black);
    Root->AddChildToCanvas(Status);
    Position(Status,1,0,-399,159,346,48);
    RefreshOffer(TEXT(""),0,0,0);
    Actions={Button(TEXT("开始游戏"),26),Button(TEXT("设置"),20),Button(TEXT("退出"),20)};
    for (UButton* B:Actions) B->SetVisibility(ESlateVisibility::Collapsed);
}

void UEGMenuLiveWidget::Attach(UEGOpeningWidget* Owner)
{
    Actions[0]->OnClicked.AddDynamic(Owner,&UEGOpeningWidget::StartClicked);
    Actions[1]->OnClicked.AddDynamic(Owner,&UEGOpeningWidget::SettingsClicked);
    Actions[2]->OnClicked.AddDynamic(Owner,&UEGOpeningWidget::QuitClicked);
}

void UEGMenuLiveWidget::UpdateClicked()
{
    if(Offer.IsEmpty() || !Command.IsEmpty() || Notes || bLeaving) return;
    Command=(Phase==TEXT("downloading") ? TEXT("pause/") : TEXT("install/"))+Offer;
    if (!Pending) Fetch();
}

bool UEGMenuLiveWidget::BeginEdition(AEGDemoGameMode* Mode)
{
    if(Notes || bLeaving || !Command.IsEmpty() || Phase==TEXT("staged")) return false;
    if(!Mode->StartMenuEdition(Data)) { Report(TEXT("开局配置不可用，请重试")); return false; }
    bLeaving=true;
    if(Pending) { Pending->OnProcessRequestComplete().Unbind(); Pending->CancelRequest(); Pending.Reset(); }
    return true;
}

void UEGMenuLiveWidget::Report(const FString& Message)
{
    const auto NoticeVisibility=Message.IsEmpty()?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible;
    Notice->SetVisibility(NoticeVisibility);
    Status->SetVisibility(NoticeVisibility);
    Status->SetText(FText::FromString(Message));
}

void UEGMenuLiveWidget::RefreshOffer(const FString& State,int32 Target,int32 Size,int32 Received)
{
    Phase=State;
    const bool Downloading=Phase==TEXT("downloading");
    const bool Paused=Phase==TEXT("paused");
    const bool Error=Phase==TEXT("error");
    const bool Available=Phase==TEXT("available");
    const bool Visible=Downloading || Paused || Error || Available;
    Update->SetVisibility(Visible?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Progress->SetVisibility(Downloading || Paused ? ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
    if(!Visible) {Report(TEXT(""));return;}
    const float Ratio=Size>0?FMath::Clamp(float(Received)/Size,0.f,1.f):0.f;
    Progress->SetPercent(Ratio);
    const FString Caption=Downloading?TEXT("暂停"):Paused?TEXT("继续下载"):Error?TEXT("重试"):TEXT("立即更新");
    CastChecked<UTextBlock>(Update->GetContent())->SetText(FText::FromString(Caption));
    const FString Title=FString::Printf(TEXT("Ver. %d.0"),Target);
    const FString Amount=FString::Printf(TEXT("%.1f KB"),Size/1024.f);
    if(Downloading || Paused)
        Report(FString::Printf(TEXT("%s    %d%%     /     %s"),*Title,FMath::FloorToInt(Ratio*100.f),*Amount));
    else if(Error) Report(TEXT("更新失败，已保留当前版本"));
    else Report(FString::Printf(TEXT("%s  %s   ·   %s"),Target<Current?TEXT("版本回退"):TEXT("发现更新"),*Title,*Amount));
}

void UEGMenuLiveWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    if(Notes || bLeaving || !GetIsEnabled()) return;
    if (Fade>0)
    {
        Fade=FMath::Max(0.f,Fade-DeltaSeconds);
        Art->SetRenderOpacity(1.f-FMath::SmoothStep(0.f,.28f,Fade));
        if (Fade<=0) { Previous->SetRenderOpacity(0.f); Previous->SetBrush(FSlateBrush()); }
    }
    PollIn-=DeltaSeconds;
    if(!Pending && !Endpoint.IsEmpty() && PollIn<=0) Fetch();
}

void UEGMenuLiveWidget::Fetch()
{
    // Private loopback channel to the verified local installer. The game cannot select a release.
    const FString Action=Command;
    auto Request=FHttpModule::Get().CreateRequest();
    Pending=Request;
    Request->SetURL(Endpoint+(Action.IsEmpty()?FString(TEXT("menu")):Action));
    Request->SetVerb(Action.IsEmpty()?TEXT("GET"):TEXT("POST"));
    Request->SetHeader(TEXT("X-EG-Client"),Token);
    if(!Tag.IsEmpty()) Request->SetHeader(TEXT("If-None-Match"),Tag);
    Request->SetTimeout(3.f);
    Request->OnProcessRequestComplete().BindWeakLambda(this,[this,Action](FHttpRequestPtr Req,FHttpResponsePtr Resp,bool Ok)
    {
        if(Req!=Pending) return;
        Pending.Reset();
        PollIn=.5f;
        if(bLeaving) return;
        if(!Ok || !Resp || (Resp->GetResponseCode()!=204 && Resp->GetResponseCode()!=200))
        {
            Command.Reset();
            RefreshOffer(TEXT(""),0,0,0);
            PollIn=2.f;
            return;
        }
        if(!Action.IsEmpty()) Command.Reset();
        if(Notes || !GetIsEnabled() || !Command.IsEmpty()) {PollIn=0.f;return;}
        const FString State=Resp->GetHeader(TEXT("X-EG-State"));
        Offer=Resp->GetHeader(TEXT("X-EG-Offer"));
        const FString Hash=Resp->GetHeader(TEXT("ETag"));
        if(Resp->GetResponseCode()==200 && Tag!=Hash)
        {
            if(!Apply(Resp->GetHeader(TEXT("X-EG-Layout")),Resp->GetContent(),Resp->GetHeader(TEXT("X-EG-CRC"))))
            {
                Command=TEXT("reject/")+Hash;
                PollIn=0.f;
                return;
            }
            Tag=Hash;
        }
        if(State==TEXT("staged") && Tag==Hash)
        {
            Command=TEXT("accept/")+Hash;
            PollIn=0.f;
        }
        RefreshOffer(State,FCString::Atoi(*Resp->GetHeader(TEXT("X-EG-Version"))),
            FCString::Atoi(*Resp->GetHeader(TEXT("X-EG-Size"))),FCString::Atoi(*Resp->GetHeader(TEXT("X-EG-Received"))));
        if(State==TEXT("downloading")) PollIn=.12f;
    });
    if(!Request->ProcessRequest())
    {
        Pending.Reset();
        Command.Reset();
        RefreshOffer(TEXT(""),0,0,0);
        PollIn=2.f;
    }
}

bool UEGMenuLiveWidget::Apply(const FString& Layout,const TArray<uint8>& Bytes,const FString& Checksum)
{
    // The local endpoint sends one complete immutable snapshot. Nothing executable is loaded.
    if (Layout.Len()>1024 || Bytes.IsEmpty() || Bytes.Num()>4*1024*1024) return false;
    const uint8 Signature[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,7,128,0,0,4,56};
    FTCHARToUTF8 Utf8(*Layout);
    uint32 Crc=FCrc::MemCrc32(Utf8.Get(),Utf8.Length());
    Crc=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num(),Crc);
    if (FString::Printf(TEXT("%08x"),Crc)!=Checksum) return false;
    TSharedPtr<FJsonObject> Obj;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Layout),Obj) || !Obj) return false;
    int32 Id, Revision, Row;
    double X,Y,Radius;
    FString Accent, Ink, Panel, Text;
    if (!Obj->TryGetNumberField(TEXT("id"),Id) || Id<1 || Id>999 ||
        !Obj->TryGetNumberField(TEXT("revision"),Revision) || Revision<1 ||
        !Obj->TryGetNumberField(TEXT("row"),Row) || (Row!=0 && Row!=1) ||
        !Obj->TryGetNumberField(TEXT("x"),X) || !(X>=.18 && X<=.82) ||
        !Obj->TryGetNumberField(TEXT("y"),Y) || !(Y>=.48 && Y<=.78) ||
        !Obj->TryGetNumberField(TEXT("radius"),Radius) || !(Radius>=0 && Radius<=38) ||
        !Obj->TryGetStringField(TEXT("accent"),Accent) || !ColorValid(Accent) ||
        !Obj->TryGetStringField(TEXT("ink"),Ink) || !ColorValid(Ink) ||
        !Obj->TryGetStringField(TEXT("panel"),Panel) || !ColorValid(Panel) ||
        !Obj->TryGetStringField(TEXT("text"),Text) || !ColorValid(Text)) return false;
    auto* Mode=GetWorld()?GetWorld()->GetAuthGameMode<AEGDemoGameMode>():nullptr;
    auto* Scene=Mode?Mode->FindComponentByClass<UEGOpeningPresentation>():nullptr;
    FEGMenuEdition Candidate;
    FEGStageDefinition Stage;
    TArray<FEGStartingCardGrant> Grants;
    if(!Scene || !Mode->RunDefinition || !Candidate.Parse(*Obj) ||
       !Candidate.Resolve(*Mode->RunDefinition,Grants,Stage)) return false;
    UTexture2D* Texture=nullptr;
    if(Id!=1)
    {
        if(Bytes.Num()<32 || FMemory::Memcmp(Bytes.GetData(),Signature,sizeof(Signature))!=0) return false;
        Texture=FImageUtils::ImportBufferAsTexture2D(Bytes);
        if(!Texture || Texture->GetSizeX()!=1920 || Texture->GetSizeY()!=1080) return false;
    }
    else if(Bytes.Num()!=6 || FMemory::Memcmp(Bytes.GetData(),"native",6)!=0) return false;
    FString Portrait;
    if(Id>1 && (!Obj->TryGetStringField(TEXT("portrait"),Portrait) ||
       (Portrait!=TEXT("enemy") && Portrait!=TEXT("ally")))) return false;
    if(!Scene->SetMenuPortrait(Id==1?1:Portrait==TEXT("enemy")?2:3)) return false;
    Data=MoveTemp(Candidate);
    Previous->SetRenderOpacity(0.f);
    if (Texture && Current==Id) {Previous->SetBrush(Art->GetBrush());Previous->SetRenderOpacity(1.f);}
    if(Texture) Art->SetBrushFromTexture(Texture);
    else Art->SetBrush(FSlateBrush());
    Art->SetRenderOpacity(0);
    Fade=Texture?.28f:0.f;
    Current=Id;
    const FLinearColor Color=Hex(Accent);
    AccentColor=Color;
    Skin(Details,FLinearColor(.009f,.015f,.036f,.92f),Color,Color,26);
    Skin(Update,Color,Hex(Ink),FLinearColor::Transparent,23);
    for (int32 i=0;i<3;++i)
    {
        UButton* B=Actions[i];
        B->SetVisibility(Texture?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
        Skin(B,i ? Hex(Panel) : Color,i ? Hex(Text) : Hex(Ink),i ? Hex(Text) : Color,Radius);
        if (!i) Position(B,X,Y,0,0,Row?308:376,76);
        else if (Row) Position(B,X,Y,i==1?-256.f:256.f,0,174,64);
        else Position(B,X,Y,i==1?-98.f:98.f,90,180,60);
    }
    Edition->SetText(FText::FromString(FString::Printf(TEXT("Ver. %d.0"),Id)));
    Edition->SetColorAndOpacity(FSlateColor(Color));
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("MenuLive");
    IFileManager::Get().MakeDirectory(*Dir,true);
    const FString Line=FString::Printf(TEXT("%s pid=%u menu=%d rev=%d bytes=%d crc=%08x\n"),
        *FDateTime::UtcNow().ToIso8601(),FPlatformProcess::GetCurrentProcessId(),Id,Revision,Bytes.Num(),Crc);
    FFileHelper::SaveStringToFile(Line,*(Dir/TEXT("applied.log")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
                                 &IFileManager::Get(),FILEWRITE_Append);
    return true;
}

void UEGMenuLiveWidget::OpenNotes()
{
    auto* Mode=GetWorld()?GetWorld()->GetAuthGameMode<AEGDemoGameMode>():nullptr;
    if (Notes || !Mode || !Mode->RunDefinition || bLeaving) return;
    const auto& Run=*Mode->RunDefinition;
    TArray<FEGStartingCardGrant> Grants;
    FEGStageDefinition Stage;
    if(!Data.Resolve(Run,Grants,Stage)) return;
    const bool Base=Data.Id==1;
    struct FEntry {UEGHeroDefinition* Hero; UTexture2D* Card; int32 Level;};
    TArray<FEntry> List;
    if(Base)
    {
        List.Add({Run.StartingCard->HeroDefinition,Run.StartingCard->Artwork,1});
        for(const auto& Enemy:Stage.Enemies)
            if(Enemy.Definition && !List.ContainsByPredicate([&](const FEntry& E){return E.Hero==Enemy.Definition;}))
                List.Add({Enemy.Definition,FEGCardPresentation::ArtworkForHero(Enemy.Definition),Enemy.Level});
    }
    else for(const auto& G:Grants) List.Add({G.Card->HeroDefinition,G.Card->Artwork,G.InitialLevel});
    Notes=WidgetTree->ConstructWidget<UCanvasPanel>();
    auto Full=[](UCanvasPanel* Root,UWidget* Child)
    {
        auto* S=Root->AddChildToCanvas(Child);
        S->SetAnchors(FAnchors(0,0,1,1));
        S->SetOffsets(FMargin(0));
        S->SetZOrder(10);
    };
    Full(CastChecked<UCanvasPanel>(WidgetTree->RootWidget),Notes);
    auto* Blur=WidgetTree->ConstructWidget<UBackgroundBlur>();
    Full(Notes,Blur);
    Blur->SetBlurStrength(12.f);
    auto Place=[&](UWidget* W,float X,float Y,float Width,float Height)
    {
        Notes->AddChildToCanvas(W)->SetZOrder(11);
        Position(W,.5f,.5f,X,Y,Width,Height);
    };
    auto Box=[&](float X,float Y,float W,float H,FLinearColor Fill,float Radius,FLinearColor Stroke)
    {
        auto* Img=WidgetTree->ConstructWidget<UImage>();
        Img->SetBrush(FEGVisualStyle::Rounded(Fill,Radius,Stroke,1.f));
        Place(Img,X,Y,W,H);
    };
    auto Label=[&](const FString& Value,float X,float Y,int32 Size,FLinearColor FontColor,float Width=290.f)
    {
        auto* T=WidgetTree->ConstructWidget<UTextBlock>();
        T->SetText(FText::FromString(Value));
        T->SetFont(FEGVisualStyle::Font(Size));
        T->SetJustification(ETextJustify::Center);
        T->SetColorAndOpacity(FSlateColor(FontColor));
        T->SetVisibility(ESlateVisibility::HitTestInvisible);
        Place(T,X,Y,Width,Size*2.f);
    };
    const auto Paper=Hex(TEXT("FFF8F4")), Muted=Hex(TEXT("B8BED7")), Up=Hex(TEXT("75F0BC"));
    const FLinearColor Hairline(1,1,1,.17f);
    Box(0,0,6200,3200,FLinearColor(.004f,.005f,.017f,.53f),0,FLinearColor::Transparent);
    Box(0,0,1360,710,FLinearColor(.008f,.011f,.032f,.93f),28,Hairline);
    Label(FString::Printf(TEXT("Ver. %d.0"),Data.Id),0,-305,19,AccentColor,400);
    Label(Base?TEXT("卡牌一览"):TEXT("卡牌调整"),0,-248,34,Paper,640);
    const int32 N=FMath::Min(4,List.Num());
    const float Step=N==4?310.f:378.f;
    for (int32 i=0;i<N;++i)
    {
        const auto& Item=List[i];
        if(!Item.Hero) continue;
        const float X=(i-(N-1)*.5f)*Step;
        Box(X,53,Step-20,496,FLinearColor(1,1,1,.04f),16,Hairline);
        auto* Image=WidgetTree->ConstructWidget<UImage>();
        auto* Card=Item.Card?FEGCardPresentation::ResolveArtwork(Item.Card):FEGCardPresentation::ArtworkForHero(Item.Hero);
        Image->SetBrush(FEGCardPresentation::PortraitBrush(Card,FVector2D(180,252)));
        Place(Image,X,-47,180,252);
        const auto Initial=Item.Hero->EvaluateStats(1);
        const auto Final=Item.Hero->EvaluateStats(Item.Level);
        Label(Item.Hero->DisplayName.ToString(),X,112,21,AccentColor,Step-34);
        auto Stat=[&](const TCHAR* Key,float Y,float Before,float After)
        {
            const bool Gained=After>Before;
            Label(Key,X-87,Y,17,Muted,78);
            Label(Gained?FString::Printf(TEXT("%.0f  →  %.0f"),Before,After):FString::Printf(TEXT("%.0f"),After),
                X+38,Y,18,Gained?Up:Paper,195);
        };
        Stat(TEXT("等级"),164,1,Item.Level);
        Stat(TEXT("生命"),209,Initial.MaxHealth,Final.MaxHealth);
        Stat(TEXT("攻击"),254,Initial.AttackPower,Final.AttackPower);
    }
    auto* Close=WidgetTree->ConstructWidget<UButton>();
    auto* Back=WidgetTree->ConstructWidget<UTextBlock>();
    Back->SetText(FText::FromString(TEXT("返回")));
    Back->SetFont(FEGVisualStyle::Font(17));
    auto* Inner=CastChecked<UButtonSlot>(Close->AddChild(Back));
    Inner->SetHorizontalAlignment(HAlign_Center);
    Inner->SetVerticalAlignment(VAlign_Center);
    Skin(Close,FLinearColor::Transparent,Paper,Hairline,24);
    Place(Close,577,-296,126,52);
    Close->OnClicked.AddDynamic(this,&ThisClass::CloseNotes);
}

void UEGMenuLiveWidget::CloseNotes()
{
    if(Notes) Notes->RemoveFromParent();
    Notes=nullptr;
}

void UEGMenuLiveWidget::NativeDestruct()
{
    if (Pending)
    {
        Pending->OnProcessRequestComplete().Unbind();
        Pending->CancelRequest();
        Pending.Reset();
    }
    Super::NativeDestruct();
}
