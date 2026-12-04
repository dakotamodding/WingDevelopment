#pragma once

#include "CoreMinimal.h"
#include "Components/ContentWidget.h"
#include "WingHUDSurface.generated.h"

class SWingHUDSurface;

/** Flat, chamfered instrument surface; its content still uses ordinary UMG layout. */
UCLASS()
class WINGDEVELOPMENT_API UWingHUDSurface : public UContentWidget
{
    GENERATED_BODY()
public:
    void SetStyle(FLinearColor Fill,FLinearColor Outline,float Cut,float Stroke=1.f,bool Accent=false);
    void SetGradient(FLinearColor Top,FLinearColor Bottom);
    void SetThreeStopGradient(FLinearColor Top,FLinearColor Middle,FLinearColor Bottom,float MiddlePosition=.6f);
    void SetEdgeHighlights(FLinearColor Highlight,FLinearColor Shadow);
    void SetOutlineColor(FLinearColor Color);
    void SetRounded(bool Rounded);
    void SetPadding(FMargin Padding);
    virtual void ReleaseSlateResources(bool ReleaseChildren) override;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void OnSlotAdded(UPanelSlot* Slot) override;
    virtual void OnSlotRemoved(UPanelSlot* Slot) override;
private:
    void ApplyStyle();
    FLinearColor FillColor=FLinearColor(.02f,.025f,.03f,.96f);
    FLinearColor BottomColor=FLinearColor(.012f,.015f,.02f,.96f);
    FLinearColor MiddleColor=FLinearColor::Black;
    FLinearColor EdgeHighlight=FLinearColor::Transparent;
    FLinearColor EdgeShadow=FLinearColor::Transparent;
    FLinearColor OutlineColor=FLinearColor(.7f,.75f,.77f,.6f);
    FMargin ContentPadding=FMargin(0);
    float CornerCut=8.f;
    float LineWidth=1.f;
    bool IndustrialAccent=false;
    bool RoundedCorners=false;
    bool ThreeStopGradient=false;
    float MiddlePosition=.6f;
    TSharedPtr<SWingHUDSurface> Surface;
};
