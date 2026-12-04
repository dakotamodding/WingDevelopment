#pragma once

#include "CoreMinimal.h"
#include "FGModularMovementObject.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DakotaGliderMovement.generated.h"

class UAkAudioEvent;

/** POD controls are saved/restored by the game's modular movement prediction. */
struct FDakotaGliderSavedMove : FGModularMovementDataContainer
{
    float Pitch = -5.f;
    float Yaw = 0.f;
    float ForwardInput = 0.f;
    float RightInput = 0.f;
    float BankCommand = 0.f;
    bool BoostRequested = false;
    bool AirbrakeRequested = false;
    bool UnlimitedPitch = false;
    bool UnlimitedRoll = false;
    bool HoverRequested = false;
    bool PreviousHover = false;
    bool HoverSprint = false;
    float HoverVertical = 0.f;
    float HoverViewYaw = 0.f;
    FVector2D HoverInput = FVector2D::ZeroVector;
    float BoostLimit = 1.f;
    float BoostLimitStart = 1.f;
    float BoostLimitTarget = 1.f;
    float BoostBlendRemaining = 0.f;
    /** A received/replayed move supplies commands, not a predicted end attitude.
     * The live attitude continues from server simulation or its correction. */
    void CopyPilotCommandsFrom(const FDakotaGliderSavedMove& Move)
    {
        ForwardInput=Move.ForwardInput;
        RightInput=Move.RightInput;
        BoostRequested=Move.BoostRequested;
        AirbrakeRequested=Move.AirbrakeRequested;
        UnlimitedPitch=Move.UnlimitedPitch;
        UnlimitedRoll=Move.UnlimitedRoll;
        HoverRequested=Move.HoverRequested;
        HoverSprint=Move.HoverSprint;
        HoverVertical=Move.HoverVertical;
        HoverViewYaw=Move.HoverViewYaw;
        HoverInput=Move.HoverInput;
    }
    virtual void SerializeSavedMoveData(FArchive& Ar) override
    {
        Ar << Pitch << Yaw << ForwardInput << RightInput << BankCommand << BoostRequested << AirbrakeRequested
           << BoostLimit << BoostLimitStart << BoostLimitTarget << BoostBlendRemaining
           << UnlimitedPitch << UnlimitedRoll << HoverRequested << PreviousHover << HoverSprint
           << HoverVertical << HoverViewYaw << HoverInput;
    }
    virtual bool CanCombineMove(const FGModularMovementDataContainer* /*Other*/) const override
    {
        // The native CombineWith rolls back position/velocity, but not this
        // mode's accumulated attitude or cap blend. Re-running the combined
        // duration can therefore apply steering twice (notably small analog
        // inputs). Keep individual simulation steps; packed RPCs can still
        // carry pending/new moves together without merging their durations.
        return false;
    }
};

UCLASS()
class WINGDEVELOPMENT_API UDakotaGliderMovement : public UFGModularMovementObject
{
    GENERATED_BODY()
public:
    UDakotaGliderMovement();
    virtual void PhysMovement(float DeltaSeconds) override;
    void BeginFlight(float Heading);
    void SetSteeringInput(const FVector2D& Input);
    void SetBoostRequested(bool Requested);
    void SetAirbrakeRequested(bool Requested);
    void SetHoverRequested(bool Requested);
    void SetHoverInput(const FVector2D& Input,float Vertical,float ViewYaw,bool Sprint);
    float GetSpeedOverride() const;
    const FQuat& GetFlightAttitude() const { return FlightAttitude; }
    FQuat GetFlightCameraFrame() const;
private:
    FQuat FlightAttitude = FQuat::Identity;
    // Replay may restore historical commands into movement data after the
    // equipment tick has sampled this frame's input. Keep the newest local
    // commands separately so replay cannot overwrite the next fresh move.
    FVector2D LocalSteeringInput = FVector2D::ZeroVector;
    bool LocalBoostRequested = false;
    bool LocalAirbrakeRequested = false;
    bool LocalUnlimitedPitch = false;
    bool LocalUnlimitedRoll = false;
    bool LocalHoverRequested = false;
    FVector2D LocalHoverInput = FVector2D::ZeroVector;
    float LocalHoverVertical = 0.f;
    float LocalHoverViewYaw = 0.f;
    bool LocalHoverSprint = false;
};

UCLASS()
class WINGDEVELOPMENT_API UDakotaGliderDiagnostics : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunFlightChecks();
    UFUNCTION(BlueprintCallable, Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunNetworkMovementChecks();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunVectorWingChecks();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Authoring",meta=(DevelopmentOnly))
    static FString InspectVectorWingModel();
    UFUNCTION(BlueprintCallable, Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunProgressionChecks();
    UFUNCTION(BlueprintCallable, Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunFuelHUDChecks();
    UFUNCTION(BlueprintCallable, Category="Wing Development|Authoring",meta=(DevelopmentOnly))
    static FString ConfigurePoweredWingHUD();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Authoring",meta=(DevelopmentOnly))
    static FString InspectEquipmentSlotHUD();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Authoring",meta=(DevelopmentOnly))
    static FString InspectHoverPackAudio(const FString& RegistryFile);
    UFUNCTION(BlueprintCallable,Category="Wing Development|Authoring",meta=(DevelopmentOnly))
    static FString ConfigurePoweredWingFuelMenu();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunWingFuelChecks();
    UFUNCTION(BlueprintCallable, Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunCollisionChecks();
    UFUNCTION(BlueprintCallable, Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunVisualChecks();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunVehicleCameraChecks();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunFlightPreferenceChecks();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunMountRestorationChecks();
    static FString RunRuntimeWingChecks(UWorld* World);
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunAudioChecks();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString AuditReleaseBlueprintCalls();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static UAkAudioEvent* CreateWwiseEventAsset(const FString& Name,const FString& Guid,int64 Id,int64 BankId);
};
