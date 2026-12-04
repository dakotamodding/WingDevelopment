#pragma once

#include "CoreMinimal.h"
#include "Equipment/FGEquipment.h"
#include "Equipment/FGHoverPack.h"
#include "Input/FGBoundMappingContextHandle.h"
#include "DakotaGliderMovementAuthority.h"
#include "DakotaGliderEquipment.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;
class UInputAction;
class UInputMappingContext;
class AFGPlayerController;
class AFGHUD;
class UDakotaGliderMovement;
class UDakotaGliderTelemetryWidget;
class UDakotaGliderCameraModifier;
class UDakotaGliderVisualComponent;
class UDakotaGliderJetpackVisualComponent;
class UDakotaGliderAudioComponent;
class UDakotaGliderCollisionComponent;
class UVectorWingComponent;
class USceneComponent;
class UAnimSequence;
class UStaticMesh;
class USkeletalMesh;
class USkeletalMeshComponent;
class UFGSchematic;
class UFGItemDescriptor;
struct FDisabledInputGate;

USTRUCT(BlueprintType)
struct FWingBoostFuel
{
    GENERATED_BODY()
    // Stable save IDs: 1 Fuel, 2 Turbofuel, 3 Solid, 4 Liquid Biofuel, 5 Rocket, 6 Ionized.
    UPROPERTY(EditAnywhere) int32 FuelId = 0;
    UPROPERTY(EditAnywhere) TSubclassOf<UFGItemDescriptor> FuelClass;
    UPROPERTY(EditAnywhere) float Duration = 5.f;
    UPROPERTY(EditAnywhere,meta=(Units="cm/s^2")) float Acceleration = 800.f;
    UPROPERTY(EditAnywhere) float MaxSpeedMultiplier = 1.35f;
};

USTRUCT()
struct FDakotaWingFuelState
{
    GENERATED_BODY()
    UPROPERTY(SaveGame) float FuelSeconds = 0.f;
    UPROPERTY(SaveGame) int32 CurrentFuel = 1;
    UPROPERTY(SaveGame) int32 SelectedFuel = 0;
};

UCLASS(Blueprintable)
class WINGDEVELOPMENT_API ADakotaGliderEquipment : public AFGEquipment
{
    GENERATED_BODY()
public:
    ADakotaGliderEquipment();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void Equip(AFGCharacterPlayer* Character) override;
    virtual void UnEquip() override;
    virtual void DisableEquipment() override;
    virtual void OnCharacterMovementModeChanged(ACharacter* Character, EMovementMode PreviousMode, uint8 PreviousCustom) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(BlueprintPure, Category="Dakota Glider")
    bool IsGliding() const { return bGliding && !IsHovering(); }
    bool IsFlightActive() const { return bGliding; }
    UFUNCTION(BlueprintPure,Category="Wing Development|Vector Wings")
    bool IsHovering() const;
    bool HasFlightFuel() const;
    bool HasHoverSupport() const;
    virtual float GetCharacterUseDistanceOverride() const override;
    void StopFromMovement();
    void ApplyFlightAttitude(const FQuat& Attitude);
    bool GetLocalFlightCameraFrame(FQuat& OutFrame) const;
    FQuat GetPresentationAttitude() const;
    virtual void GetSupportedConsumableTypes(TArray<TSubclassOf<UFGItemDescriptor>>& OutTypes) const override;
    virtual TSubclassOf<UFGItemDescriptor> GetSelectedConsumableType() const override;
    virtual void SetSelectedConsumableType(TSubclassOf<UFGItemDescriptor> Type) override;
    virtual void LoadFromItemState_Implementation(const FFGDynamicStruct& State) override;
    virtual FFGDynamicStruct SaveToItemState_Implementation() const override;
    /** Values exposed through the game's equipment-slot HUD Blueprint interface. */
    UFUNCTION(BlueprintPure, Category="Dakota Glider|Fuel HUD")
    TSubclassOf<UFGItemDescriptor> GetWingHUDFuelClass() const;
    UFUNCTION(BlueprintPure, Category="Dakota Glider|Fuel HUD")
    double GetWingHUDFuelPercent() const;
    UFUNCTION(BlueprintPure, Category="Dakota Glider|Fuel HUD")
    bool GetWingHUDIsBurningFuel() const;
    UFUNCTION(BlueprintPure,Category="Wing Development|HUD")
    bool ShouldShowHoverPowerHUD() const;
    UFUNCTION(BlueprintPure,Category="Wing Development|HUD")
    double GetWingHUDHoverDistance() const;
    UFUNCTION(BlueprintPure,Category="Wing Development|HUD")
    bool GetWingHUDHoverHasPower() const;
    UFUNCTION(BlueprintPure,Category="Wing Development|HUD")
    EHoverPackMode GetWingHUDHoverMode() const;
    UFUNCTION(BlueprintPure,Category="Wing Development|Fuel")
    TArray<TSubclassOf<UFGItemDescriptor>> GetWingMenuFuelTypes() const;
    UFUNCTION(BlueprintPure,Category="Wing Development|Fuel")
    int32 GetWingMenuCurrentFuelIndex() const;
    UFUNCTION(BlueprintPure,Category="Wing Development|Fuel")
    int32 GetWingMenuPreferredFuelIndex() const;
    float GetEffectiveDrag() const;
    float GetEffectiveMaxSpeed() const;
    float GetBoostMultiplier(bool Requested) const;
    float GetBoostAcceleration(bool Requested) const;
    void SetBoostRequested(bool Requested) { WantsBoost = Requested && PoweredWings && bGliding && !Airbraking; }
    void SetAirbraking(bool Requested) { Airbraking=Requested && bGliding; if(Airbraking) WantsBoost=false; }
    UPROPERTY(EditDefaultsOnly, Category="Dakota Glider|Research")
    TArray<TSubclassOf<UFGSchematic>> DragResearch;
    UPROPERTY(EditDefaultsOnly, Category="Dakota Glider|Research")
    TArray<TSubclassOf<UFGSchematic>> SpeedResearch;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dakota Glider|Fuel")
    bool PoweredWings = false;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Wing Development|Vector Wings")
    bool VectorWings = false;
    UPROPERTY(EditDefaultsOnly,Category="Wing Development|Vector Wings",meta=(ClampMin="0.01"))
    float HoverFuelRate = 0.4f;
    UPROPERTY(EditDefaultsOnly, Category="Dakota Glider|Fuel")
    TSubclassOf<UFGItemDescriptor> RegularFuelType;
    UPROPERTY(EditDefaultsOnly, Category="Dakota Glider|Fuel")
    TSubclassOf<UFGItemDescriptor> TurboFuelType;
    UPROPERTY(EditDefaultsOnly, Category="Dakota Glider|Fuel") float RegularFuelSeconds = 5.f;
    UPROPERTY(EditDefaultsOnly, Category="Dakota Glider|Fuel") float TurboFuelSeconds = 5.f;
    /** Best-to-worst fallback order. Fuel IDs do not depend on array positions. */
    UPROPERTY(EditDefaultsOnly,Category="Wing Development|Fuel") TArray<FWingBoostFuel> BoostFuels;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dakota Glider|Flight", meta=(ClampMin="0.0"))
    float DragMultiplier = 1.15f;
    /** Speed ceiling in Unreal units (cm/s): 5500 = 55 m/s. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dakota Glider|Flight", meta=(ClampMin="1.0", Units="cm/s"))
    float MaxFlightSpeed = 4500.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Dakota Glider|Prototype")
    bool ShowFlightTelemetry = true;
    UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="Dakota Glider|Display")
    FText WingDisplayName=NSLOCTEXT("DakotaGlider","FlightWingsDisplay","Flight Wings");
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Dakota Glider|Prototype")
    TObjectPtr<UMaterialInterface> TemporaryMaterial;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dakota Glider|Visuals")
    TObjectPtr<UMaterialInterface> MountMaterial;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dakota Glider|Visuals")
    TObjectPtr<UAnimSequence> FlightPose;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dakota Glider|Visuals")
    TObjectPtr<UStaticMesh> PrototypeWingMesh;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dakota Glider|Visuals")
    TObjectPtr<USkeletalMesh> ExpandableWingMesh;
    /** One-second pose strip: 0 = stowed; end = open. Sampled, never free-running. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dakota Glider|Visuals")
    TObjectPtr<UAnimSequence> WingDeployment;
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Dakota Glider|Visuals")
    bool UseThirdPersonDuringFlight = true;

protected:
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Dakota Glider")
    TObjectPtr<UDakotaGliderAudioComponent> FlightAudio;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<USkeletalMeshComponent> ExpandableWings;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<UStaticMeshComponent> FoldedPack;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<UStaticMeshComponent> LeftMountBracket;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<UStaticMeshComponent> RightMountBracket;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<USceneComponent> WingMount;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<USceneComponent> LeftWingHinge;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<USceneComponent> RightWingHinge;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<UStaticMeshComponent> LeftWing;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<UStaticMeshComponent> RightWing;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<UDakotaGliderVisualComponent> FlightVisuals;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dakota Glider")
    TObjectPtr<UDakotaGliderJetpackVisualComponent> JetpackVisuals;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Wing Development|Vector Wings")
    TObjectPtr<UVectorWingComponent> VectorFlight;
    UPROPERTY(ReplicatedUsing=OnRep_Gliding)
    bool bGliding = false;
    UPROPERTY(Replicated)
    FRotator ReplicatedFlightAttitude = FRotator::ZeroRotator;
    UPROPERTY()
    TObjectPtr<UInputAction> JumpAction;
    UPROPERTY()
    TObjectPtr<UInputAction> CrouchAction;
    UPROPERTY()
    TObjectPtr<UInputAction> MovementAction;
    UPROPERTY() TObjectPtr<UInputAction> BoostAction;
    UPROPERTY(Replicated) int32 DragResearchLevel = 0;
    UPROPERTY(Replicated) int32 SpeedResearchLevel = 0;
    UPROPERTY(Replicated, SaveGame) float RemainingFuelSeconds = 0.f;
    UPROPERTY(Replicated, SaveGame) int32 CurrentFuelIndex = 1;
    UPROPERTY(Replicated, SaveGame) int32 SelectedFuelIndex = 0;
    UPROPERTY(Replicated) bool FuelBoostActive = false;
    UPROPERTY(Replicated) bool Airbraking = false;
    UPROPERTY(Transient)
    TObjectPtr<UDakotaGliderMovement> GlideMode;
    UPROPERTY(Transient)
    TObjectPtr<UDakotaGliderTelemetryWidget> TelemetryWidget;
    UPROPERTY(Transient)
    TObjectPtr<UDakotaGliderCameraModifier> FlightCameraModifier;

    UFUNCTION()
    void OnRep_Gliding();
    UFUNCTION(Server, Reliable)
    void Server_SetGliding(bool Desired, FRotator Aim, bool Hover);
    UFUNCTION(Client, Reliable)
    void Client_DeploymentRejected();
    UFUNCTION(Server, Reliable) void Server_SelectFuel(int32 Index);

private:
    friend class UDakotaGliderVisualComponent;
    friend class UDakotaGliderJetpackVisualComponent;
    friend class UDakotaGliderDiagnostics;
    friend class UVectorWingComponent;
    friend class UDakotaGliderMovement;
    void OnVectorModeChanged();
    void SetWingOpenAmount(float Amount);
    void RequestGliding(bool Desired);
    bool ApplyGliding(bool Desired, const FRotator& Aim);
    bool CanDeploy() const;
    void UpdateVisuals(const AFGCharacterPlayer* Character);
    void ResumeFlightPresentation();
    void RemoveTelemetry();
    void CaptureFlightRotation(AFGCharacterPlayer* Character);
    void RestoreFlightRotation();
    void UpdateFlightEquipmentRestrictions();
    static FDisabledInputGate MakeFlightInputGate(bool AllowInventory);
    void ReleaseFlightEquipmentRestrictions();
    void EnsureFlightCamera();
    void ReleaseFlightCamera();
    void UpdateFuelAndResearch(float DeltaSeconds);
    void RefreshSharedResearch();
    const FWingBoostFuel* FindFuel(int32 FuelId) const;
    int32 ChooseFuel(TFunctionRef<bool(TSubclassOf<UFGItemDescriptor>)> Available) const;
    int32 FindAvailableFuel() const;
    FDakotaWingFuelState CaptureFuelState() const;
    void RestoreFuelState(const FDakotaWingFuelState& Fuel);
    bool AirbrakeArmed = false;
    bool WantsBoost = false;
    float ResearchPollRemaining = 0.f;
    float FuelSaveRemaining = 0.f;
    FDakotaGliderMovementAuthority FlightMovementAuthority;
    TWeakObjectPtr<AFGCharacterPlayer> RotationCharacter;
    TWeakObjectPtr<UDakotaGliderCollisionComponent> FlightCollision;
    TWeakObjectPtr<AFGCharacterPlayer> InputLockedCharacter;
    TWeakObjectPtr<AFGPlayerController> InputLockedController;
    UPROPERTY(Transient)
    TMap<TObjectPtr<UInputMappingContext>,FBoundMappingContextHandle> BlockedEquipmentContexts;
    bool RestoreHandEquipment = false;
    bool FlightInventoryAllowed = false;
    bool RotationCaptured = false;
    bool SavedUseControllerYaw = false;
    bool SavedOrientToMovement = false;
    bool SavedUseControllerDesiredRotation = false;
    bool WasJumpHeld = false;
    bool WasCrouchHeld = false;
    bool InputPrimed = false;
    bool VisualsSuppressedByVehicle = false;
    float TelemetryElapsed = 0.f;
};
