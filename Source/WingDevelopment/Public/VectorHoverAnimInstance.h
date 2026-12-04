#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "VectorHoverAnimInstance.generated.h"

class UAnimSequence;
class UAnimBlueprint;
struct FReferenceSkeleton;

/** Post-process body pose. The input graph continues to own weapon and tool animation. */
UCLASS(Transient,Blueprintable)
class WINGDEVELOPMENT_API UVectorHoverAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    UVectorHoverAnimInstance();
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UAnimSequence> IdlePose;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UAnimSequence> ForwardPose;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UAnimSequence> BackwardPose;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UAnimSequence> LeftPose;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UAnimSequence> RightPose;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UAnimSequence> SprintPose;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UAnimSequence> UpPose;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UAnimSequence> DownPose;
    UPROPERTY(Transient) float BlendAlpha = 0.f;
    UPROPERTY(Transient) FVector LocalVelocity = FVector::ZeroVector;
    UPROPERTY(Transient) bool PreserveToolPose = false;
    // First-person tools inherit pelvis/spine transforms as well as arm bones.
    UPROPERTY(Transient) bool LowerBodyOnly = false;

    static bool PreserveInputBone(const FReferenceSkeleton& Skeleton,int32 Bone,bool HasTool,bool LegsOnly=false);
    static void RegisterLocomotionHook();
    static void UnregisterLocomotionHook();

    UFUNCTION(BlueprintCallable,Category="Wing Development|Authoring",meta=(DevelopmentOnly))
    static bool BuildInputGraph(UAnimBlueprint* Blueprint);
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunPoseChecks();
protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
