#include "DakotaGliderAudioComponent.h"
#include "AkComponent.h"
#include "AkAudioEvent.h"
#include "AkGameplayStatics.h"
#include "GameFramework/Actor.h"
#include "FGGameUserSettings.h"

UDakotaGliderAudioComponent::UDakotaGliderAudioComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
}

FVector2D UDakotaGliderAudioComponent::WindBlend(float SpeedCm)
{
    // Cruise below 22m/s; full fast-flight timbre at 45m/s. Constant-power blend.
    const float Alpha=FMath::SmoothStep(2200.f,4500.f,FMath::Max(SpeedCm,0.f));
    const float Angle=Alpha*UE_HALF_PI;
    return FVector2D(FMath::Cos(Angle),FMath::Sin(Angle));
}

void UDakotaGliderAudioComponent::SetAudioMount(USceneComponent* Mount)
{
    AudioMount=Mount;
}

void UDakotaGliderAudioComponent::EnsurePlayers(bool LocalWind)
{
    if(!GetOwner() || GetNetMode()==NM_DedicatedServer) return;
    auto Make=[this](const TCHAR* Name)
    {
        auto* Voice=NewObject<UAkComponent>(GetOwner(),Name,RF_Transient);
        // CSS only updates Wwise emitter positions while the component is active.
        // An inactive emitter stays at the world origin: 2D wind still plays,
        // but the attenuated mechanism sounds are inaudible near the player.
        Voice->SetAutoActivate(true);
        Voice->SetStopWhenOwnerDestroyed(true);
        Voice->bUseReverbVolumes=false;
        Voice->SetupAttachment(AudioMount?AudioMount.Get():GetOwner()->GetRootComponent());
        GetOwner()->AddInstanceComponent(Voice);
        Voice->RegisterComponent();
        Voice->SetOutputBusVolume(0.f);
        return Voice;
    };
    if(!DeployVoice)
    {
        DeployVoice=Make(TEXT("GliderDeployWwise"));
        RetractVoice=Make(TEXT("GliderRetractWwise"));
    }
    if(LocalWind && !CruiseVoice)
    {
        CruiseVoice=Make(TEXT("GliderCruiseWindWwise"));
        FastVoice=Make(TEXT("GliderFastWindWwise"));
    }
}

float UDakotaGliderAudioComponent::ReadUserVolume() const
{
    auto* Settings=UFGGameUserSettings::GetFGGameUserSettings();
    if(!Settings || !Settings->HasInitialized()) return 1.f;
    auto Read=[Settings](const TCHAR* Name)
    {
        const FVariant Value=Settings->GetOptionValue(Name,FVariant(1.f));
        if(Value.GetType()==EVariantTypes::Float) return FMath::Clamp(Value.GetValue<float>(),0.f,1.f);
        if(Value.GetType()==EVariantTypes::Double) return float(FMath::Clamp(Value.GetValue<double>(),0.,1.));
        return 1.f;
    };
    // Wwise already applies the game master bus volume.
    return Read(TEXT("RTPC.Menu_Volume_SoundEffects"))
        *Read(TEXT("RTPC.Menu_Volume_Equipment"));
}

void UDakotaGliderAudioComponent::UpdateFlightAudio(bool Flying,float SpeedCm,float DeltaSeconds,bool LocalWind)
{
    if(GetNetMode()==NM_DedicatedServer) return;
    const float Dt=FMath::Max(DeltaSeconds,0.f);
    SettingsElapsed+=Dt;
    if(SettingsElapsed>=.1f) {UserVolume=ReadUserVolume();SettingsElapsed=0.f;}
    if(!DeployVoice && !Flying) return;
    EnsurePlayers(LocalWind);
    if(!DeployVoice) return;
    DeployVoice->SetOutputBusVolume(MechanismVolume*UserVolume);
    RetractVoice->SetOutputBusVolume(MechanismVolume*UserVolume);
    if(Flying!=WasFlying)
    {
        if(Flying)
        {
            if(RetractPlayingId) UAkGameplayStatics::StopPlayingId(int32(RetractPlayingId),50);
            if(DeployEvent) DeployPlayingId=DeployVoice->PostAkEvent(DeployEvent);
#if WITH_EDITOR
            ++DeployStarts;
#endif
        }
        else
        {
            if(DeployPlayingId) UAkGameplayStatics::StopPlayingId(int32(DeployPlayingId),50);
            if(RetractEvent) RetractPlayingId=RetractVoice->PostAkEvent(RetractEvent);
#if WITH_EDITOR
            ++RetractStarts;
#endif
        }
        WasFlying=Flying;
    }
    if(!LocalWind || !CruiseVoice) return;
    if(Flying && !WindStarted)
    {
        CruiseVoice->SetOutputBusVolume(0.f);
        FastVoice->SetOutputBusVolume(0.f);
        if(CruiseWindEvent) CruiseVoice->PostAkEvent(CruiseWindEvent);
        if(FastWindEvent) FastVoice->PostAkEvent(FastWindEvent);
        WindStarted=true;
        SmoothedSpeed=FMath::Max(SpeedCm,0.f);
#if WITH_EDITOR
        ++WindStarts;
#endif
    }
    WindEnvelope=FMath::FInterpConstantTo(WindEnvelope,Flying?1.f:0.f,Dt,1.f/.18f);
    SmoothedSpeed=FMath::FInterpTo(SmoothedSpeed,FMath::Max(SpeedCm,0.f),Dt,6.f);
    const FVector2D Blend=WindBlend(SmoothedSpeed);
    const float Intensity=FMath::Lerp(.45f,1.f,FMath::Clamp(SmoothedSpeed/5500.f,0.f,1.f));
    const float Gain=WindVolume*UserVolume*WindEnvelope*Intensity;
    CruiseVoice->SetOutputBusVolume(Gain*Blend.X*.8f);
    FastVoice->SetOutputBusVolume(Gain*Blend.Y);
    if(!Flying && WindStarted && WindEnvelope<=0.f)
    {
        CruiseVoice->Stop();FastVoice->Stop();WindStarted=false;
    }
}

void UDakotaGliderAudioComponent::StopAll()
{
    for(auto* Voice : {DeployVoice.Get(),RetractVoice.Get(),CruiseVoice.Get(),FastVoice.Get()})
        if(Voice) Voice->Stop();
    DeployPlayingId=RetractPlayingId=0;
    WasFlying=WindStarted=false;
    WindEnvelope=SmoothedSpeed=0.f;
}

void UDakotaGliderAudioComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    StopAll();
    Super::EndPlay(Reason);
}
