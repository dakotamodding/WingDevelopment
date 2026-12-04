#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "DakotaGliderWingAnimInstance.generated.h"

class UAnimSequence;

/** Explicit wing pose evaluated by the skeletal component's normal animation tick. */
UCLASS(Transient)
class WINGDEVELOPMENT_API UDakotaGliderWingAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    UDakotaGliderWingAnimInstance();
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> Deployment;
    UPROPERTY(Transient) float OpenAmount = 0.f;
protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
