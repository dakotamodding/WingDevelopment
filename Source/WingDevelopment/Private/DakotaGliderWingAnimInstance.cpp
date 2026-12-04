#include "DakotaGliderWingAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"

namespace
{
    class FGliderWingPoseProxy final : public FAnimInstanceProxy
    {
    public:
        explicit FGliderWingPoseProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
        virtual void PreUpdate(UAnimInstance* Instance,float DeltaSeconds) override
        {
            FAnimInstanceProxy::PreUpdate(Instance,DeltaSeconds);
            const auto* Wings=CastChecked<UDakotaGliderWingAnimInstance>(Instance);
            Sequence=Wings->Deployment;
            Time=Sequence?FMath::Clamp(Wings->OpenAmount,0.f,1.f)*Sequence->GetPlayLength():0.;
        }
        virtual bool Evaluate(FPoseContext& Output) override
        {
            Output.ResetToRefPose();
            if(Sequence)
            {
                FAnimationPoseData PoseData(Output);
                Sequence->GetAnimationPose(PoseData,FAnimExtractContext(Time,false));
            }
            return true;
        }
    private:
        UAnimSequence* Sequence=nullptr; // Retained by the instance's UPROPERTY.
        double Time=0.;
    };
}

UDakotaGliderWingAnimInstance::UDakotaGliderWingAnimInstance()
{
    RootMotionMode=ERootMotionMode::NoRootMotionExtraction;
}
FAnimInstanceProxy* UDakotaGliderWingAnimInstance::CreateAnimInstanceProxy()
{
    return new FGliderWingPoseProxy(this);
}
void UDakotaGliderWingAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete Proxy;
}
