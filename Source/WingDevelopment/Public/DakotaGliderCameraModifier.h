#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "DakotaGliderCameraModifier.generated.h"

class ADakotaGliderEquipment;
class AFGCharacterPlayer;

/** Flight-relative camera rig with half-strength bank and bounded local mouse look. */
UCLASS()
class WINGDEVELOPMENT_API UDakotaGliderCameraModifier : public UCameraModifier
{
    GENERATED_BODY()
public:
    UDakotaGliderCameraModifier();
    virtual bool ProcessViewRotation(AActor* ViewTarget, float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot) override;
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
    void SetEquipment(ADakotaGliderEquipment* Equipment);
    void ReleaseEquipment(ADakotaGliderEquipment* Equipment);
    void FinishFlightView();

    static FRotator AdvanceLookOffset(const FRotator& Offset, const FRotator& InputDelta);
    static FQuat ComposeFlightView(const FQuat& CameraFrame, const FRotator& Offset);
    static FQuat BlendCorrection(const FQuat& Correction, const FQuat& View, float Weight);
    static FRotator MakeExitControlRotation(const FRotator& CameraView);
protected:
    virtual float GetTargetAlpha() override;
private:
    TWeakObjectPtr<ADakotaGliderEquipment> SourceEquipment;
    TWeakObjectPtr<AFGCharacterPlayer> TrackedPlayer;
    FQuat LastCorrection = FQuat::Identity;
    FRotator LookOffset = FRotator::ZeroRotator;
    bool LookTracking = false;
    bool FlightActive = false;
};
