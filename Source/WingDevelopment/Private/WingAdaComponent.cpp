#include "WingAdaComponent.h"
#include "DakotaGliderEquipment.h"
#include "VectorWingComponent.h"
#include "WingDevelopmentLog.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "FGPlayerState.h"
#include "FGGameUserSettings.h"
#include "Settings/FGUserSetting.h"
#include "Settings/FGUserSettingApplyType.h"
#include "FGChatManager.h"
#include "Narrative/FGMessage.h"
#include "Narrative/FGBarkMessageType.h"
#include "UI/FGGameUI.h"
#include "UI/Message/FGAudioMessage.h"
#include "AkAudioDevice.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"
#include "Patching/NativeHookManager.h"
#include <limits>
#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "UI/Message/FGMessageSender.h"
#endif

namespace
{
    FDelegateHandle QueueHook;
    void DebugReply(UObject* Context,const FString& Text)
    {
        if(auto* Chat=AFGChatManager::Get(Context))
        {
            FChatMessageStruct Message;
            Message.MessageText=FText::FromString(TEXT("Wing ADA: ")+Text);
            Chat->AddChatMessageToReceived(Message);
        }
        UE_LOG(LogWingDevelopment,Log,TEXT("ADA test: %s"),*Text);
    }
    UObject* ObjectProperty(UObject* Object,FName Name)
    {
        auto* Property=Object?FindFProperty<FObjectPropertyBase>(Object->GetClass(),Name):nullptr;
        return Property?Property->GetObjectPropertyValue_InContainer(Object):nullptr;
    }
    UFGMessage* ActiveMessage(UFGGameUI* UI)
    {
        // Reflect game-owned fields rather than assuming SDK native offsets.
        return Cast<UFGMessage>(ObjectProperty(ObjectProperty(UI,TEXT("mActiveAudioMessage")),TEXT("mMessage")));
    }
    template<typename Predicate>
    bool VisitQueue(UFGGameUI* UI,Predicate Match,bool Remove)
    {
        auto* Array=UI?FindFProperty<FArrayProperty>(UI->GetClass(),TEXT("mMessageQueue")):nullptr;
        auto* Entry=Array?CastField<FStructProperty>(Array->Inner):nullptr;
        auto* Field=Entry?FindFProperty<FObjectPropertyBase>(Entry->Struct,TEXT("Message")):nullptr;
        if(!Field) return false;
        FScriptArrayHelper Values(Array,Array->ContainerPtrToValuePtr<void>(UI));
        bool Found=false;
        for(int32 I=Values.Num()-1;I>=0;--I)
            if(Match(Cast<UFGMessage>(Field->GetObjectPropertyValue_InContainer(Values.GetRawPtr(I)))))
            {
                Found=true;
                if(Remove) Values.RemoveValues(I);
            }
        return Found;
    }
    constexpr const TCHAR* DialogueSettingPath=TEXT("/Game/FactoryGame/Settings/OptionsMenu/Audio/US_DialogueVolume.US_DialogueVolume");
    FString FindDialogueOptionKey(const TMap<FString,TObjectPtr<UFGUserSettingApplyType>>& Options)
    {
        // Map keys need not equal the SDK asset's StrId/CVar. Match the actual
        // registered asset, and preserve the key supplied by the live game.
        for(const auto& Pair:Options)
            if(const auto* Asset=ObjectProperty(Pair.Value.Get(),TEXT("UserSetting"));Asset && Asset->GetPathName()==DialogueSettingPath)
                return Pair.Key;
        return FString();
    }
    bool ReadDialogueGain(const FVariant& Value,float& Gain)
    {
        double Number;
        if(Value.GetType()==EVariantTypes::Float) Number=Value.GetValue<float>();
        else if(Value.GetType()==EVariantTypes::Double) Number=Value.GetValue<double>();
        else return false;
        if(!FMath::IsFinite(Number)) return false;
        Gain=float(FMath::Clamp(Number,0.0,1.0));
        return true;
    }
    float DialogueDecibels(float Gain)
    {
        return Gain>0.f?20.f*FMath::LogX(10.f,Gain):-200.f;
    }
    struct FDialogueVolumeState
    {
        TWeakObjectPtr<UFGGameUserSettings> Owner;
        FString Key;
        FString Problem=TEXT("waiting for initialized audio settings");
        double SearchAfter=0.0;
        bool Warned=false;
        bool Resolved=false;
        float Gain=1.f;
        float Decibels=0.f;
    } DialogueVolume;

    void UpdateDialogueVolume()
    {
        // Also called by the UI hook: inbox replay must respect Dialogue even
        // after loading a save before any wings have been equipped.
        static double LastUpdate=-1.0;
        const double Now=FPlatformTime::Seconds();
        if(Now-LastUpdate<0.1) return;
        LastUpdate=Now;
        auto* Settings=UFGGameUserSettings::GetFGGameUserSettings();
        if(!Settings || !Settings->HasInitialized()) return;
        if(DialogueVolume.Owner.Get()!=Settings)
        {
            DialogueVolume=FDialogueVolumeState();
            DialogueVolume.Owner=Settings;
        }
        if(DialogueVolume.Key.IsEmpty())
        {
            // Retry delayed initialization without an invalid option lookup or
            // a per-frame warning. Never cache an SDK ID as a runtime fallback.
            if(Now<DialogueVolume.SearchAfter) return;
            DialogueVolume.SearchAfter=Now+5.0;
            TMap<FString,TObjectPtr<UFGUserSettingApplyType>> Options;
            Settings->GetAllUserSettingsMap(Options);
            DialogueVolume.Key=FindDialogueOptionKey(Options);
        }
        auto* Option=DialogueVolume.Key.IsEmpty()?nullptr:Settings->FindUserSetting(DialogueVolume.Key);
        float Gain=1.f;
        if(!Option || !ReadDialogueGain(Settings->GetOptionValue(DialogueVolume.Key),Gain))
        {
            DialogueVolume.Problem=Option?TEXT("Dialogue option has no finite numeric value"):TEXT("Dialogue asset is not registered in the audio options map");
            DialogueVolume.Resolved=false;
            DialogueVolume.Key.Empty();
            if(!DialogueVolume.Warned)
            {
                UE_LOG(LogWingDevelopment,Warning,TEXT("ADA dialogue volume unresolved: %s. Use /wingada status for registered audio options."),*DialogueVolume.Problem);
                DialogueVolume.Warned=true;
            }
            return;
        }
        if(!DialogueVolume.Resolved)
            UE_LOG(LogWingDevelopment,Verbose,TEXT("ADA dialogue volume resolved from registered option %s"),*DialogueVolume.Key);
        DialogueVolume.Resolved=true;
        DialogueVolume.Problem.Empty();
        DialogueVolume.Gain=Gain;
        DialogueVolume.Decibels=DialogueDecibels(Gain);
        // The shared master bus already applies Master volume. This parameter
        // affects only the mod-owned ADA sounds, including inbox replay.
        if(auto* Audio=FAkAudioDevice::Get()) Audio->SetRTPCValue(TEXT("WingDevelopment_ADA_Volume"),DialogueVolume.Decibels,0,nullptr);
    }
    FString DialogueVolumeStatus()
    {
        if(DialogueVolume.Resolved)
            return FString::Printf(TEXT("Dialogue volume: registered key=%s; gain=%.3f; mod RTPC=%.2f dB"),*DialogueVolume.Key,DialogueVolume.Gain,DialogueVolume.Decibels);
        FString Result=TEXT("Dialogue volume: unresolved; ")+DialogueVolume.Problem;
        if(auto* Settings=UFGGameUserSettings::GetFGGameUserSettings();Settings && Settings->HasInitialized())
        {
            TMap<FString,TObjectPtr<UFGUserSettingApplyType>> Options;
            Settings->GetAllUserSettingsMap(Options);
            for(const auto& Pair:Options)
                if(const auto* Asset=ObjectProperty(Pair.Value.Get(),TEXT("UserSetting"));Asset && Asset->GetPathName().Contains(TEXT("/OptionsMenu/Audio/")))
                    Result+=FString::Printf(TEXT("; %s -> %s"),*Pair.Key,*Asset->GetName());
        }
        return Result;
    }
}

UWingAdaComponent::UWingAdaComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickInterval=0.1f;
    for(const auto* Name:WingAda::Names)
        Messages.Add(TSoftObjectPtr<UFGMessage>(FSoftObjectPath(FString::Printf(TEXT("/WingDevelopment/Narrative/MSG_%s.MSG_%s"),Name,Name))));
}

UWingAdaComponent* UWingAdaComponent::Ensure(AFGCharacterPlayer* Player)
{
    return EnsureForController(Player?Cast<AFGPlayerController>(Player->GetController()):nullptr);
}

UWingAdaComponent* UWingAdaComponent::EnsureForController(AFGPlayerController* Controller)
{
    if(!Controller) return nullptr;
    if(auto* Existing=Controller->FindComponentByClass<UWingAdaComponent>()) return Existing;
    if(!Controller->HasAuthority()) return nullptr;
    auto* Component=NewObject<UWingAdaComponent>(Controller,TEXT("WingAdaNarrative"),RF_Transient);
    Controller->AddInstanceComponent(Component);
    Component->RegisterComponent();
    Controller->ForceNetUpdate();
    return Component;
}

void UWingAdaComponent::ResetFlight(AFGCharacterPlayer* Player)
{
    auto* Controller=Player?Player->GetController():nullptr;
    if(Controller && Controller->HasAuthority())
        if(auto* Component=Controller->FindComponentByClass<UWingAdaComponent>())
        {
            Component->Flight.Reset();
            // Entering hover ends the continuous-wing-flight timer, but altitude
            // advisories remain applicable while the wings still support flight.
            const auto* Wings=Component->CurrentWings();
            if(!Wings || !Wings->IsFlightActive())
            {
                Component->FlightComments.ResetEpisode();
                if(Component->ServerFlightComments)
                {
                    Component->ServerFlightComments=0;
                    Component->Client_SetFlightComments(0);
                }
            }
        }
}

ADakotaGliderEquipment* UWingAdaComponent::CurrentWings() const
{
    const auto* Controller=Cast<AFGPlayerController>(GetOwner());
    const auto* Player=Controller?Cast<AFGCharacterPlayer>(Controller->GetPawn()):nullptr;
    if(!Player || !Player->IsAliveAndWell() || Player->IsRagdolled() || Player->IsDrivingVehicle()) return nullptr;
    auto* Wings=Cast<ADakotaGliderEquipment>(Player->GetEquipmentInSlot(EEquipmentSlot::ES_BACK));
    return Wings && Wings->IsEquipped()?Wings:nullptr;
}

UFGMessage* UWingAdaComponent::Message(uint8 Index)
{
    return Messages.IsValidIndex(Index)?Messages[Index].LoadSynchronous():nullptr;
}

int32 UWingAdaComponent::MessageIndex(const UFGMessage* Asset) const
{
    if(!Asset) return INDEX_NONE;
    for(int32 I=0;I<Messages.Num();++I)
        if(Messages[I].Get()==Asset) return I;
    return INDEX_NONE;
}

bool UWingAdaComponent::WarningRelevant(uint8 Kind) const
{
    const auto* Wings=CurrentWings();
    const auto* Vector=Wings?Wings->FindComponentByClass<UVectorWingComponent>():nullptr;
    return Wings && WingAda::WarningApplies(Kind,Wings->IsFlightActive(),Wings->IsHovering(),Wings->HasFlightFuel(),
        Vector && Vector->HasGridPower());
}

uint8 UWingAdaComponent::FlightCommentContext() const
{
    const auto* Wings=CurrentWings();
    const auto* Controller=Cast<AFGPlayerController>(GetOwner());
    const APawn* Player=Controller?Controller->GetPawn():nullptr;
    const FVector Velocity=Player?Player->GetVelocity():FVector::ZeroVector;
    return WingAda::FlightCommentContext(Wings && Wings->IsFlightActive(),Player?Player->GetActorLocation().Z/100.f:0.f,
        Velocity.Size()/100.f,Velocity.Z/100.f);
}

void UWingAdaComponent::FuelDepleted(uint8 Kind)
{
    if(!GetOwner()->HasAuthority() || Kind>1 || !WarningRelevant(Kind)) return;
    ServerWarning=Kind;
    Client_SetWarning(Kind,++WarningGeneration);
    UE_LOG(LogWingDevelopment,Verbose,TEXT("ADA final fuel reserve depleted, warning=%u"),Kind);
}

void UWingAdaComponent::ServerUpdate(float Dt)
{
    auto* Wings=CurrentWings();
    if(LastWings.Get()!=Wings) {Flight.Reset();FlightComments.ResetEpisode();LastWings=Wings;}
    const uint8 Crossed=Flight.Advance(Wings && Wings->IsGliding(),Dt);
    const auto* Controller=Cast<AFGPlayerController>(GetOwner());
    auto* PlayerState=Controller?Controller->GetPlayerState<AFGPlayerState>():nullptr;
    for(uint8 Minute=0;Minute<5;++Minute)
        if((Crossed&(1<<Minute)) && !(RequestedMilestones&(1<<Minute)))
            if(auto* Asset=Message(Minute+2);Asset && PlayerState && !PlayerState->HasMessageBeenPlayed(Asset))
            {
                RequestedMilestones|=1<<Minute;
                Client_QueueMilestone(Minute+2);
            }
    if(ServerWarning!=WingAda::NoWarning && !WarningRelevant(ServerWarning))
    {
        ServerWarning=WingAda::NoWarning;
        Client_SetWarning(ServerWarning,++WarningGeneration);
    }
    const APawn* Player=Controller?Controller->GetPawn():nullptr;
    const FVector Velocity=Player?Player->GetVelocity():FVector::ZeroVector;
    const uint8 New=FlightComments.Advance(Wings && Wings->IsFlightActive(),Player?Player->GetActorLocation().Z/100.f:0.f,
        Velocity.Size()/100.f,Velocity.Z/100.f,Dt,GetWorld()->GetTimeSeconds());
    uint8 Pending=(ServerFlightComments|New)&FlightCommentContext();
    if(Pending&2) Pending&=2;
    if(Pending!=ServerFlightComments)
    {
        ServerFlightComments=Pending;
        Client_SetFlightComments(Pending);
        UE_LOG(LogWingDevelopment,Verbose,TEXT("ADA flight comments: context=0x%02x pending=0x%02x new=0x%02x"),FlightCommentContext(),Pending,New);
    }
}

void UWingAdaComponent::Client_SetFlightComments_Implementation(uint8 Mask)
{
    PendingFlightComments=Mask&7;
    DeliveredFlightComments&=PendingFlightComments;
    FlightCommentsReceivedAt=GetWorld()->GetTimeSeconds();
    ClientUpdate();
}

void UWingAdaComponent::Client_QueueMilestone_Implementation(uint8 Index)
{
    if(Index>=2 && Index<7 && !(ConfirmedMilestones&(1<<(Index-2)))) PendingMilestones|=1<<(Index-2);
}

void UWingAdaComponent::Client_SetWarning_Implementation(uint8 Index,uint32 Generation)
{
    if(Generation<LocalGeneration) return;
    LocalGeneration=Generation;
    LocalWarning=Index<=1?Index:WingAda::NoWarning;
    WarningDelivered=false;
    WarningReceivedAt=GetWorld()->GetTimeSeconds();
    auto* Controller=Cast<AFGPlayerController>(GetOwner());
    if(auto* UI=Controller?Controller->GetGameUI():nullptr) PruneExpiredWarnings(UI);
    // The server has confirmed depletion. Queue immediately; the short prune
    // grace handles replicated fuel state arriving after this reliable RPC.
    if(LocalWarning<=1) ClientUpdate();
}

void UWingAdaComponent::Server_ConfirmMilestone_Implementation(uint8 Index)
{
    if(Index<2 || Index>=7 || !(RequestedMilestones&(1<<(Index-2)))) return;
    auto* Controller=Cast<AFGPlayerController>(GetOwner());
    auto* PlayerState=Controller?Controller->GetPlayerState<AFGPlayerState>():nullptr;
    if(auto* Asset=Message(Index);Asset && PlayerState && !PlayerState->HasMessageBeenPlayed(Asset))
        PlayerState->MarkMessageAsPlayed(Asset);
}

void UWingAdaComponent::ConfirmMilestone(uint8 Index)
{
    if(Index<2 || Index>=7) return;
    PendingMilestones&=~(1<<(Index-2));
    if(ConfirmedMilestones&(1<<(Index-2))) return;
    ConfirmedMilestones|=1<<(Index-2);
    Server_ConfirmMilestone(Index);
}

void UWingAdaComponent::PruneExpiredWarnings(UFGGameUI* UI)
{
    const double Age=GetWorld()->GetTimeSeconds()-WarningReceivedAt;
    VisitQueue(UI,[&](UFGMessage* Asset)
    {
        const int32 Index=MessageIndex(Asset);
        if(Index>=WingAda::FirstFlightComment && Index<WingAda::FirstFlightComment+3)
        {
            const uint8 Bit=1<<(Index-WingAda::FirstFlightComment);
            return !(PendingFlightComments&Bit) || (GetWorld()->GetTimeSeconds()-FlightCommentsReceivedAt>=0.35
                && !(FlightCommentContext()&Bit));
        }
        return Index>=0 && Index<2 && (LocalWarning!=Index || (Age>=0.35 && !WarningRelevant(uint8(Index))));
    },true);
}

void UWingAdaComponent::ClientUpdate()
{
    UpdateDialogueVolume();
    auto* Controller=Cast<AFGPlayerController>(GetOwner());
    auto* UI=Controller?Controller->GetGameUI():nullptr;
    if(!UI) return;
    PruneExpiredWarnings(UI);
    auto* Active=ActiveMessage(UI);
    const int32 ActiveIndex=MessageIndex(Active);
    if(Active!=DebugMessage.Get())
    {
        if(ActiveIndex>=2 && ActiveIndex<7 && (PendingMilestones&(1<<(ActiveIndex-2)))) ConfirmMilestone(uint8(ActiveIndex));
        if(ActiveIndex>=0 && ActiveIndex<2 && LocalWarning==ActiveIndex) WarningDelivered=true;
        if(ActiveIndex>=WingAda::FirstFlightComment && ActiveIndex<WingAda::FirstFlightComment+3)
            DeliveredFlightComments|=1<<(ActiveIndex-WingAda::FirstFlightComment);
    }
    if(DebugMessage.IsValid() && Active!=DebugMessage.Get()) DebugMessage.Reset();
    const auto* PlayerState=Controller->GetPlayerState<AFGPlayerState>();
    for(uint8 I=2;I<7;++I)
        if((PendingMilestones&(1<<(I-2))) && PlayerState)
            if(auto* Asset=Message(I);Asset && PlayerState->HasMessageBeenPlayed(Asset)) ConfirmMilestone(I);
    const double Now=GetWorld()->GetTimeSeconds();
    uint8 Candidate=WingAda::NoWarning;
    if(LocalWarning<=1 && !WarningDelivered && (Now-WarningReceivedAt<0.35 || WarningRelevant(LocalWarning))) Candidate=LocalWarning;
    else if((PendingFlightComments&~DeliveredFlightComments&2)
        && (Now-FlightCommentsReceivedAt<0.35 || (FlightCommentContext()&2))) Candidate=15;
    else
    {
        if(Now<RetryAfter) return;
        RetryAfter=Now+1.0;
        for(uint8 I=2;I<7;++I)
            if(PendingMilestones&(1<<(I-2))) {Candidate=I;break;}
        if(Candidate==WingAda::NoWarning)
            for(uint8 I=0;I<3;++I)
                if((PendingFlightComments&~DeliveredFlightComments&(1<<I))
                    && (Now-FlightCommentsReceivedAt<0.35 || (FlightCommentContext()&(1<<I))))
                    {Candidate=WingAda::FirstFlightComment+I;break;}
    }
    if(Candidate==WingAda::NoWarning) return;
    auto* Asset=Message(Candidate);
    if(!Asset || Asset==Active || VisitQueue(UI,[Asset](UFGMessage* Queued){return Queued==Asset;},false)) return;
    UI->AddPendingMessages({Asset});
}

void UWingAdaComponent::DebugAction(uint8 Action)
{
    if(GetOwner()->HasAuthority() && Action<=18) Client_DebugAction(Action);
}

FString UWingAdaComponent::DebugServerStatus() const
{
    const auto* Controller=Cast<AFGPlayerController>(GetOwner());
    const APawn* Player=Controller?Controller->GetPawn():nullptr;
    return FString::Printf(TEXT("Wing ADA server: flight %.1fs, requested milestones 0x%02x, fuel warning %d, applicable=%s; altitude Z=%.1fm speed=%.1fm/s; flight comments context=0x%02x pending=0x%02x"),
        Flight.Seconds,RequestedMilestones,ServerWarning,WarningRelevant(ServerWarning)?TEXT("yes"):TEXT("no"),
        Player?Player->GetActorLocation().Z/100.:0.,Player?Player->GetVelocity().Size()/100.:0.,FlightCommentContext(),ServerFlightComments);
}

void UWingAdaComponent::Client_DebugAction_Implementation(uint8 Action)
{
    auto* Controller=Cast<AFGPlayerController>(GetOwner());
    auto* UI=Controller?Controller->GetGameUI():nullptr;
    if(!UI) {DebugReply(this,TEXT("Game UI is not ready."));return;}
    auto* Active=ActiveMessage(UI);
    auto* Widget=Cast<UFGAudioMessage>(ObjectProperty(UI,TEXT("mActiveAudioMessage")));
    if(Action==8)
    {
        FString Caption;
        auto* Struct=Widget?FindFProperty<FStructProperty>(Widget->GetClass(),TEXT("mCurrentSubtitle")):nullptr;
        auto* Text=Struct?FindFProperty<FTextProperty>(Struct->Struct,TEXT("Subtitle")):nullptr;
        if(Text) Caption=Text->GetPropertyValue_InContainer(Struct->ContainerPtrToValuePtr<void>(Widget)).ToString();
        DebugReply(this,FString::Printf(TEXT("active=%s; displayed caption=\"%s\"; pending milestones=0x%02x; warning=%d"),
            *GetNameSafe(Active),*Caption,PendingMilestones,LocalWarning));
        UpdateDialogueVolume();
        DebugReply(this,DialogueVolumeStatus());
        return;
    }
    if(Action==7)
    {
        if(Widget && Active && Active==DebugMessage.Get()) {Widget->CancelPlayback();DebugMessage.Reset();DebugReply(this,TEXT("Stopped your test line."));}
        else DebugReply(this,TEXT("No test line is playing. Normal ADA dialogue was left alone."));
        return;
    }
    const int32 Index=WingAda::DebugMessageIndex(Action);
    if(Index==INDEX_NONE) return;
    if(Widget) {DebugReply(this,TEXT("ADA is busy. Wait for the current line, or use /wingada stop for your test line."));return;}
    auto* Asset=Message(uint8(Index));
    if(!Asset) {DebugReply(this,TEXT("Selected message asset could not be loaded."));return;}
    UpdateDialogueVolume();
    DebugMessage=Asset;
    // Use the inbox replay entry point so all real message/caption/bark defaults
    // are exercised without a five-minute wait or resetting saved history.
    UI->PlayAudioMessage(Asset);
    DebugReply(this,FString::Printf(TEXT("Replaying %s (%d captions, %s)."),*Asset->GetName(),Asset->mSubtitles.Num(),
        Asset->mBarkMessageType?TEXT("immediate bark"):TEXT("normal incoming message")));
}

void UWingAdaComponent::TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Function)
{
    Super::TickComponent(Dt,Tick,Function);
    if(GetOwner()->HasAuthority()) ServerUpdate(Dt);
    const auto* Controller=Cast<AFGPlayerController>(GetOwner());
    if(GetNetMode()!=NM_DedicatedServer && Controller && Controller->IsLocalController()) ClientUpdate();
}

void UWingAdaComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    auto* Controller=Cast<AFGPlayerController>(GetOwner());
    if(auto* UI=Controller && Controller->IsLocalController()?Controller->GetGameUI():nullptr)
        VisitQueue(UI,[this](UFGMessage* Asset){const int32 Index=MessageIndex(Asset);return (Index>=0 && Index<7) || Index>=WingAda::FirstFlightComment;},true);
    Super::EndPlay(Reason);
}

void UWingAdaComponent::RegisterQueueHook()
{
#if !WITH_EDITOR
    if(QueueHook.IsValid()) return;
    QueueHook=SUBSCRIBE_METHOD(UFGGameUI::HandlePendingMessages,[](auto&,UFGGameUI* UI,float)
    {
        UpdateDialogueVolume();
        if(auto* Controller=UI?UI->GetOwningPlayer():nullptr)
            if(auto* Component=Controller->FindComponentByClass<UWingAdaComponent>()) Component->PruneExpiredWarnings(UI);
    });
#endif
}

void UWingAdaComponent::UnregisterQueueHook()
{
#if !WITH_EDITOR
    if(QueueHook.IsValid()) {UNSUBSCRIBE_METHOD(UFGGameUI::HandlePendingMessages,QueueHook);QueueHook.Reset();}
#endif
}

FString UWingAdaComponent::RunNarrativeChecks()
{
#if WITH_EDITOR
    auto* Dialogue=LoadObject<UFGUserSetting>(nullptr,DialogueSettingPath);
    if(!Dialogue) return TEXT("FAIL: missing Dialogue settings asset");
    auto* Apply=NewObject<UFGUserSettingApplyType>();
    auto* Property=FindFProperty<FObjectPropertyBase>(Apply->GetClass(),TEXT("UserSetting"));
    if(!Property) return TEXT("FAIL: missing reflected option asset field");
    Property->SetObjectPropertyValue_InContainer(Apply,Dialogue);
    TMap<FString,TObjectPtr<UFGUserSettingApplyType>> Options;
    if(!FindDialogueOptionKey(Options).IsEmpty()) return TEXT("FAIL: missing option falsely resolved");
    Options.Add(TEXT("RuntimeKeyDifferentFromSDKStrId"),Apply);
    if(FindDialogueOptionKey(Options)!=TEXT("RuntimeKeyDifferentFromSDKStrId")) return TEXT("FAIL: runtime option key not preserved");
    float Gain;
    if(!ReadDialogueGain(FVariant(0.f),Gain) || Gain!=0.f || DialogueDecibels(Gain)!=-200.f
        || !ReadDialogueGain(FVariant(0.5),Gain) || !FMath::IsNearlyEqual(DialogueDecibels(Gain),-6.0206f,0.001f)
        || !ReadDialogueGain(FVariant(1.f),Gain) || DialogueDecibels(Gain)!=0.f
        || !ReadDialogueGain(FVariant(-2.f),Gain) || Gain!=0.f
        || !ReadDialogueGain(FVariant(2.f),Gain) || Gain!=1.f
        || ReadDialogueGain(FVariant(),Gain) || ReadDialogueGain(FVariant(true),Gain)
        || ReadDialogueGain(FVariant(std::numeric_limits<float>::quiet_NaN()),Gain)
        || ReadDialogueGain(FVariant(std::numeric_limits<double>::infinity()),Gain))
        return TEXT("FAIL: Dialogue gain conversion, mute, clamp or invalid-value handling");
    if(UE_ARRAY_COUNT(WingAda::Names)!=17 || UE_ARRAY_COUNT(WingAda::ResearchChatKeys)!=7 || UE_ARRAY_COUNT(WingAda::FlightChatKeys)!=3)
        return TEXT("FAIL: ADA message catalog size");
    for(uint8 Action=0;Action<=18;++Action)
    {
        const int32 Expected=Action<7?Action:Action<9?INDEX_NONE:Action-2;
        if(WingAda::DebugMessageIndex(Action)!=Expected) return TEXT("FAIL: ADA replay action mapping");
    }
    if(WingAda::DebugMessageIndex(255)!=INDEX_NONE) return TEXT("FAIL: invalid ADA replay action");
    WingAda::FContinuousFlight Flight;
    if(Flight.Advance(true,59.f)!=0 || Flight.Advance(true,1.f)!=1 || Flight.Advance(true,1.f)!=0)
        return TEXT("FAIL: one-minute threshold or duplicate crossing");
    Flight.Advance(false,5.f);
    if(Flight.Seconds!=0.0 || Flight.Advance(true,60.f)!=1) return TEXT("FAIL: hover/landing reset");
    if(Flight.Advance(true,240.f)!=30) return TEXT("FAIL: two-through-five-minute thresholds");
    if(WingAda::Depletion(true,true,true,false,false)!=WingAda::NoWarning) return TEXT("FAIL: ordinary refill warned");
    if(WingAda::Depletion(true,false,false,false,false)!=WingAda::NoWarning) return TEXT("FAIL: unconsumed fuel warned");
    if(WingAda::Depletion(true,false,true,false,true)!=0) return TEXT("FAIL: nearby grid hid boost depletion");
    if(WingAda::Depletion(true,false,true,true,false)!=1) return TEXT("FAIL: hover depletion missing");
    if(WingAda::WarningApplies(1,true,true,false,true) || WingAda::WarningApplies(0,true,false,true,false)
        || WingAda::WarningApplies(0,false,false,false,false)) return TEXT("FAIL: obsolete warning remains eligible");
    WingAda::FFlightComments Comments;
    if(Comments.Advance(true,1000.f,99.f,0.f,2.f,2.)!=0
        || Comments.Advance(true,1000.f,99.f,0.f,1.f,3.)!=1
        || Comments.Advance(true,1000.f,99.f,0.f,5.f,8.)!=0)
        return TEXT("FAIL: altitude dwell or duplicate episode");
    if(Comments.Advance(true,1800.f,110.f,0.f,0.1f,9.)!=2
        || Comments.Advance(true,1800.f,110.f,0.f,9.f,18.)!=0)
        return TEXT("FAIL: ceiling precedence or duplicate warning");
    Comments.Advance(false,0.f,0.f,0.f,1.f,19.);
    if(Comments.Advance(true,1000.f,101.f,0.f,5.f,24.)!=4)
        return TEXT("FAIL: speed dwell or cross-flight altitude cooldown");
    Comments.Advance(false,0.f,0.f,0.f,1.f,25.);
    if(Comments.Advance(true,1000.f,101.f,0.f,5.f,30.)!=0)
        return TEXT("FAIL: comments repeat during cross-flight cooldown");
    if(WingAda::FlightCommentContext(false,1900.f,150.f,100.f)!=0
        || WingAda::FlightCommentContext(true,999.f,99.f,0.f)!=0
        || !WingAda::UnsafeAltitude(1500.f,100.f) || WingAda::UnsafeAltitude(1500.f,-100.f))
        return TEXT("FAIL: flight-only context, expiry or climb-rate ceiling lead");
    Comments.Advance(false,0.f,0.f,0.f,0.1f,700.);
    if(Comments.Advance(true,1000.f,100.f,0.f,4.f,704.)!=1
        || Comments.Advance(true,1000.f,100.f,0.f,1.f,705.)!=4)
        return TEXT("FAIL: cooldown recovery or five-second speed threshold");
    return TEXT("PASS: registered Dialogue asset/key resolution, numeric gain/mute/clamp, replay mapping, wing-only minute thresholds/reset, final-reserve depletion, silent refills, and fuel/grid/context warning expiry; gameplay volume/queue/history/network tests required");
#else
    return TEXT("Narrative checks are editor-only");
#endif
}

UFGMessage* UWingAdaComponent::CreateMessageAsset(const FString& Name,const FString& Title,const FString& Subtitle,UAkAudioEvent* Event,bool Repeated)
{
#if WITH_EDITOR
    if(!Name.StartsWith(TEXT("MSG_WingDevelopment_ADA_")) || !Event) return nullptr;
    auto* Package=CreatePackage(*(TEXT("/WingDevelopment/Narrative/")+Name));
    // Saving a partially loaded package can reload its old on-disk object over
    // the edits. Complete that load before finding/creating the message.
    Package->FullyLoad();
    auto* Message=FindObject<UFGMessage>(Package,*Name);
    if(!Message)
    {
        Message=NewObject<UFGMessage>(Package,FName(*Name),RF_Public|RF_Standalone|RF_Transactional);
        FAssetRegistryModule::AssetCreated(Message);
    }
    auto* Sender=LoadClass<UFGMessageSender>(nullptr,TEXT("/Game/FactoryGame/Interface/UI/Message/Sender/Sender_ADA.Sender_ADA_C"));
    if(!Sender) return nullptr;
    Message->mTitle=FText::FromString(Title);
    Message->mMessage=FText::FromString(Subtitle);
    Message->mAudioEvent=Event;
    Message->mSubtitles={FMessageSubtitle(FText::FromString(Subtitle),Sender,0.f,nullptr)};
    Message->mMessageSharing=EMessageSharing::EMS_NeverShare;
    Message->mTrigger=nullptr;
    Message->mConditions.Empty();
    Message->mCanBeQueued=true;
    Message->mCanBeRepeated=Repeated;
    Message->mCanInterrupt=false;
    Message->mPlayInterruptMessage=false;
    Message->mBlockedByCooldown=false;
    // Normal priority; mCanInterrupt remains false.
    Message->mPriority=1.f;
    Message->mTriggerDelay=0.f;
    Message->mIsLegacyMessage=false;
    Message->MarkPackageDirty();
    return Message;
#else
    return nullptr;
#endif
}

bool UWingAdaComponent::SetMessageCaptions(UFGMessage* Message,const TArray<FString>& Captions,const TArray<float>& Times)
{
#if WITH_EDITOR
    if(!Message || Captions.IsEmpty() || Captions.Num()!=Times.Num()) return false;
    auto* Sender=LoadClass<UFGMessageSender>(nullptr,TEXT("/Game/FactoryGame/Interface/UI/Message/Sender/Sender_ADA.Sender_ADA_C"));
    if(!Sender) return false;
    TArray<FMessageSubtitle> Subtitles;
    for(int32 I=0;I<Captions.Num();++I)
    {
        if(Captions[I].IsEmpty() || Captions[I].Contains(TEXT("\n")) || !FMath::IsFinite(Times[I]) || Times[I]<0.f
            || (I==0 && Times[I]!=0.f) || (I>0 && Times[I]<=Times[I-1])) return false;
        const FText Text=FText::ChangeKey(TEXT("WingDevelopment.Narrative"),Message->GetName()+FString::Printf(TEXT(".Subtitle%d"),I),FText::FromString(Captions[I]));
        Subtitles.Emplace(Text,Sender,Times[I],nullptr);
    }
    Message->mSubtitles=MoveTemp(Subtitles);
    Message->MarkPackageDirty();
    return true;
#else
    return false;
#endif
}
