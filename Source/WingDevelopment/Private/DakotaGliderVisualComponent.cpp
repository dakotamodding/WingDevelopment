#include "DakotaGliderVisualComponent.h"
#include "WingDevelopmentLog.h"
#include "DakotaGliderEquipment.h"
#include "DakotaGliderSettings.h"
#include "DakotaGliderPoseAnimInstance.h"
#include "DakotaGliderWingLayout.h"
#include "FGCharacterPlayer.h"
#include "FGCharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UnrealType.h"

namespace
{
    FVector* CameraOffset(AFGCharacterPlayer* Character,FName Name)
    {
        auto* Property=Character?FindFProperty<FStructProperty>(Character->GetClass(),Name):nullptr;
        return Property && Property->Struct==TBaseStructure<FVector>::Get()
            ? Property->ContainerPtrToValuePtr<FVector>(Character):nullptr;
    }
}

void UDakotaGliderVisualComponent::UpdateCenteredCamera(AFGCharacterPlayer* Character,bool Enabled)
{
    if(CenteredCameraCharacter.IsValid() && (!Enabled || CenteredCameraCharacter.Get()!=Character))
    {
        auto* Previous=CenteredCameraCharacter.Get();
        if(auto* Offset=CameraOffset(Previous,TEXT("mCameraOffset3P"))) *Offset=SavedThirdPersonCameraOffset;
        // A vehicle or another native mode may already own the camera target.
        const auto* Move=Cast<UFGCharacterMovementComponent>(Previous->GetCharacterMovement());
        if(!Previous->IsDrivingVehicle() && (!Move || !Move->IsInHyperPipe())
            && Previous->GetTargetCameraMode()==ECameraMode::ECM_ThirdPerson)
            if(auto* Target=CameraOffset(Previous,TEXT("mTargetCameraOffset"))) Target->Y=SavedThirdPersonCameraOffset.Y;
        CenteredCameraCharacter.Reset();
    }
    if(!Enabled || !Character) return;
    if(auto* Offset=CameraOffset(Character,TEXT("mCameraOffset3P")))
    {
        if(CenteredCameraCharacter.Get()!=Character)
        {
            SavedThirdPersonCameraOffset=*Offset;
            CenteredCameraCharacter=Character;
        }
        // Let the stock spring arm interpolate and resolve camera collision.
        // Preserve its distance, height and forward offset.
        Offset->Y=0.f;
        if(auto* Target=CameraOffset(Character,TEXT("mTargetCameraOffset"))) Target->Y=0.f;
    }
}

UDakotaGliderVisualComponent::UDakotaGliderVisualComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

FQuat UDakotaGliderVisualComponent::MakeBodyFrame(const FVector& Headward,const FVector& Rightward)
{
    if(Headward.SizeSquared()<1.f || FVector::CrossProduct(Headward,Rightward).SizeSquared()<1.f)
        return FRotator(90.f,0.f,0.f).Quaternion();
    // X points along the torso toward the head; Y is anatomical right; Z is the back.
    return FRotationMatrix::MakeFromXY(Headward,Rightward).ToQuat();
}

FQuat UDakotaGliderVisualComponent::MakeStowedMountRotation(const USkeletalMesh* Mesh,FName BackBone)
{
    if(!Mesh) return FQuat::Identity;
    const auto& Skeleton=Mesh->GetRefSkeleton();
    auto ReferenceTransform=[&](FName Bone)
    {
        FTransform Result=FTransform::Identity;
        for(int32 Index=Skeleton.FindBoneIndex(Bone);Index!=INDEX_NONE;Index=Skeleton.GetParentIndex(Index))
            Result=Result*Skeleton.GetRefBonePose()[Index];
        return Result;
    };
    const FQuat BodyFrame=MakeBodyFrame(
        ReferenceTransform(TEXT("neck_01")).GetLocation()-ReferenceTransform(TEXT("spine_01")).GetLocation(),
        ReferenceTransform(TEXT("upperarm_r")).GetLocation()-ReferenceTransform(TEXT("upperarm_l")).GetLocation());
    return (ReferenceTransform(BackBone).GetRotation().Inverse()*BodyFrame).GetNormalized();
}

USkeletalMeshComponent* UDakotaGliderVisualComponent::SelectMountMesh(USkeletalMeshComponent* FlightMesh,USkeletalMeshComponent* ActiveMesh,bool FlightPoseActive)
{
    return !FlightPoseActive && ActiveMesh?ActiveMesh:FlightMesh;
}

void UDakotaGliderVisualComponent::UpdateWingMount(ADakotaGliderEquipment* Equipment,USkeletalMeshComponent* Mesh,const FQuat& BodyFrame,float Blend,bool FirstPerson)
{
    if(!Equipment || !Mesh || !Mesh->GetSkeletalMeshAsset()) return;
    FName BackSocket(TEXT("spine_03"));
    if(!Mesh->DoesSocketExist(BackSocket)) BackSocket=TEXT("spine_01");
    if(!Mesh->DoesSocketExist(BackSocket)) BackSocket=NAME_None;
    if(MountReferenceMesh.Get()!=Mesh->GetSkeletalMeshAsset() || MountReferenceSocket!=BackSocket)
    {
        MountReferenceMesh=Mesh->GetSkeletalMeshAsset();
        MountReferenceSocket=BackSocket;
        StowedMountRotation=MakeStowedMountRotation(Mesh->GetSkeletalMeshAsset(),BackSocket);
    }
    if(Equipment->WingMount->GetAttachParent()!=Mesh || Equipment->WingMount->GetAttachSocketName()!=BackSocket)
    {
        Equipment->WingMount->AttachToComponent(Mesh,FAttachmentTransformRules::SnapToTargetNotIncludingScale,BackSocket);
        // Camera changes propagate visibility from the old body mesh. Restore
        // the equipped wing visibility after following the newly active mesh.
        Equipment->UpdateVisuals(Equipment->GetInstigatorCharacter());
    }
    // At rest, follow the back bone with a fixed local orientation. Shoulder/arm
    // aim offsets and animation resets must not redefine the backpack's axes.
    const float Weight=FMath::Clamp(Blend,0.f,1.f);
    const FQuat MountRotation=Weight>0.f
        ? FQuat::Slerp(StowedMountRotation,Mesh->GetSocketTransform(BackSocket,RTS_Component).GetRotation().Inverse()*BodyFrame,Weight).GetNormalized()
        : StowedMountRotation;
    Equipment->WingMount->SetRelativeRotation(MountRotation);
    const float BackOffset=FirstPerson?DakotaGliderWingLayout::FirstPersonBackOffset:DakotaGliderWingLayout::BackOffset;
    Equipment->WingMount->SetRelativeLocation(MountRotation.RotateVector(FVector(0.f,0.f,BackOffset)));
}

void UDakotaGliderVisualComponent::ConfigurePose(ADakotaGliderEquipment* Equipment,USkeletalMeshComponent* Mesh)
{
    if(!Mesh->GetAnimInstance() || !Mesh->GetAnimInstance()->IsA<UDakotaGliderPoseAnimInstance>())
    {
        Mesh->SetAnimInstanceClass(UDakotaGliderPoseAnimInstance::StaticClass());
        if(auto* Pose = Cast<UDakotaGliderPoseAnimInstance>(Mesh->GetAnimInstance()))
        {
            Pose->FlightLoop = Equipment->FlightPose;
            Pose->EntryPose = SavedPose;
        }
    }
    if(auto* Pose = Cast<UDakotaGliderPoseAnimInstance>(Mesh->GetAnimInstance()))
        Pose->FlightWeight = FlightBlend;
}

bool UDakotaGliderVisualComponent::CapturePresentation(ADakotaGliderEquipment* Equipment,AFGCharacterPlayer* Character,USkeletalMeshComponent* Mesh)
{
    if(!Equipment->FlightPose || !Mesh->GetSkeletalMeshAsset()
        || Equipment->FlightPose->GetSkeleton()!=Mesh->GetSkeletalMeshAsset()->GetSkeleton()) return false;
    PosedMesh = Mesh;
    PosedCharacter = Character;
    SavedMeshTransform = Mesh->GetRelativeTransform();
    SavedAnimationMode = Mesh->GetAnimationMode();
    SavedAnimClass = Mesh->GetAnimClass();
    if(!SavedAnimClass)
        if(auto* Property = FindFProperty<FClassProperty>(Character->GetClass(),TEXT("mAnimInstanceClass")))
            SavedAnimClass = Cast<UClass>(Property->GetObjectPropertyValue_InContainer(Character));
    SavedAnimTickOption = Mesh->VisibilityBasedAnimTickOption;
    WasPaused = Mesh->bPauseAnims;
    HadUpdateOptimization = Mesh->bEnableUpdateRateOptimizations;
    Mesh->SnapshotPose(SavedPose);
    PresentationCaptured = true;
    Finishing = false;
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Mesh->bPauseAnims = false;
    Mesh->bEnableUpdateRateOptimizations = false;
    AddTickPrerequisiteComponent(Mesh);
    if(Character->IsLocallyControlled() && Equipment->UseThirdPersonDuringFlight)
    {
        SavedCameraMode = Character->GetTargetCameraMode();
        CameraCaptured = true;
        Character->TransitionToCameraMode(ECameraMode::ECM_ThirdPerson);
    }
    ConfigurePose(Equipment,Mesh);
    UE_LOG(LogWingDevelopment,Verbose,TEXT("Wing visuals: using %s on %s; snapshot valid %d"),
        *Equipment->FlightPose->GetPathName(),*Mesh->GetName(),SavedPose.bIsValid);
    return true;
}

void UDakotaGliderVisualComponent::FinishPresentation(bool Immediate)
{
    Finishing = true;
    if(Immediate) RestorePresentation();
}

void UDakotaGliderVisualComponent::RestorePresentation()
{
    UpdateCenteredCamera(nullptr,false);
    auto* Character = PosedCharacter.Get();
    if(PosedMesh && PresentationCaptured)
    {
        // Do not overwrite a different animation controller installed by a later system.
        if(PosedMesh->GetAnimInstance() && PosedMesh->GetAnimInstance()->IsA<UDakotaGliderPoseAnimInstance>())
        {
            PosedMesh->SetAnimationMode(SavedAnimationMode);
            if(SavedAnimationMode==EAnimationMode::AnimationBlueprint) PosedMesh->SetAnimInstanceClass(SavedAnimClass);
        }
        if(!PosedMesh->IsSimulatingPhysics()) PosedMesh->SetRelativeRotation(SavedMeshTransform.GetRotation());
        PosedMesh->VisibilityBasedAnimTickOption = SavedAnimTickOption;
        PosedMesh->bPauseAnims = WasPaused;
        PosedMesh->bEnableUpdateRateOptimizations = HadUpdateOptimization;
        RemoveTickPrerequisiteComponent(PosedMesh);
        if(auto* Equipment=Cast<ADakotaGliderEquipment>(GetOwner()))
        {
            // Immediate exits can disable our tick before another frame. Normal
            // exits can reinitialize bones here, invalidating the old body frame.
            auto* MountMesh=SelectMountMesh(PosedMesh,Character?Character->GetMainMesh():nullptr,false);
            const bool FirstPerson=Character && MountMesh==Character->GetMesh1P() && MountMesh!=PosedMesh;
            UpdateWingMount(Equipment,MountMesh,FQuat::Identity,0.f,FirstPerson);
            Equipment->SetWingOpenAmount(0.f);
        }
    }
    if(Character && CameraCaptured && Character->IsLocallyControlled()
        && !Character->IsDrivingVehicle() && !Character->IsRagdolled())
    {
        auto* Move = Cast<UFGCharacterMovementComponent>(Character->GetCharacterMovement());
        auto* Controller = Cast<APlayerController>(Character->GetController());
        if(Controller && Controller->GetViewTarget()==Character && (!Move || !Move->IsInHyperPipe())
            && Character->GetTargetCameraMode()==ECameraMode::ECM_ThirdPerson)
            Character->TransitionToCameraMode(SavedCameraMode);
    }
    PosedMesh = nullptr;
    PosedCharacter.Reset();
    SavedAnimClass = nullptr;
    SavedPose = FPoseSnapshot();
    PresentationCaptured = CameraCaptured = Finishing = false;
    FlightBlend = 0.f;
}

void UDakotaGliderVisualComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime,TickType,TickFunction);
    auto* Equipment = Cast<ADakotaGliderEquipment>(GetOwner());
    auto* Character = Equipment ? Equipment->GetInstigatorCharacter() : nullptr;
    auto* Mesh = Character ? Character->GetMesh3P() : nullptr;
    if(!Equipment || !Character || !Mesh || !Equipment->IsEquipped())
    {
        RestorePresentation();
        return;
    }
    const auto* Move = Cast<UFGCharacterMovementComponent>(Character->GetCharacterMovement());
    if(!Character->IsAliveAndWell() || Character->IsRagdolled() || Character->IsDrivingVehicle()
        || (Move && Move->IsInHyperPipe()))
    {
        RestorePresentation();
        return;
    }
    const bool Flying = Equipment->IsGliding() && !Finishing;
    UpdateCenteredCamera(Character,Flying && Character->IsLocallyControlled()
        && Equipment->UseThirdPersonDuringFlight && UDakotaGliderSettings::GetCenteredFlightCamera(Equipment));
    if(Flying && !PresentationCaptured) CapturePresentation(Equipment,Character,Mesh);
    if(PresentationCaptured && Mesh!=PosedMesh)
    {
        RestorePresentation();
        return;
    }
    // Vehicle exit can overwrite a previous camera transition after the pose
    // was captured. Reassert the flight view only while this player is viewed;
    // keep the original saved mode so walking still restores normally.
    if(Flying && PresentationCaptured && CameraCaptured && Character->IsLocallyControlled()
        && Equipment->UseThirdPersonDuringFlight)
    {
        auto* Controller=Cast<APlayerController>(Character->GetController());
        if(Controller && Controller->GetViewTarget()==Character
            && Character->GetTargetCameraMode()!=ECameraMode::ECM_ThirdPerson)
            Character->TransitionToCameraMode(ECameraMode::ECM_ThirdPerson);
    }
    const float BlendTime = Flying ? 0.35f : 0.25f;
    FlightBlend = FMath::FInterpConstantTo(FlightBlend,Flying?1.f:0.f,FMath::Max(DeltaTime,0.f),1.f/BlendTime);
    if(Flying) LastAttitude = Equipment->GetPresentationAttitude();
    // Evaluate body axes from the loop's current component-space bone positions.
    // This handles both already-prone animations and upright animations without
    // assuming that hypertube mesh rotation is baked into the animation.
    auto BonePoint = [Mesh](FName Name) { return Mesh->GetSocketTransform(Name,RTS_Component).GetLocation(); };
    const FQuat BodyFrame = MakeBodyFrame(BonePoint(TEXT("neck_01"))-BonePoint(TEXT("spine_01")),
        BonePoint(TEXT("upperarm_r"))-BonePoint(TEXT("upperarm_l")));
    if(PresentationCaptured)
    {
        ConfigurePose(Equipment,Mesh);
        FQuat NormalWorld = SavedMeshTransform.GetRotation();
        if(auto* Parent = Mesh->GetAttachParent()) NormalWorld = Parent->GetComponentQuat()*NormalWorld;
        const FQuat FlightWorld = LastAttitude*BodyFrame.Inverse();
        Mesh->SetWorldRotation(FQuat::Slerp(NormalWorld,FlightWorld,FlightBlend).GetNormalized());
        if(!Flying && FlightBlend<=0.f) RestorePresentation();
    }
    // Stock AFGEquipment::OnCameraModeChanged attaches to GetMainMesh(). The
    // inactive 3P mesh has its animation cleared in first person, so a folded
    // backpack must follow the active 1P body instead of that hidden mesh.
    auto* MountMesh=SelectMountMesh(Mesh,Character->GetMainMesh(),Flying || PresentationCaptured);
    const bool FirstPerson=MountMesh==Character->GetMesh1P() && MountMesh!=Mesh;
    UpdateWingMount(Equipment,MountMesh,BodyFrame,FlightBlend,FirstPerson);
    Equipment->SetWingOpenAmount(FlightBlend);
}

void UDakotaGliderVisualComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    RestorePresentation();
    Super::EndPlay(Reason);
}
