#include "DakotaGliderPoseAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "AnimNodes/AnimNode_PoseSnapshot.h"

namespace
{
    class FGliderPoseProxy final : public FAnimInstanceProxy
    {
    public:
        explicit FGliderPoseProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

        virtual void PreUpdate(UAnimInstance* Instance,float DeltaSeconds) override
        {
            FAnimInstanceProxy::PreUpdate(Instance,DeltaSeconds);
            const auto* Glider = CastChecked<UDakotaGliderPoseAnimInstance>(Instance);
            Sequence = Glider->FlightLoop;
            Weight = FMath::Clamp(Glider->FlightWeight,0.f,1.f);
            if(!SnapshotCopied && Glider->EntryPose.bIsValid)
            {
                Snapshot.Mode = ESnapshotSourceMode::SnapshotPin;
                Snapshot.Snapshot = Glider->EntryPose;
                SnapshotCopied = true;
            }
            Snapshot.PreUpdate(Instance);
            if(Sequence && Sequence->GetPlayLength()>0.f)
                Time = FMath::Fmod(Time+FMath::Max(DeltaSeconds,0.f),Sequence->GetPlayLength());
        }

        virtual bool Evaluate(FPoseContext& Output) override
        {
            Output.ResetToRefPose();
            if(!Sequence) return true;
            FAnimationPoseData FlightData(Output);
            // Sample the original loop without extracting movement or firing tube notifies.
            Sequence->GetAnimationPose(FlightData,FAnimExtractContext(Time,false));
            if(SnapshotCopied && Weight<0.9999f)
            {
                FPoseContext Captured(Output);
                Snapshot.Evaluate_AnyThread(Captured);
                FPoseContext Blended(Output);
                FAnimationPoseData CapturedData(Captured),BlendedData(Blended);
                FAnimationRuntime::BlendTwoPosesTogether(FlightData,CapturedData,Weight,BlendedData);
                Output.Pose.CopyBonesFrom(Blended.Pose);
                Output.Curve.CopyFrom(Blended.Curve);
                Output.CustomAttributes = MoveTemp(Blended.CustomAttributes);
            }
            return true;
        }
    private:
        UAnimSequence* Sequence = nullptr; // Owned by the anim instance's UPROPERTY.
        FAnimNode_PoseSnapshot Snapshot;
        double Time = 0.0;
        float Weight = 0.f;
        bool SnapshotCopied = false;
    };
}

UDakotaGliderPoseAnimInstance::UDakotaGliderPoseAnimInstance()
{
    RootMotionMode = ERootMotionMode::NoRootMotionExtraction;
}

FAnimInstanceProxy* UDakotaGliderPoseAnimInstance::CreateAnimInstanceProxy()
{
    return new FGliderPoseProxy(this);
}

void UDakotaGliderPoseAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete Proxy;
}
