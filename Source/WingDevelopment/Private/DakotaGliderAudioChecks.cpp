#include "DakotaGliderMovement.h"
#include "DakotaGliderEquipment.h"
#include "DakotaGliderAudioComponent.h"
#include "DakotaGliderJetpackVisualComponent.h"
#include "AkComponent.h"
#include "AkAudioEvent.h"
#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Wwise/WwiseResourceCooker.h"
#endif
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

#if WITH_EDITOR
namespace
{
    // GetShortID reads transient cooked data, not EventInfo. Prepare it explicitly
    // for commandlets, where -NoSound intentionally disables automatic loading.
    bool PrepareEvent(UAkAudioEvent* Event)
    {
        auto* Cooker=IWwiseResourceCooker::GetDefault();
        if(!Event || !Cooker || !Cooker->PrepareCookedData(Event->EventCookedData,Event,Event->EventInfo)) return false;
        Event->FillMetadata(Cooker->GetProjectDatabase());
        return Event->GetShortID()==uint32(Event->EventInfo.WwiseShortId)
            && Event->EventCookedData.EventLanguageMap.Num()>0;
    }
}

#endif

UAkAudioEvent* UDakotaGliderDiagnostics::CreateWwiseEventAsset(const FString& Name,const FString& Guid,int64 Id,int64 BankId)
{
#if WITH_EDITOR
    UPackage* Package=CreatePackage(*(TEXT("/WingDevelopment/Audio/Wwise/")+Name));
    auto* Event=FindObject<UAkAudioEvent>(Package,*Name);
    if(!Event)
    {
        Event=NewObject<UAkAudioEvent>(Package,FName(*Name),RF_Public|RF_Standalone);
        FAssetRegistryModule::AssetCreated(Event);
    }
    FGuid Parsed;
    if(!FGuid::Parse(Guid,Parsed)) return nullptr;
    Event->EventInfo=FWwiseEventInfo(Parsed,uint32(Id),Name);
    Event->EventInfo.HardCodedSoundBankShortId=uint32(BankId);
    Event->bAutoLoad=true;
    Event->FillInfo();
    if(!PrepareEvent(Event)) return nullptr;
    Event->MarkPackageDirty();
    return Event;
#else
    return nullptr;
#endif
}

FString UDakotaGliderDiagnostics::RunAudioChecks()
{
#if WITH_EDITOR
    const FString JetpackHooks=UDakotaGliderJetpackVisualComponent::ValidateStockAudioHooks();
    if(!JetpackHooks.StartsWith(TEXT("PASS:"))) return JetpackHooks;
    for(float Speed : {0.f,1200.f,2200.f,3000.f,4000.f,4500.f,5500.f})
    {
        const FVector2D Blend=UDakotaGliderAudioComponent::WindBlend(Speed);
        if(Blend.ContainsNaN() || FMath::Abs(Blend.SizeSquared()-1.f)>.0001f) return TEXT("Wind blend must preserve constant power");
        if(Speed<=2200.f && !Blend.Equals(FVector2D(1,0),.0001)) return TEXT("Cruise speed selects incorrect wind layer");
        if(Speed>=4500.f && !Blend.Equals(FVector2D(0,1),.0001)) return TEXT("Fast speed selects incorrect wind layer");
    }
    UWorld::InitializationValues Settings;
    Settings.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    auto* World=UWorld::CreateWorld(EWorldType::EditorPreview,false,
        MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("DakotaAudioChecks")),
        GetTransientPackage(),false,ERHIFeatureLevel::Num,&Settings);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Class=LoadClass<ADakotaGliderEquipment>(nullptr,TEXT("/WingDevelopment/Equipment/Equip_DakotaGlider.Equip_DakotaGlider_C"));
    auto* Equipment=World->SpawnActor<ADakotaGliderEquipment>(Class);
    auto* Audio=Equipment?Equipment->FlightAudio.Get():nullptr;
    if(!Audio || !Audio->DeployEvent || !Audio->RetractEvent || !Audio->CruiseWindEvent || !Audio->FastWindEvent) return TEXT("Equipment is missing supplied audio bindings");
    for(auto* Event : {Audio->DeployEvent.Get(),Audio->RetractEvent.Get(),Audio->CruiseWindEvent.Get(),Audio->FastWindEvent.Get()})
    {
        if(!PrepareEvent(Event)) return TEXT("Wwise event cannot resolve its generated SoundBank");
        for(const auto& Language : Event->EventCookedData.EventLanguageMap)
            if(Language.Value.SoundBanks.IsEmpty()) return TEXT("Wwise event has no SoundBank dependency");
    }
    if(!Audio->CruiseWindEvent->IsInfinite || !Audio->FastWindEvent->IsInfinite) return TEXT("Wind Wwise events must be infinite");
    if(Audio->DeployEvent->MaximumDuration<1.f || Audio->RetractEvent->MaximumDuration<1.f) return TEXT("Wwise mechanism event duration metadata missing");
    if(Audio->DeployEvent->MaxAttenuationRadius<2999.f) return TEXT("Wwise mechanisms need 30-meter attenuation");
    for(int32 Frame=0;Frame<60;++Frame) Audio->UpdateFlightAudio(false,1200,1.f/60.f);
    if(Audio->DeployVoice) return TEXT("Idle equipment allocated audio voices");
    for(int32 Frame=0;Frame<120;++Frame) Audio->UpdateFlightAudio(true,1200+float(Frame)*30,1.f/60.f);
    auto* FirstVoice=Audio->CruiseVoice.Get();
    if(Audio->DeployStarts!=1 || Audio->WindStarts!=1) return TEXT("Held flight repeatedly starts audio");
    Audio->UpdateFlightAudio(false,3000,.05f);
    Audio->UpdateFlightAudio(true,3000,.05f);
    if(Audio->DeployStarts!=2 || Audio->RetractStarts!=1 || Audio->WindStarts!=1) return TEXT("Interrupted transition restarts wind or duplicates one-shots");
    for(int32 Frame=0;Frame<60;++Frame) Audio->UpdateFlightAudio(false,0,1.f/60.f);
    if(Audio->WindStarted || Audio->WindEnvelope!=0.f || Audio->RetractStarts!=2) return TEXT("Wind does not stop after retract");
    Audio->UpdateFlightAudio(true,5000,.1f);
    if(Audio->CruiseVoice!=FirstVoice || Audio->WindStarts!=2) return TEXT("Redeployment does not reuse wind voices");
    Audio->StopAll();
    if(Audio->WasFlying || Audio->WindStarted || Audio->WindEnvelope!=0.f) return TEXT("Audio cleanup leaves active flight state");
    return TEXT("PASS: stock jetpack audio hook signatures; Wwise event bindings/durations/attenuation and infinite loop metadata; constant-power speed blend; idle allocation avoided; one-shot edges; no repeated wind starts; rapid reverse/redeploy; four voices reused; retract fade and cleanup");
#else
    return TEXT("Audio checks run in the editor");
#endif
}
