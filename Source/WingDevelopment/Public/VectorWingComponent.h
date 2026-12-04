#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "VectorWingFlight.h"
#include "VectorWingComponent.generated.h"

class ADakotaGliderEquipment;
class UFGPowerConnectionComponent;
class UFGPowerInfoComponent;
class AFGBuildableRailroadTrack;
class UFGNoise;
class UInputAction;
class APlayerController;
class UVectorHoverAnimInstance;
class USkeletalMeshComponent;
class UAnimInstance;

USTRUCT()
struct FVectorHoverAnimationBinding
{
    GENERATED_BODY()
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Mesh;
    UPROPERTY(Transient) TSubclassOf<UAnimInstance> PreviousOverride;
    UPROPERTY(Transient) TSubclassOf<UAnimInstance> OwnedClass;
    bool PreviouslyDisabled = false;
    bool ExternalOverride = false;
};

/** Energy, input gestures and presentation for the Vector Wings' custom hover mode. */
UCLASS()
class WINGDEVELOPMENT_API UVectorWingComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UVectorWingComponent();
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    void Update(float Dt);
    bool HandleInput(float Dt, bool Jump, bool Crouch, bool CanInput,
        const FVector2D& Movement, bool Sprint, float ViewYaw);
    void RequestHover(bool Hover);
    void SetHovering(bool Hover);
    void Stop();
    void ReleasePower();
    bool IsHovering() const { return Hovering; }
    bool HasGridPower() const { return GridPower; }
    float GetConnectionFraction() const { return FMath::Clamp(ConnectionFraction,0.f,1.f); }
    bool HasSupport() const;
    bool CanSlowFall() const { return HadHoverSupport; }
    FString GetStatusText() const;
    static bool ReadJumpHeld(APlayerController* Controller, UInputAction* Action);
    UPROPERTY(EditDefaultsOnly,Category="Hover animation")
    TSubclassOf<UVectorHoverAnimInstance> FirstPersonHoverAnimation;
    UPROPERTY(EditDefaultsOnly,Category="Hover animation")
    TSubclassOf<UVectorHoverAnimInstance> ThirdPersonHoverAnimation;
private:
    void UpdateAnimations(float Dt);
    void BindAnimation(FVectorHoverAnimationBinding& Binding,USkeletalMeshComponent* Mesh,TSubclassOf<UVectorHoverAnimInstance> Class);
    void ReleaseAnimation(FVectorHoverAnimationBinding& Binding);
    UPROPERTY(Transient) FVectorHoverAnimationBinding FirstPersonAnimation;
    UPROPERTY(Transient) FVectorHoverAnimationBinding ThirdPersonAnimation;
    float HoverPoseWeight = 0.f;
    ADakotaGliderEquipment* Wings() const;
    void UpdatePower();
    void SetPowerSource(UFGPowerConnectionComponent* Source, AFGBuildableRailroadTrack* Track);
    void EnsurePowerConsumer();
    UFUNCTION() void OnRep_Hovering();
    UPROPERTY(ReplicatedUsing=OnRep_Hovering) bool Hovering = false;
    UPROPERTY(Replicated) bool GridPower = false;
    UPROPERTY(Replicated) bool HadHoverSupport = false;
    UPROPERTY(Replicated) float ConnectionFraction = 1.f;
    UPROPERTY(Transient) TObjectPtr<UFGPowerConnectionComponent> PowerConnection;
    UPROPERTY(Transient) TObjectPtr<UFGPowerInfoComponent> PowerInfo;
    UPROPERTY(Transient) TObjectPtr<UFGPowerConnectionComponent> ConnectedSource;
    UPROPERTY(Transient) TObjectPtr<AFGBuildableRailroadTrack> ConnectedTrack;
    UPROPERTY(Transient) TSubclassOf<UFGNoise> HoverNoise;
    VectorWingFlight::FTripleJump JumpSequence;
    double LastCrouchPress = -1.0;
    float JumpHoldTime = 0.f;
    float PowerSearchRemaining = 0.f;
    float DisconnectedTime = 0.f;
    float NoiseRemaining = 0.f;
    bool WasJumpHeld = false;
    bool WasCrouchHeld = false;
    bool InputPrimed = false;
    bool RequireJumpRelease = false;
};
