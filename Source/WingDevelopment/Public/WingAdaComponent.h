#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WingAdaState.h"
#include "WingAdaComponent.generated.h"

class AFGCharacterPlayer;
class AFGPlayerController;
class ADakotaGliderEquipment;
class UFGMessage;
class UFGGameUI;
class UAkAudioEvent;

/** Owner-only narrative delivery. History belongs to the player, not the wing item. */
UCLASS()
class WINGDEVELOPMENT_API UWingAdaComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWingAdaComponent();
    static UWingAdaComponent* Ensure(AFGCharacterPlayer* Player);
    static UWingAdaComponent* EnsureForController(AFGPlayerController* Controller);
    static void ResetFlight(AFGCharacterPlayer* Player);
    static void RegisterQueueHook();
    static void UnregisterQueueHook();
    void FuelDepleted(uint8 Kind);
    virtual void TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Function) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void PruneExpiredWarnings(UFGGameUI* UI);
    void DebugAction(uint8 Action);
    FString DebugServerStatus() const;
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunNarrativeChecks();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Authoring",meta=(DevelopmentOnly))
    static UFGMessage* CreateMessageAsset(const FString& Name,const FString& Title,const FString& Subtitle,UAkAudioEvent* Event,bool Repeated);
    UFUNCTION(BlueprintCallable,Category="Wing Development|Authoring",meta=(DevelopmentOnly))
    static bool SetMessageCaptions(UFGMessage* Message,const TArray<FString>& Captions,const TArray<float>& Times);
private:
    ADakotaGliderEquipment* CurrentWings() const;
    UFGMessage* Message(uint8 Index);
    int32 MessageIndex(const UFGMessage* Asset) const;
    bool WarningRelevant(uint8 Kind) const;
    uint8 FlightCommentContext() const;
    void ServerUpdate(float Dt);
    void ClientUpdate();
    void ConfirmMilestone(uint8 Index);
    UFUNCTION(Client,Reliable) void Client_QueueMilestone(uint8 Index);
    UFUNCTION(Client,Reliable) void Client_SetWarning(uint8 Index,uint32 Generation);
    UFUNCTION(Client,Reliable) void Client_SetFlightComments(uint8 Mask);
    UFUNCTION(Server,Reliable) void Server_ConfirmMilestone(uint8 Index);
    UFUNCTION(Client,Reliable) void Client_DebugAction(uint8 Action);
    UPROPERTY() TArray<TSoftObjectPtr<UFGMessage>> Messages;
    WingAda::FContinuousFlight Flight;
    WingAda::FFlightComments FlightComments;
    uint8 ServerFlightComments=0;
    uint8 PendingFlightComments=0;
    uint8 DeliveredFlightComments=0;
    double FlightCommentsReceivedAt=0.;
    TWeakObjectPtr<ADakotaGliderEquipment> LastWings;
    TWeakObjectPtr<UFGMessage> DebugMessage;
    uint8 RequestedMilestones=0;
    uint8 PendingMilestones=0;
    uint8 ConfirmedMilestones=0;
    uint8 ServerWarning=WingAda::NoWarning;
    uint8 LocalWarning=WingAda::NoWarning;
    uint32 WarningGeneration=0;
    uint32 LocalGeneration=0;
    bool WarningDelivered=false;
    double WarningReceivedAt=0.0;
    double RetryAfter=0.0;
};
