#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Animation/PoseSnapshot.h"
#include "Animation/AnimationAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "Equipment/FGEquipment.h"
#include "DakotaGliderVisualComponent.generated.h"

class ADakotaGliderEquipment;
class AFGCharacterPlayer;
class USkeletalMeshComponent;
class UAnimInstance;
class USkeletalMesh;

/** Post-animation body alignment and local wing hinges; never moves the capsule. */
UCLASS()
class WINGDEVELOPMENT_API UDakotaGliderVisualComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UDakotaGliderVisualComponent();
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* TickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void FinishPresentation(bool Immediate = false);
    void ResumePresentation() { Finishing = false; }
    static FQuat MakeBodyFrame(const FVector& Headward,const FVector& Rightward);
private:
    friend class UDakotaGliderDiagnostics;
    void UpdateCenteredCamera(AFGCharacterPlayer* Character,bool Enabled);
    bool CapturePresentation(ADakotaGliderEquipment* Equipment,AFGCharacterPlayer* Character,USkeletalMeshComponent* Mesh);
    void RestorePresentation();
    void ConfigurePose(ADakotaGliderEquipment* Equipment,USkeletalMeshComponent* Mesh);
    static FQuat MakeStowedMountRotation(const USkeletalMesh* Mesh,FName BackBone);
    static USkeletalMeshComponent* SelectMountMesh(USkeletalMeshComponent* FlightMesh,USkeletalMeshComponent* ActiveMesh,bool FlightPoseActive);
    void UpdateWingMount(ADakotaGliderEquipment* Equipment,USkeletalMeshComponent* Mesh,const FQuat& BodyFrame,float Blend,bool FirstPerson=false);
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> PosedMesh;
    UPROPERTY(Transient) TSubclassOf<UAnimInstance> SavedAnimClass;
    UPROPERTY(Transient) FPoseSnapshot SavedPose;
    TWeakObjectPtr<AFGCharacterPlayer> PosedCharacter;
    TWeakObjectPtr<AFGCharacterPlayer> CenteredCameraCharacter;
    FVector SavedThirdPersonCameraOffset=FVector::ZeroVector;
    TWeakObjectPtr<USkeletalMesh> MountReferenceMesh;
    FName MountReferenceSocket;
    FQuat StowedMountRotation=FQuat::Identity;
    FTransform SavedMeshTransform;
    EAnimationMode::Type SavedAnimationMode = EAnimationMode::AnimationBlueprint;
    EVisibilityBasedAnimTickOption SavedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
    ECameraMode SavedCameraMode = ECameraMode::ECM_FirstPerson;
    FQuat LastAttitude = FQuat::Identity;
    float FlightBlend = 0.f;
    bool PresentationCaptured = false;
    bool CameraCaptured = false;
    bool WasPaused = false;
    bool HadUpdateOptimization = false;
    bool Finishing = false;
};
