#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DakotaGliderTelemetryWidget.generated.h"

class UTextBlock;
class UBorder;
class USizeBox;
class UWrapBox;
class UVerticalBox;
class UWingHUDSurface;
class USpacer;
class UTexture2D;

/** Presentation snapshot; the equipment remains responsible for gameplay state. */
struct FWingTelemetryReadout
{
    FString Title;
    float Speed = 0.f;
    float VerticalSpeed = 0.f;
    float GridDistance = 0.f;
    bool Flying = false;
    bool Hovering = false;
    bool Powered = false;
    bool Vector = false;
    bool Grid = false;
    bool HasFuel = false;
    bool Boosting = false;
    bool Airbraking = false;
    FString JumpKey = TEXT("UNBOUND");
    FString CrouchKey = TEXT("UNBOUND");
    FString BoostKey = TEXT("UNBOUND");
    FString PitchKeys = TEXT("UNBOUND");
    FString TurnKeys = TEXT("UNBOUND");
    FString MoveKeys = TEXT("UNBOUND");
};

/** Compact industrial flight instruments with a content-sized controls drawer. */
UCLASS()
class WINGDEVELOPMENT_API UDakotaGliderTelemetryWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    UDakotaGliderTelemetryWidget(const FObjectInitializer& ObjectInitializer);
    void UpdateReadout(const FWingTelemetryReadout& Data, float Width = 480.f);
#if WITH_EDITOR
    UFUNCTION(BlueprintCallable, Category="Wing Development|Testing")
    static FString RenderPreviews(UWorld* World, const FString& Directory);
#endif
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
        const FSlateRect& CullingRect, FSlateWindowElementList& Elements, int32 Layer,
        const FWidgetStyle& Style, bool ParentEnabled) const override;
private:
    void ApplyReadout();
    void RebuildControls();
    UTextBlock* MakeText(const FString& Text, int32 Size, FLinearColor Color, bool Bold=false);
    UBorder* MakeHint(const FString& Key, const FString& Action, bool Prominent=false);
    UPROPERTY(Transient) TObjectPtr<USizeBox> PanelSize;
    UPROPERTY(Transient) TObjectPtr<UWingHUDSurface> OuterPanel;
    UPROPERTY() TObjectPtr<UTexture2D> EmblemTexture;
    UPROPERTY(Transient) TObjectPtr<USizeBox> EmblemSize;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> TitleText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> ModeText;
    UPROPERTY(Transient) TObjectPtr<UWingHUDSurface> ModeBadge;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> SourceText;
    UPROPERTY(Transient) TObjectPtr<UWingHUDSurface> SourceBadge;
    UPROPERTY(Transient) TObjectPtr<USpacer> VerticalArrow;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> SpeedText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> VerticalText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;
    UPROPERTY(Transient) TObjectPtr<UVerticalBox> Controls;
    UPROPERTY(Transient) TObjectPtr<UWingHUDSurface> InstrumentBar;
    UPROPERTY(Transient) TObjectPtr<UWingHUDSurface> ModeSwitch;
    UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> MetricTopLabels;
    UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> MetricInlineLabels;
    FWingTelemetryReadout Pending;
    FString ControlsSignature;
    float PanelWidth = 480.f;
};
