#include "WingHUDSurface.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SNullWidget.h"

class SWingHUDSurface : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SWingHUDSurface) {}
        SLATE_DEFAULT_SLOT(FArguments,Content)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args){ChildSlot[Args._Content.Widget];}
    void SetChild(const TSharedRef<SWidget>& Child){ChildSlot[Child];}
    void Configure(FLinearColor Fill,FLinearColor Bottom,FLinearColor Outline,float Cut,float Stroke,bool Accent,bool Rounded,FMargin Padding)
    {
        FillColor=Fill;BottomColor=Bottom;OutlineColor=Outline;CornerCut=Cut;LineWidth=Stroke;IndustrialAccent=Accent;RoundedCorners=Rounded;
        ChildSlot.Padding(Padding);
        Invalidate(EInvalidateWidgetReason::Paint | EInvalidateWidgetReason::Layout);
    }
    void SetGradientDetails(FLinearColor Middle,float Position,bool ThreeStops,FLinearColor Highlight,FLinearColor Shadow)
    {
        MiddleColor=Middle;MiddlePosition=Position;ThreeStopGradient=ThreeStops;EdgeHighlight=Highlight;EdgeShadow=Shadow;
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    virtual int32 OnPaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& Culling,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle& Style,bool Enabled) const override
    {
        const FVector2D Size=Geometry.GetLocalSize();
        const float W=Size.X,H=Size.Y;
        const float C=FMath::Min3(CornerCut,W*.25f,H*.25f);
        TArray<FVector2D> Points;
        if(RoundedCorners)
        {
            const FVector2D Centers[]={{C,C},{W-C,C},{W-C,H-C},{C,H-C}};
            for(int32 Corner=0;Corner<4;++Corner) for(int32 Step=0;Step<=5;++Step)
            {
                const float Angle=PI+Corner*PI*.5f+Step*PI*.1f;
                Points.Add(Centers[Corner]+FVector2D(FMath::Cos(Angle)*C,FMath::Sin(Angle)*C));
            }
        }
        else Points={{C,0},{W-C,0},{W,C},{W,H-C},{W-C,H},{C,H},{0,H-C},{0,C}};
        TArray<FSlateVertex> Vertices;
        TArray<SlateIndex> Indices;
        const auto AppendPolygon=[&](const TArray<FVector2D>& Polygon)
        {
            const int32 Start=Vertices.Num();
            for(const FVector2D& P:Polygon)
            {
                const float T=FMath::Clamp(float(P.Y/FMath::Max(1.f,H)),0.f,1.f);
                FLinearColor Color=ThreeStopGradient
                    ? (T<=MiddlePosition?FMath::Lerp(FillColor,MiddleColor,T/MiddlePosition)
                        :FMath::Lerp(MiddleColor,BottomColor,(T-MiddlePosition)/(1.f-MiddlePosition)))
                    : FMath::Lerp(FillColor,BottomColor,T);
                Color*=Style.GetColorAndOpacityTint();
                Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
                    FVector2f(P),FVector2f(.5f,.5f),Color.ToFColor(true)));
            }
            for(int32 I=1;I<Polygon.Num()-1;++I){Indices.Add(Start);Indices.Add(Start+I);Indices.Add(Start+I+1);}
        };
        if(ThreeStopGradient)
        {
            // A real row of vertices at the middle stop is required; assigning
            // colors only to perimeter corners would reduce this to two stops.
            const float Split=H*MiddlePosition;
            const auto Clip=[&](bool Upper)
            {
                TArray<FVector2D> Result;
                FVector2D Previous=Points.Last();
                bool WasInside=Upper?Previous.Y<=Split:Previous.Y>=Split;
                for(const FVector2D& Current:Points)
                {
                    const bool Inside=Upper?Current.Y<=Split:Current.Y>=Split;
                    if(Inside!=WasInside)
                    {
                        const float T=(Split-Previous.Y)/(Current.Y-Previous.Y);
                        Result.Add(FMath::Lerp(Previous,Current,T));
                    }
                    if(Inside) Result.Add(Current);
                    Previous=Current;WasInside=Inside;
                }
                return Result;
            };
            AppendPolygon(Clip(true));AppendPolygon(Clip(false));
        }
        else AppendPolygon(Points);
        const auto Handle=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
        FSlateDrawElement::MakeCustomVerts(Elements,Layer,Handle,Vertices,Indices,nullptr,0,0);
        const int32 Top=SCompoundWidget::OnPaint(Args,Geometry,Culling,Elements,Layer+1,Style,Enabled)+1;
        auto Edge=Points;Edge.Add(Points[0]);
        FSlateDrawElement::MakeLines(Elements,Top,Geometry.ToPaintGeometry(),Edge,ESlateDrawEffect::None,
            OutlineColor*Style.GetColorAndOpacityTint(),true,LineWidth);
        if(EdgeHighlight.A>0.f)
            FSlateDrawElement::MakeLines(Elements,Top,Geometry.ToPaintGeometry(),
                TArray<FVector2D>{{.5f,C},{C,.5f},{W-C,.5f},{W-.5f,C}},ESlateDrawEffect::None,
                EdgeHighlight*Style.GetColorAndOpacityTint(),true,.75f);
        if(EdgeShadow.A>0.f)
            FSlateDrawElement::MakeLines(Elements,Top,Geometry.ToPaintGeometry(),
                TArray<FVector2D>{{.5f,H-C},{C,H-.5f},{W-C,H-.5f},{W-.5f,H-C}},ESlateDrawEffect::None,
                EdgeShadow*Style.GetColorAndOpacityTint(),true,1.f);
        if(IndustrialAccent)
        {
            FLinearColor AccentColor=OutlineColor;AccentColor.A=1.f;
            const TArray<FVector2D> Accent={{0,FMath::Min(H-C,34.f)},{0,C},{C,0},{FMath::Min(W-C,110.f),0}};
            FSlateDrawElement::MakeLines(Elements,Top,Geometry.ToPaintGeometry(),Accent,ESlateDrawEffect::None,
                AccentColor*Style.GetColorAndOpacityTint(),true,3.f);
        }
        return Top;
    }
private:
    FLinearColor FillColor,BottomColor,MiddleColor,OutlineColor,EdgeHighlight,EdgeShadow;
    float CornerCut=8.f,LineWidth=1.f;
    bool IndustrialAccent=false;
    bool RoundedCorners=false;
    bool ThreeStopGradient=false;
    float MiddlePosition=.6f;
};

void UWingHUDSurface::SetStyle(FLinearColor Fill,FLinearColor Outline,float Cut,float Stroke,bool Accent)
{
    FillColor=Fill;BottomColor=Fill;ThreeStopGradient=false;OutlineColor=Outline;CornerCut=Cut;LineWidth=Stroke;IndustrialAccent=Accent;ApplyStyle();
}
void UWingHUDSurface::SetGradient(FLinearColor Top,FLinearColor Bottom){FillColor=Top;BottomColor=Bottom;ThreeStopGradient=false;ApplyStyle();}
void UWingHUDSurface::SetThreeStopGradient(FLinearColor Top,FLinearColor Middle,FLinearColor Bottom,float Position)
{
    FillColor=Top;MiddleColor=Middle;BottomColor=Bottom;MiddlePosition=FMath::Clamp(Position,.01f,.99f);ThreeStopGradient=true;ApplyStyle();
}
void UWingHUDSurface::SetEdgeHighlights(FLinearColor Highlight,FLinearColor Shadow){EdgeHighlight=Highlight;EdgeShadow=Shadow;ApplyStyle();}
void UWingHUDSurface::SetOutlineColor(FLinearColor Color){OutlineColor=Color;ApplyStyle();}
void UWingHUDSurface::SetRounded(bool Rounded){RoundedCorners=Rounded;ApplyStyle();}
void UWingHUDSurface::SetPadding(FMargin Padding){ContentPadding=Padding;ApplyStyle();}
void UWingHUDSurface::ApplyStyle()
{
    if(Surface)
    {
        Surface->Configure(FillColor,BottomColor,OutlineColor,CornerCut,LineWidth,IndustrialAccent,RoundedCorners,ContentPadding);
        Surface->SetGradientDetails(MiddleColor,MiddlePosition,ThreeStopGradient,EdgeHighlight,EdgeShadow);
    }
}
TSharedRef<SWidget> UWingHUDSurface::RebuildWidget()
{
    Surface=SNew(SWingHUDSurface)[GetContent()?GetContent()->TakeWidget():SNullWidget::NullWidget];
    ApplyStyle();return Surface.ToSharedRef();
}
void UWingHUDSurface::OnSlotAdded(UPanelSlot*){if(Surface) Surface->SetChild(GetContent()->TakeWidget());}
void UWingHUDSurface::OnSlotRemoved(UPanelSlot*){if(Surface) Surface->SetChild(SNullWidget::NullWidget);}
void UWingHUDSurface::ReleaseSlateResources(bool ReleaseChildren)
{
    Super::ReleaseSlateResources(ReleaseChildren);Surface.Reset();
}
