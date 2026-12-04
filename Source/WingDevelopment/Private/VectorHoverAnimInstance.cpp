#include "VectorHoverAnimInstance.h"
#include "VectorWingFlight.h"
#include "DakotaGliderEquipment.h"
#include "FGAnimPlayer.h"
#include "FGCharacterPlayer.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_LinkedInputPose.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "Patching/NativeHookManager.h"

namespace
{
    FDelegateHandle LocomotionHook;

    class FVectorHoverPoseProxy final : public FAnimInstanceProxy
    {
    public:
        explicit FVectorHoverPoseProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

        virtual void PreUpdate(UAnimInstance* Instance,float Dt) override
        {
            FAnimInstanceProxy::PreUpdate(Instance,Dt);
            const auto* Hover=CastChecked<UVectorHoverAnimInstance>(Instance);
            Input=Instance->GetLinkedInputPoseNode();
            Alpha=FMath::Clamp(Hover->BlendAlpha,0.f,1.f);
            Velocity=Hover->LocalVelocity;
            KeepTools=Hover->PreserveToolPose;
            LegsOnly=Hover->LowerBodyOnly;
            Idle=Hover->IdlePose;
            Forward=Hover->ForwardPose;
            Backward=Hover->BackwardPose;
            Left=Hover->LeftPose;
            Right=Hover->RightPose;
            Sprint=Hover->SprintPose;
            Up=Hover->UpPose;
            Down=Hover->DownPose;
            Time+=FMath::Max(Dt,0.f);
        }

        virtual bool Evaluate(FPoseContext& Output) override
        {
            if(Input) Input->Evaluate_AnyThread(Output);
            else Output.ResetToRefPose();
            if(Alpha<=0.f || !Idle) return true;
            FPoseContext Hover(Output);
            Hover.ResetToRefPose();
            Sample(Idle,Hover);
            const float Speed=Velocity.Size2D();
            const float Motion=FMath::Clamp(Speed/VectorWingFlight::HoverSpeed,0.f,1.f);
            const float Sum=FMath::Abs(Velocity.X)+FMath::Abs(Velocity.Y);
            if(Sum>1.f)
            {
                const float ForwardWeight=FMath::Abs(Velocity.X)/Sum;
                FPoseContext Direction(Output);
                Direction.ResetToRefPose();
                if(Forward && Forward->IsValidAdditive())
                {
                    Sample(Idle,Direction);
                    Apply(Velocity.X>=0.f?Forward:Backward,ForwardWeight,Direction);
                    Apply(Velocity.Y>=0.f?Right:Left,1.f-ForwardWeight,Direction);
                }
                else
                {
                    Sample(Velocity.X>=0.f?Forward:Backward,Direction);
                    Apply(Velocity.Y>=0.f?Right:Left,1.f-ForwardWeight,Direction);
                }
                const float SprintWeight=FMath::Clamp(
                    (Speed-VectorWingFlight::HoverSpeed)/(VectorWingFlight::HoverSpeed*(VectorWingFlight::SprintMultiplier-1.f)),0.f,1.f);
                if(Velocity.X>0.f) Apply(Sprint,SprintWeight*ForwardWeight,Direction);
                Blend(Direction,Hover,Motion,Hover);
            }
            Apply(Velocity.Z>=0.f?Up:Down,FMath::Clamp(FMath::Abs(Velocity.Z)/500.f,0.f,1.f),Hover);

            const auto& Bones=Output.Pose.GetBoneContainer();
            const auto& ReferenceSkeleton=Bones.GetReferenceSkeleton();
            for(FCompactPoseBoneIndex Index : Output.Pose.ForEachBoneIndex())
            {
                const int32 Bone=Bones.GetBoneIndicesArray()[Index.GetInt()];
                if(UVectorHoverAnimInstance::PreserveInputBone(ReferenceSkeleton,Bone,KeepTools,LegsOnly)) continue;
                FTransform Blended;
                Blended.Blend(Output.Pose[Index],Hover.Pose[Index],Alpha);
                Blended.NormalizeRotation();
                Output.Pose[Index]=Blended;
            }
            // Curves and custom attributes continue to come from the live input
            // so tool montages, facial animation and equipment controls survive.
            return true;
        }
    private:
        void Sample(UAnimSequence* Sequence,FPoseContext& Pose) const
        {
            if(!Sequence) return;
            const double Length=Sequence->GetPlayLength();
            FAnimationPoseData Data(Pose);
            Sequence->GetAnimationPose(Data,FAnimExtractContext(Length>0.0?FMath::Fmod(Time,Length):0.0,false));
        }

        static void Blend(FPoseContext& A,FPoseContext& B,float Weight,FPoseContext& Result)
        {
            FPoseContext Combined(Result);
            FAnimationPoseData AData(A),BData(B),CombinedData(Combined);
            FAnimationRuntime::BlendTwoPosesTogether(AData,BData,Weight,CombinedData);
            Result.Pose.CopyBonesFrom(Combined.Pose);
            Result.Curve.CopyFrom(Combined.Curve);
            Result.CustomAttributes=MoveTemp(Combined.CustomAttributes);
        }

        void Apply(UAnimSequence* Sequence,float Weight,FPoseContext& Pose) const
        {
            if(!Sequence || Weight<=0.f) return;
            FPoseContext Sampled(Pose);
            Sampled.ResetToRefPose();
            Sample(Sequence,Sampled);
            if(Sequence->IsValidAdditive())
            {
                FAnimationPoseData BaseData(Pose),AdditiveData(Sampled);
                FAnimationRuntime::AccumulateAdditivePose(BaseData,AdditiveData,Weight,Sequence->GetAdditiveAnimType());
                Pose.Pose.NormalizeRotations();
            }
            else Blend(Sampled,Pose,Weight,Pose);
        }

        FAnimNode_LinkedInputPose* Input=nullptr;
        UAnimSequence* Idle=nullptr;
        UAnimSequence* Forward=nullptr;
        UAnimSequence* Backward=nullptr;
        UAnimSequence* Left=nullptr;
        UAnimSequence* Right=nullptr;
        UAnimSequence* Sprint=nullptr;
        UAnimSequence* Up=nullptr;
        UAnimSequence* Down=nullptr;
        FVector Velocity=FVector::ZeroVector;
        double Time=0.0;
        float Alpha=0.f;
        bool KeepTools=false;
        bool LegsOnly=false;
    };
}

UVectorHoverAnimInstance::UVectorHoverAnimInstance()
{
    RootMotionMode=ERootMotionMode::NoRootMotionExtraction;
}

bool UVectorHoverAnimInstance::PreserveInputBone(const FReferenceSkeleton& Skeleton,int32 Bone,bool HasTool,bool LegsOnly)
{
    if(LegsOnly)
    {
        // Leave the complete tool parent chain and independent IK roots intact.
        // Masking only clavicles preserves local arm poses but still moves them
        // when the overlay changes their pelvis/spine ancestors.
        for(int32 Current=Bone;Current!=INDEX_NONE;Current=Skeleton.GetParentIndex(Current))
        {
            const FName Name=Skeleton.GetBoneName(Current);
            if(Name==TEXT("thigh_l") || Name==TEXT("thigh_r")) return false;
        }
        return true;
    }
    for(int32 Current=Bone;Current!=INDEX_NONE;Current=Skeleton.GetParentIndex(Current))
    {
        const FName Name=Skeleton.GetBoneName(Current);
        if(Name==TEXT("neck_01") || Name==TEXT("head") || Name==TEXT("ik_hand_root")
            || Name==TEXT("camera")) return true;
        if(HasTool && (Name==TEXT("clavicle_l") || Name==TEXT("clavicle_r"))) return true;
    }
    return false;
}

FAnimInstanceProxy* UVectorHoverAnimInstance::CreateAnimInstanceProxy()
{
    return new FVectorHoverPoseProxy(this);
}

void UVectorHoverAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete Proxy;
}

void UVectorHoverAnimInstance::RegisterLocomotionHook()
{
#if !WITH_EDITOR
    if(LocomotionHook.IsValid()) return;
    LocomotionHook=SUBSCRIBE_METHOD_VIRTUAL_AFTER(UFGAnimPlayer::NativeUpdateAnimation,
        GetMutableDefault<UFGAnimPlayer>(),[](UFGAnimPlayer* Animation,float)
        {
            AFGCharacterPlayer* Player=Animation->mCharacter;
            const auto* Wings=Player?Cast<ADakotaGliderEquipment>(Player->GetEquipmentInSlot(EEquipmentSlot::ES_BACK)):nullptr;
            if(!Wings || !Wings->IsEquipped() || !Wings->IsHovering()) return;
            // Only the animation inputs are stationary. The hover overlay reads
            // the actual velocity independently and supplies airborne motion.
            Animation->mSpeed=Animation->mSpeedLastFrame=0.f;
            Animation->mAccelerationVectorLength=0.f;
            Animation->mVelocity=FVector::ZeroVector;
            Animation->mVelocityLocalNormalized=FVector::ZeroVector;
            Animation->mAccelerationLocalNormalized=FVector::ZeroVector;
            Animation->mIsStandingStill=true;
            Animation->mIsAccelerating=false;
        });
#endif
}

void UVectorHoverAnimInstance::UnregisterLocomotionHook()
{
#if !WITH_EDITOR
    if(LocomotionHook.IsValid())
    {
        UNSUBSCRIBE_METHOD(UFGAnimPlayer::NativeUpdateAnimation,LocomotionHook);
        LocomotionHook.Reset();
    }
#endif
}
