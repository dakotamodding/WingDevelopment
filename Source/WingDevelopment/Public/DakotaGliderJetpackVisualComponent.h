#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DakotaGliderJetpackVisualComponent.generated.h"

class AFGJetPack;
class AFGCharacterPlayer;
class ADakotaGliderEquipment;
class UAkComponent;
class UAkAudioEvent;
class UParticleSystem;

/** Stock jetpack presentation only; the wings remain the sole equipped item. */
UCLASS()
class WINGDEVELOPMENT_API UDakotaGliderJetpackVisualComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UDakotaGliderJetpackVisualComponent();
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* TickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void ReleaseVisuals();
    static FString ValidateStockAudioHooks();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString ValidateExhaustFrameMath();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString ValidateEngineAudioTransitions();
    UPROPERTY(EditDefaultsOnly, Category="Jetpack visuals")
    TSoftClassPtr<AFGJetPack> JetpackClass;
    /** Mesh-space outlet frames, +X pointing out of the integrated engine. */
    UPROPERTY(EditDefaultsOnly,Category="Jetpack visuals")
    TArray<FTransform> VectorExhaustOutlets;
private:
    bool CreateVisuals(AFGCharacterPlayer* Character);
    void SetExhaust(bool Active,int32 FuelIndex);
    void RouteVectorExhaust();
    void UpdateBoostAudio(float DeltaSeconds);
    void StopBoostAudio();
    bool CallAudioHook(FName Name);
    void PrepareBoostAudio(bool LocalPlayer);
    enum class EEngineSource : uint8 { Off,Fuel,Grid };
    void SetEngineAudioSource(EEngineSource Source);
    bool PrepareGridAudio();
    void UpdateGridAudio(float DeltaSeconds);
    void StopGridAudio();
    EEngineSource EngineSource=EEngineSource::Off;
    UPROPERTY(Transient) TObjectPtr<UAkComponent> BoostVoice;
    UPROPERTY(Transient) TObjectPtr<UAkAudioEvent> BoostStartEvent;
    UPROPERTY(Transient) TObjectPtr<UAkAudioEvent> BoostReleaseEvent;
    UPROPERTY(Transient) TObjectPtr<UAkAudioEvent> BoostStopEvent;
    uint32 BoostPlayingId=0;
    UPROPERTY(Transient) TObjectPtr<UAkComponent> GridVoice;
    UPROPERTY(Transient) TObjectPtr<UAkAudioEvent> GridStartEvent;
    UPROPERTY(Transient) TObjectPtr<UAkAudioEvent> GridStopEvent;
    uint32 GridPlayingId=0;
    float GridAudioUpdateRemaining=0.f;
    bool GridAudioLoadFailed=false;
#if WITH_EDITOR
    int32 FuelStartEdges=0,GridStartEdges=0,FuelStopEdges=0,GridStopEdges=0;
#endif
    UPROPERTY(Transient) TObjectPtr<AFGJetPack> Jetpack;
    TWeakObjectPtr<AFGCharacterPlayer> AttachedCharacter;
    bool ExhaustActive=false;
    bool BoostAudioActive=false;
    bool AudioHookErrorLogged=false;
    float AudioUpdateRemaining=0.f;
    int32 DisplayedFuelIndex=INDEX_NONE;
    bool CreationFailed=false;
    TMap<TWeakObjectPtr<UParticleSystem>,FTransform> StockExhaustFrames;
};
