#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/PoseSnapshot.h"
#include "DakotaGliderPoseAnimInstance.generated.h"

class UAnimSequence;

/** A scoped visual-only loop, blended against the pose captured before flight. */
UCLASS(Transient)
class WINGDEVELOPMENT_API UDakotaGliderPoseAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    UDakotaGliderPoseAnimInstance();
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> FlightLoop;
    UPROPERTY(Transient) FPoseSnapshot EntryPose;
    UPROPERTY(Transient) float FlightWeight = 0.f;
protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
