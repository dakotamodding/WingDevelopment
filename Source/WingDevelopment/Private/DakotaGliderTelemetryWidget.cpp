#include "DakotaGliderTelemetryWidget.h"
#include "WingHUDSurface.h"
#include "WingHUDIconPaths.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

namespace WingHUD
{
    const FLinearColor Orange(1.f,.36f,.055f);
    const FLinearColor White(.94f,.95f,.94f);
    const FLinearColor Muted(.49f,.57f,.6f);
    const FLinearColor Cyan(.3f,.88f,.95f);
    const FLinearColor Graphite(.006f,.009f,.014f,.98f);
    const FLinearColor KeyFill(.012f,.019f,.028f,.98f);
    const FLinearColor Outline(.37f,.43f,.49f,.68f);
}

UDakotaGliderTelemetryWidget::UDakotaGliderTelemetryWidget(const FObjectInitializer& ObjectInitializer)
    :Super(ObjectInitializer)
{
    static ConstructorHelpers::FObjectFinder<UTexture2D> Emblem(TEXT("/WingDevelopment/UI/Icons/T_WingEmblem.T_WingEmblem"));
    EmblemTexture=Emblem.Object;
}

UTextBlock* UDakotaGliderTelemetryWidget::MakeText(const FString& Text,int32 Size,FLinearColor Color,bool Bold)
{
    auto* Label=WidgetTree->ConstructWidget<UTextBlock>();
    Label->SetFont(FCoreStyle::GetDefaultFontStyle(Bold?"Bold":"Regular",Size));
    Label->SetColorAndOpacity(FSlateColor(Color));
    Label->SetText(FText::FromString(Text));
    return Label;
}

UBorder* UDakotaGliderTelemetryWidget::MakeHint(const FString& Key,const FString& Action,bool Prominent)
{
    auto* Hint=WidgetTree->ConstructWidget<UBorder>();
    Hint->SetBrushColor(FLinearColor::Transparent);
    Hint->SetPadding(FMargin(0));
    Hint->SetHorizontalAlignment(HAlign_Center);
    auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();
    auto* Keycap=WidgetTree->ConstructWidget<UWingHUDSurface>();
    // The triple-jump keycap indicates the destination mode.
    const FLinearColor KeyColor=Prominent?(Pending.Hovering?WingHUD::Orange:WingHUD::Cyan):WingHUD::White;
    Keycap->SetStyle(WingHUD::KeyFill,Prominent?KeyColor:WingHUD::Outline,4.f,Prominent?1.4f:1.f);
    Keycap->SetRounded(false);
    Keycap->SetGradient(FLinearColor(.027f,.035f,.045f,.98f),FLinearColor(.003f,.006f,.01f,.98f));
    Keycap->SetPadding(FMargin(6,2));
    auto* KeyText=MakeText(Key,Prominent?11:10,KeyColor,true);
    KeyText->SetWrapTextAt(FMath::Min(110.f,PanelWidth*.3f));
    Keycap->SetContent(KeyText);
    Row->AddChildToHorizontalBox(Keycap)->SetVerticalAlignment(VAlign_Center);
    auto* ActionText=MakeText(Action,Prominent?12:11,WingHUD::White,Prominent);
    if(Prominent)
    {
        const float KeyWidth=FMath::Min(110.f,PanelWidth*.3f)+12.f;
        ActionText->SetWrapTextAt(FMath::Max(50.f,PanelWidth-28.f-51.f-KeyWidth-14.f));
    }
    auto* ActionSlot=Row->AddChildToHorizontalBox(ActionText);
    ActionSlot->SetPadding(FMargin(Prominent?10:7,0,0,0));
    ActionSlot->SetVerticalAlignment(VAlign_Center);
    Hint->SetContent(Row);
    return Hint;
}

TSharedRef<SWidget> UDakotaGliderTelemetryWidget::RebuildWidget()
{
    if(!WidgetTree) WidgetTree=NewObject<UWidgetTree>(this,TEXT("WidgetTree"));
    PanelSize=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),TEXT("WingFlightTelemetry"));
    PanelSize->SetWidthOverride(PanelWidth);
    OuterPanel=WidgetTree->ConstructWidget<UWingHUDSurface>();
    auto* Panel=OuterPanel.Get();
    Panel->SetStyle(WingHUD::Graphite,FLinearColor(1.f,.36f,.055f,.65f),11.f,1.1f,true);
    Panel->SetGradient(FLinearColor(.009f,.013f,.019f,.98f),FLinearColor(.002f,.004f,.007f,.98f));
    Panel->SetPadding(FMargin(14,12,14,12));
    PanelSize->SetContent(Panel);
    auto* Stack=WidgetTree->ConstructWidget<UVerticalBox>();
    Panel->SetContent(Stack);

    auto* Header=WidgetTree->ConstructWidget<UHorizontalBox>();
    EmblemSize=WidgetTree->ConstructWidget<USizeBox>();
    auto* Emblem=WidgetTree->ConstructWidget<UImage>();
    Emblem->SetBrushFromTexture(EmblemTexture);
    FSlateBrush EmblemBrush=Emblem->GetBrush();
    // Crop only the displayed UV region. The supplied transparent PNG and its
    // imported texture retain the original pixels and empty margins.
    EmblemBrush.SetUVRegion(FBox2d(FVector2D(40./1254.,440./1254.),FVector2D(1214./1254.,790./1254.)));
    Emblem->SetBrush(EmblemBrush);
    EmblemSize->SetContent(Emblem);
    auto* EmblemSlot=Header->AddChildToHorizontalBox(EmblemSize);
    EmblemSlot->SetPadding(FMargin(0,0,10,0));
    EmblemSlot->SetVerticalAlignment(VAlign_Center);
    TitleText=MakeText(TEXT("VECTOR WINGS"),13,WingHUD::White,true);
    TitleText->SetAutoWrapText(true);
    TitleText->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    auto* TitleSlot=Header->AddChildToHorizontalBox(TitleText);
    TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    TitleSlot->SetPadding(FMargin(0,0,9,0));
    TitleSlot->SetVerticalAlignment(VAlign_Center);
    ModeBadge=WidgetTree->ConstructWidget<UWingHUDSurface>();
    ModeBadge->SetRounded(false);
    ModeBadge->SetPadding(FMargin(7,5));
    ModeText=MakeText(TEXT("WING FLIGHT"),9,FLinearColor(.015f,.02f,.025f),true);
    ModeBadge->SetContent(ModeText);
    Header->AddChildToHorizontalBox(ModeBadge)->SetVerticalAlignment(VAlign_Center);
    SourceBadge=WidgetTree->ConstructWidget<UWingHUDSurface>();
    SourceBadge->SetRounded(false);
    SourceBadge->SetPadding(FMargin(6,2));
    SourceText=MakeText(TEXT("FUEL"),9,WingHUD::White,true);
    auto* SourceRow=WidgetTree->ConstructWidget<UHorizontalBox>();
    auto* IconSpace=WidgetTree->ConstructWidget<USpacer>();
    IconSpace->SetSize(FVector2D(20,18));
    SourceRow->AddChildToHorizontalBox(IconSpace);
    SourceRow->AddChildToHorizontalBox(SourceText);
    SourceBadge->SetContent(SourceRow);
    auto* SourceSlot=Header->AddChildToHorizontalBox(SourceBadge);
    SourceSlot->SetPadding(FMargin(7,0,0,0));
    SourceSlot->SetVerticalAlignment(VAlign_Center);
    Stack->AddChildToVerticalBox(Header)->SetPadding(FMargin(0,0,0,10));

    InstrumentBar=WidgetTree->ConstructWidget<UWingHUDSurface>();
    InstrumentBar->SetStyle(WingHUD::KeyFill,WingHUD::Outline,7.f,.85f);
    InstrumentBar->SetGradient(FLinearColor(.02f,.029f,.04f,.98f),FLinearColor(.004f,.009f,.016f,.98f));
    InstrumentBar->SetPadding(FMargin(4,7));
    auto* Metrics=WidgetTree->ConstructWidget<UHorizontalBox>();
    MetricTopLabels.Reset();MetricInlineLabels.Reset();
    const auto AddMetric=[&](const FString& Label,FLinearColor Color,UTextBlock*& Value)
    {
        auto* MetricStack=WidgetTree->ConstructWidget<UVerticalBox>();
        auto* TopLabel=MakeText(Label,9,WingHUD::White,true);
        MetricTopLabels.Add(TopLabel);
        MetricStack->AddChildToVerticalBox(TopLabel)->SetHorizontalAlignment(HAlign_Center);
        auto* NumberRow=WidgetTree->ConstructWidget<UHorizontalBox>();
        if(Label==TEXT("VERTICAL"))
        {
            VerticalArrow=WidgetTree->ConstructWidget<USpacer>();
            VerticalArrow->SetSize(FVector2D(19,24));
            NumberRow->AddChildToHorizontalBox(VerticalArrow)->SetVerticalAlignment(VAlign_Center);
        }
        auto* InlineLabel=MakeText(Label,9,WingHUD::White,true);
        MetricInlineLabels.Add(InlineLabel);
        auto* CaptionSlot=NumberRow->AddChildToHorizontalBox(InlineLabel);
        CaptionSlot->SetVerticalAlignment(VAlign_Center);
        CaptionSlot->SetPadding(FMargin(0,0,8,0));
        Value=MakeText(TEXT("0.0"),25,Color,true);
        NumberRow->AddChildToHorizontalBox(Value)->SetVerticalAlignment(VAlign_Center);
        auto* Unit=NumberRow->AddChildToHorizontalBox(MakeText(TEXT("m/s"),10,WingHUD::White));
        Unit->SetVerticalAlignment(VAlign_Center);
        Unit->SetPadding(FMargin(4,5,0,0));
        MetricStack->AddChildToVerticalBox(NumberRow)->SetHorizontalAlignment(HAlign_Center);
        auto* Slot=Metrics->AddChildToHorizontalBox(MetricStack);
        Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        return Slot;
    };
    UTextBlock* Speed=nullptr;
    UTextBlock* Vertical=nullptr;
    AddMetric(TEXT("SPEED"),WingHUD::White,Speed)->SetPadding(FMargin(3,0));
    AddMetric(TEXT("VERTICAL"),WingHUD::Cyan,Vertical)->SetPadding(FMargin(3,0));
    SpeedText=Speed;VerticalText=Vertical;
    InstrumentBar->SetContent(Metrics);
    Stack->AddChildToVerticalBox(InstrumentBar);

    StatusText=MakeText(TEXT(""),9,WingHUD::Muted);
    StatusText->SetAutoWrapText(true);
    StatusText->SetJustification(ETextJustify::Center);
    Stack->AddChildToVerticalBox(StatusText)->SetPadding(FMargin(2,5,2,0));
    Controls=WidgetTree->ConstructWidget<UVerticalBox>();
    Stack->AddChildToVerticalBox(Controls)->SetPadding(FMargin(0,9,0,0));
    ModeSwitch=WidgetTree->ConstructWidget<UWingHUDSurface>();
    ModeSwitch->SetStyle(WingHUD::KeyFill,WingHUD::Orange,7.f,1.2f);
    ModeSwitch->SetGradient(FLinearColor(.019f,.026f,.035f,.98f),FLinearColor(.003f,.006f,.011f,.98f));
    ModeSwitch->SetPadding(FMargin(12,6,39,6));
    Stack->AddChildToVerticalBox(ModeSwitch)->SetPadding(FMargin(0,10,0,0));
    WidgetTree->RootWidget=PanelSize;
    ControlsSignature.Empty();
    ApplyReadout();
    return Super::RebuildWidget();
}

void UDakotaGliderTelemetryWidget::UpdateReadout(const FWingTelemetryReadout& Data,float Width)
{
    Pending=Data;PanelWidth=FMath::Clamp(Width,260.f,480.f);ApplyReadout();
}

void UDakotaGliderTelemetryWidget::ApplyReadout()
{
    if(!PanelSize) return;
    const bool Narrow=PanelWidth<430.f;
    PanelSize->SetWidthOverride(PanelWidth);
    const float EmblemWidth=PanelWidth<320.f?32.f:Narrow?48.f:72.f;
    EmblemSize->SetWidthOverride(EmblemWidth);
    EmblemSize->SetHeightOverride(EmblemWidth*350.f/1174.f);
    TitleText->SetText(FText::FromString(Pending.Title.ToUpper()));
    TitleText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold",Narrow?11:13));
    ModeText->SetText(FText::FromString(!Pending.Flying?TEXT("READY"):Pending.Hovering?TEXT("HOVER"):
        Narrow?TEXT("FLIGHT"):TEXT("WING FLIGHT")));
    const bool HoverChip=Pending.Flying && Pending.Hovering;
    FLinearColor FrameColor=HoverChip?WingHUD::Cyan:WingHUD::Orange;
    FrameColor.A=.65f;
    OuterPanel->SetOutlineColor(FrameColor);
    const auto SRGB=[](const TCHAR* Hex){return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));};
    const FLinearColor ModeTop=SRGB(HoverChip?TEXT("A5F2F4"):TEXT("FFBC55"));
    const FLinearColor ModeMiddle=SRGB(HoverChip?TEXT("65CED7"):TEXT("F59A26"));
    const FLinearColor ModeBottom=SRGB(HoverChip?TEXT("2A929F"):TEXT("BC6812"));
    ModeBadge->SetStyle(ModeMiddle,ModeMiddle,4.f,.8f);
    ModeBadge->SetThreeStopGradient(ModeTop,ModeMiddle,ModeBottom,.6f);
    ModeBadge->SetEdgeHighlights(FLinearColor(1.f,1.f,1.f,.22f),FLinearColor(0.f,0.f,0.f,.38f));
    SpeedText->SetText(FText::FromString(FString::Printf(TEXT("%.1f"),Pending.Speed)));
    VerticalText->SetText(FText::FromString(FString::Printf(TEXT("%+.1f"),Pending.VerticalSpeed)));
    const int32 NumberSize=PanelWidth<290.f?15:PanelWidth<320.f?18:Narrow?23:25;
    SpeedText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold",NumberSize));
    VerticalText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold",NumberSize));
    VerticalArrow->SetSize(Narrow?FVector2D(13,20):FVector2D(19,24));
    // Inline captions match concept C; narrow layouts retain stacked captions.
    for(UTextBlock* Label:MetricTopLabels) Label->SetVisibility(Narrow?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
    for(UTextBlock* Label:MetricInlineLabels) Label->SetVisibility(Narrow?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible);
    const bool Grid=Pending.Vector && Pending.Grid;
    const bool NoPower=Pending.Powered && !Grid && !Pending.HasFuel;
    SourceBadge->SetVisibility(Pending.Powered?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
    SourceText->SetText(FText::FromString(Grid?TEXT("GRID"):NoPower?TEXT("EMPTY"):TEXT("FUEL")));
    const FLinearColor SourceColor=Grid?WingHUD::Cyan:NoPower?WingHUD::Orange:WingHUD::White;
    SourceText->SetColorAndOpacity(FSlateColor(SourceColor));
    SourceBadge->SetStyle(WingHUD::KeyFill,SourceColor*.75f,4.f,.8f);
    SourceBadge->SetGradient(FLinearColor(.023f,.03f,.04f,.98f),FLinearColor(.012f,.018f,.026f,.98f));
    FString Status;
    bool Warning=false;
    if(!Pending.Flying) Status=TEXT("DEPLOY WHILE DESCENDING");
    else if(Pending.Hovering)
    {
        if(Grid)
        {
            Warning=Pending.GridDistance>=.5f;
            Status=FString::Printf(TEXT("GRID SIGNAL %.0f%%%s"),(1.f-Pending.GridDistance)*100.f,
                Warning?TEXT("  /  RANGE WARNING"):TEXT(""));
        }
        else if(!Pending.HasFuel){Status=FString::Printf(TEXT("SUPPORT LOST / HOLD %s TO SLOW FALL"),*Pending.JumpKey);Warning=true;}
    }
    else if(Pending.Airbraking) Status=TEXT("AIRBRAKE");
    else if(Pending.Boosting) Status=TEXT("BOOST ACTIVE");
    else if(NoPower){Status=TEXT("NO FUEL / GLIDING");Warning=true;}
    StatusText->SetText(FText::FromString(Status));
    StatusText->SetVisibility(Status.IsEmpty()?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible);
    StatusText->SetColorAndOpacity(FSlateColor(Warning?WingHUD::Orange:WingHUD::Muted));
    const FString Signature=FString::Printf(TEXT("%d%d%d%d|%s|%s|%s|%s|%s|%s|%.0f"),Pending.Flying,Pending.Hovering,
        Pending.Powered,Pending.Vector,*Pending.JumpKey,*Pending.CrouchKey,*Pending.BoostKey,
        *Pending.PitchKeys,*Pending.TurnKeys,*Pending.MoveKeys,PanelWidth);
    if(Signature!=ControlsSignature){ControlsSignature=Signature;RebuildControls();}
}

void UDakotaGliderTelemetryWidget::RebuildControls()
{
    Controls->ClearChildren();
    const auto NewRow=[&]()
    {
        auto* Row=WidgetTree->ConstructWidget<UWrapBox>();
        Row->SetExplicitWrapSize(true);Row->SetWrapSize(PanelWidth-28.f);
        Row->SetHorizontalAlignment(HAlign_Center);
        Row->SetInnerSlotPadding(FVector2D(18,7));
        Controls->AddChildToVerticalBox(Row)->SetPadding(FMargin(0,0,0,6));
        return Row;
    };
    auto* Row=NewRow();
    auto Add=[&](const FString& Key,const FString& Action){Row->AddChildToWrapBox(MakeHint(Key,Action));};
    if(!Pending.Flying)
    {
        Add(Pending.JumpKey,TEXT("Deploy in air"));
        if(Pending.Vector) Add(Pending.JumpKey+TEXT(" HOLD"),TEXT("Start hover"));
    }
    else if(Pending.Hovering)
    {
        Add(Pending.MoveKeys,TEXT("Move"));Add(Pending.JumpKey,TEXT("Ascend"));Add(Pending.CrouchKey,TEXT("Descend"));
        Row=NewRow();Add(Pending.BoostKey,TEXT("Faster"));Add(Pending.CrouchKey+TEXT(" \u00d72"),TEXT("Exit hover"));
    }
    else
    {
        Add(Pending.PitchKeys,TEXT("Pitch"));Add(Pending.TurnKeys,TEXT("Turn"));Add(Pending.JumpKey,TEXT("Airbrake"));
        Row=NewRow();Add(Pending.CrouchKey,TEXT("Retract"));
        if(Pending.Powered) Add(Pending.BoostKey,TEXT("Boost"));
    }
    ModeSwitch->SetVisibility(Pending.Vector && Pending.Flying?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
    ModeSwitch->SetOutlineColor(Pending.Hovering?WingHUD::Orange:WingHUD::Cyan);
    ModeSwitch->SetContent(MakeHint(Pending.JumpKey+TEXT(" \u00d73"),Pending.Hovering?TEXT("Switch to flight"):TEXT("Switch to hover"),true));
}

int32 UDakotaGliderTelemetryWidget::NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,
    const FSlateRect& CullingRect,FSlateWindowElementList& Elements,int32 Layer,
    const FWidgetStyle& Style,bool ParentEnabled) const
{
    const int32 Top=Super::NativePaint(Args,Geometry,CullingRect,Elements,Layer,Style,ParentEnabled)+1;
    auto Line=[&](const FGeometry& G,const TArray<FVector2D>& Points,float Thickness,FLinearColor Color)
    {
        FSlateDrawElement::MakeLines(Elements,Top,G.ToPaintGeometry(),Points,ESlateDrawEffect::None,
            Color*Style.GetColorAndOpacityTint(),true,Thickness);
    };
    const FGeometry& Bar=InstrumentBar->GetCachedGeometry();
    const float X=Bar.GetLocalSize().X*.5f,H=Bar.GetLocalSize().Y;
    Line(Bar,{{X,7},{X,H-7}},.9f,FLinearColor(1.f,.36f,.055f,.6f));

    const auto Fill=[&](const TArray<FVector2D>& Points,FLinearColor Color)
    {
        TArray<FSlateVertex> V;TArray<SlateIndex> I;
        for(const auto& P:Points) V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
            FVector2f(P),FVector2f(.5f,.5f),(Color*Style.GetColorAndOpacityTint()).ToFColor(true)));
        for(int32 N=1;N<Points.Num()-1;++N){I.Add(0);I.Add(N);I.Add(N+1);}
        FSlateDrawElement::MakeCustomVerts(Elements,Top,FSlateApplication::Get().GetRenderer()->GetResourceHandle(
            *FCoreStyle::Get().GetBrush("WhiteBrush")),V,I,nullptr,0,0);
    };
    // A filled arrow has the same visual weight as the numerals, and participates
    // in the centered vertical group rather than being pinned to the column edge.
    const FGeometry& Arrow=VerticalArrow->GetCachedGeometry();
    const FVector2D AC=Geometry.AbsoluteToLocal(Arrow.LocalToAbsolute(Arrow.GetLocalSize()*.5f));
    const float AH=Arrow.GetLocalSize().Y*.46f,AW=Arrow.GetLocalSize().X*.39f;
    const float Sign=Pending.VerticalSpeed<-.05f?1.f:-1.f;
    const float Tip=AC.Y+Sign*AH,Shoulder=AC.Y+Sign*(AH-8.f),Base=AC.Y-Sign*AH;
    Fill({{AC.X,Tip},{AC.X+AW,Shoulder},{AC.X-AW,Shoulder}},WingHUD::Cyan);
    Fill({{AC.X-2.1f,Shoulder},{AC.X+2.1f,Shoulder},{AC.X+2.1f,Base},{AC.X-2.1f,Base}},WingHUD::Cyan);
    if(SourceBadge->GetVisibility()!=ESlateVisibility::Collapsed)
    {
        const FGeometry& G=SourceBadge->GetCachedGeometry();
        const float CY=G.GetLocalSize().Y*.5f;
        const auto& Paths=Pending.Grid?WingHUDIcons::Grid():WingHUDIcons::Fuel();
        const FVector2D Origin(5,CY-9);
        for(const auto& Path:Paths)
        {
            TArray<FVector2D> Points;Points.Reserve(Path.Num());
            for(const FVector2D& P:Path) Points.Add(Origin+P*(18.f/24.f));
            Line(G,Points,18.f/12.f,Pending.Grid?WingHUD::Cyan:WingHUD::White);
        }
    }
    if(ModeSwitch->GetVisibility()!=ESlateVisibility::Collapsed)
    {
        const FGeometry& Footer=ModeSwitch->GetCachedGeometry();
        const float W=Footer.GetLocalSize().X,FH=Footer.GetLocalSize().Y;
        for(int32 I=0;I<3;++I) Line(Footer,{{W-31+I*7,FH*.5f+5},{W-25+I*7,FH*.5f-5}},2.8f,
            Pending.Hovering?WingHUD::Orange:WingHUD::Cyan);
    }
    return Top;
}
