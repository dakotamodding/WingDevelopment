#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DakotaGliderAudioComponent.generated.h"

class UAkAudioEvent;
class USceneComponent;
class UAkComponent;

/** Four reusable local-player voices; no audio RPCs or per-frame sound spawning. */
UCLASS()
class WINGDEVELOPMENT_API UDakotaGliderAudioComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UDakotaGliderAudioComponent();
    void UpdateFlightAudio(bool Flying,float SpeedCm,float DeltaSeconds,bool LocalWind=true);
    void StopAll();
    void SetAudioMount(USceneComponent* Mount);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    static FVector2D WindBlend(float SpeedCm);
    UPROPERTY(EditDefaultsOnly,Category="Flight Audio") TObjectPtr<UAkAudioEvent> DeployEvent;
    UPROPERTY(EditDefaultsOnly,Category="Flight Audio") TObjectPtr<UAkAudioEvent> RetractEvent;
    UPROPERTY(EditDefaultsOnly,Category="Flight Audio") TObjectPtr<UAkAudioEvent> CruiseWindEvent;
    UPROPERTY(EditDefaultsOnly,Category="Flight Audio") TObjectPtr<UAkAudioEvent> FastWindEvent;
    UPROPERTY(EditDefaultsOnly,Category="Flight Audio",meta=(ClampMin="0",ClampMax="1")) float MechanismVolume=.65f;
    UPROPERTY(EditDefaultsOnly,Category="Flight Audio",meta=(ClampMin="0",ClampMax="1")) float WindVolume=.30f;
private:
    friend class UDakotaGliderDiagnostics;
    void EnsurePlayers(bool LocalWind);
    float ReadUserVolume() const;
    UPROPERTY(Transient) TObjectPtr<UAkComponent> DeployVoice;
    UPROPERTY(Transient) TObjectPtr<UAkComponent> RetractVoice;
    UPROPERTY(Transient) TObjectPtr<UAkComponent> CruiseVoice;
    UPROPERTY(Transient) TObjectPtr<UAkComponent> FastVoice;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> AudioMount;
    uint32 DeployPlayingId=0,RetractPlayingId=0;
    bool WasFlying=false;
    bool WindStarted=false;
    float WindEnvelope=0.f;
    float SmoothedSpeed=0.f;
    float SettingsElapsed=1.f;
    float UserVolume=1.f;
#if WITH_EDITOR
    int32 DeployStarts=0,RetractStarts=0,WindStarts=0;
#endif
};
