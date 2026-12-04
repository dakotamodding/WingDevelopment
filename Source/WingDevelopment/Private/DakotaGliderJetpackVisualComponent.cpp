#include "DakotaGliderJetpackVisualComponent.h"
#include "WingDevelopmentLog.h"
#include "DakotaGliderEquipment.h"
#include "VectorWingFlight.h"
#include "Equipment/FGJetPack.h"
#include "FGJetPackFuelParameters.h"
#include "FGCharacterPlayer.h"
#include "FGCharacterMovementComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Particles/ParticleSystemComponent.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleEmitter.h"
#include "Particles/ParticleLODLevel.h"
#include "Particles/Velocity/ParticleModuleVelocity.h"
#include "Particles/Location/ParticleModuleLocation.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "AkGameplayStatics.h"
#include "AkComponent.h"
#include "AkAudioEvent.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
    FTransform ReadStockExhaustFrame(UParticleSystem* System)
    {
        FVector SourceAxis=FVector::ForwardVector,SourceOrigin=FVector::ZeroVector;
        double StrongestVelocity=0.0;
        for(const auto& EmitterRef:System->Emitters)
        {
            UParticleEmitter* Emitter=EmitterRef;
            auto* LOD=Emitter?Emitter->GetLODLevel(0):nullptr;
            if(!LOD) continue;
            FVector Velocity=FVector::ZeroVector,Origin=FVector::ZeroVector;
            for(const auto& ModuleRef:LOD->Modules)
            {
                UParticleModule* Module=ModuleRef;
                FVector Min,Max;
                if(auto* InitialVelocity=Cast<UParticleModuleVelocity>(Module))
                {
                    InitialVelocity->StartVelocity.GetRange(Min,Max);
                    Velocity+=(Min+Max)*0.5;
                }
                if(auto* Location=Cast<UParticleModuleLocation>(Module))
                {
                    Location->StartLocation.GetRange(Min,Max);
                    Origin+=(Min+Max)*0.5;
                }
            }
            if(Velocity.SizeSquared()>StrongestVelocity)
            {
                StrongestVelocity=Velocity.SizeSquared();
                const FVector Absolute=Velocity.GetAbs();
                const int32 Axis=Absolute.X>=Absolute.Y && Absolute.X>=Absolute.Z?0:Absolute.Y>=Absolute.Z?1:2;
                SourceAxis=FVector::ZeroVector;
                SourceAxis[Axis]=Velocity[Axis]>=0.0?1.0:-1.0;
                SourceOrigin=Origin;
            }
        }
        return FTransform(FRotationMatrix::MakeFromX(SourceAxis).ToQuat(),SourceOrigin);
    }

    FTransform MapStockExhaustToOutlet(const FTransform& Outlet,const FTransform& Source)
    {
        const FVector SourceAxis=Source.GetUnitAxis(EAxis::X).GetAbs();
        const FVector Scale=FVector(1.0)+(Outlet.GetScale3D().X-1.0)*SourceAxis;
        const FQuat Rotation=(Outlet.GetRotation()*Source.GetRotation().Inverse()).GetNormalized();
        const FVector Position=Outlet.GetLocation()-Rotation.RotateVector(Scale*Source.GetLocation());
        return FTransform(Rotation,Position,Scale);
    }

    void SetVisualCharacter(AFGJetPack* Actor,AFGCharacterPlayer* Character)
    {
        // Supply context for stock visual functions without calling Equip:
        // no equipment-slot registration, input bindings, fuel or movement logic.
        if(auto* Property=FindFProperty<FObjectPropertyBase>(Actor->GetClass(),TEXT("mPlayerCharacter")))
            Property->SetObjectPropertyValue_InContainer(Actor,Character);
    }
}

UDakotaGliderJetpackVisualComponent::UDakotaGliderJetpackVisualComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
    PrimaryComponentTick.TickGroup=TG_PostUpdateWork;
    // CDOs can be constructed before the dedicated-client UI module is ready.
    // Loading the stock equipment here can pull its native/UI dependencies into
    // that early phase. Keep only a path until an equipped wing needs visuals.
    JetpackClass=TSoftClassPtr<AFGJetPack>(FSoftObjectPath(TEXT("/Game/FactoryGame/Equipment/JetPack/Equip_JetPack.Equip_JetPack_C")));
}

bool UDakotaGliderJetpackVisualComponent::CreateVisuals(AFGCharacterPlayer* Character)
{
    if(CreationFailed || !Character || !Character->GetMesh3P()) return false;
    auto* VisualClass=JetpackClass.LoadSynchronous();
    if(!VisualClass)
    {
        CreationFailed=true;
        UE_LOG(LogWingDevelopment,Warning,TEXT("Unable to load cosmetic jetpack class %s"),*JetpackClass.ToString());
        return false;
    }
    FActorSpawnParameters Params;
    Params.Owner=GetOwner();Params.Instigator=Character;
    Params.ObjectFlags|=RF_Transient;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.bDeferConstruction=true;
    Jetpack=GetWorld()->SpawnActor<AFGJetPack>(VisualClass,FTransform::Identity,Params);
    if(!Jetpack) {CreationFailed=true;return false;}
    // Every rendering peer owns a local cosmetic instance. Only the wings'
    // existing boost/fuel state replicates; this actor never ticks gameplay.
    Jetpack->SetReplicates(false);
    Jetpack->FinishSpawning(FTransform::Identity);
    Jetpack->SetActorTickEnabled(false);
    Jetpack->SetActorEnableCollision(false);
    GetWorld()->GetTimerManager().ClearAllTimersForObject(Jetpack);
    SetVisualCharacter(Jetpack,Character);
    auto* Mesh=Character->GetMesh3P();
    FName Socket(TEXT("backpack"));
    if(!Mesh->DoesSocketExist(Socket)) Socket=TEXT("spine_03");
    Jetpack->AttachToComponent(Mesh,FAttachmentTransformRules::SnapToTargetNotIncludingScale,Socket);
    TInlineComponentArray<UPrimitiveComponent*> Primitives(Jetpack);
    for(auto* Primitive:Primitives)
    {
        Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Primitive->SetGenerateOverlapEvents(false);
        Primitive->SetCanEverAffectNavigation(false);
        Primitive->SetOnlyOwnerSee(false);
        Primitive->SetOwnerNoSee(false);
    }
    Jetpack->SetActorHiddenInGame(false);
    if(auto* Root=Jetpack->GetRootComponent()) Root->SetVisibility(true,true);
    if(const auto* Wings=Cast<ADakotaGliderEquipment>(GetOwner());Wings && Wings->VectorWings)
    {
        // Vector Wings contain their own engine. Keep the cosmetic actor as an
        // audio host, with no stock pack geometry layered over the new model.
        TInlineComponentArray<UMeshComponent*> Meshes(Jetpack);
        for(auto* Part:Meshes) {Part->SetVisibility(false,false);Part->SetHiddenInGame(true,false);}
    }
    AttachedCharacter=Character;
    PrepareBoostAudio(Character->IsLocallyControlled());
    DisplayedFuelIndex=INDEX_NONE;
    ExhaustActive=BoostAudioActive=false;AudioUpdateRemaining=0.f;
    RouteVectorExhaust();
    UE_LOG(LogWingDevelopment,Verbose,TEXT("stock jetpack cosmetic attached; gameplay tick/replication/collision disabled"));
    return true;
}

void UDakotaGliderJetpackVisualComponent::RouteVectorExhaust()
{
    auto* Wings=Cast<ADakotaGliderEquipment>(GetOwner());
    if(!Jetpack || !Wings || !Wings->VectorWings || !Wings->ExpandableWings) return;
    TInlineComponentArray<UParticleSystemComponent*> Emitters(Jetpack);
    for(auto* Emitter:Emitters)
    {
        const FString Name=Emitter->GetName();
        const int32 Outlet=Name.StartsWith(TEXT("JetpackExhaust1"))?0:
            Name.StartsWith(TEXT("JetpackExhaust2"))?1:INDEX_NONE;
        if(Outlet!=INDEX_NONE && VectorExhaustOutlets.IsValidIndex(Outlet))
        {
            FTransform SourceFrame=FTransform::Identity;
            if(auto* Template=Emitter->Template.Get())
            {
                const TWeakObjectPtr<UParticleSystem> Key(Template);
                if(!StockExhaustFrames.Contains(Key))
                {
                    StockExhaustFrames.Add(Key,ReadStockExhaustFrame(Template));
                    UE_LOG(LogWingDevelopment,Verbose,TEXT("Vector stock exhaust %s source axis=%s origin=%s"),
                        *GetNameSafe(Template),*StockExhaustFrames[Key].GetUnitAxis(EAxis::X).ToString(),
                        *StockExhaustFrames[Key].GetLocation().ToString());
                }
                SourceFrame=StockExhaustFrames[Key];
            }
            const FTransform Target=MapStockExhaustToOutlet(VectorExhaustOutlets[Outlet],SourceFrame);
            const bool Reset=Emitter->IsActive() && (Emitter->GetAttachParent()!=Wings->ExpandableWings
                || !Emitter->GetRelativeTransform().Equals(Target,0.001f));
            Emitter->bAutoManageAttachment=false;
            Emitter->SetAbsolute(false,false,false);
            Emitter->AttachToComponent(Wings->ExpandableWings,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
            Emitter->SetRelativeTransform(Target);
            Emitter->SetVisibility(true,false);
            Emitter->SetHiddenInGame(false,false);
            if(Reset) Emitter->ActivateSystem(true);
        }
        else
        {
            // The stock third outlet has no counterpart on the two-nozzle engine.
            Emitter->DeactivateSystem();
            Emitter->SetVisibility(false,false);
            Emitter->SetHiddenInGame(true,false);
        }
    }
    // Stock fuel/thrust hooks can refresh visibility. Keep only the integrated
    // engine visible after those hooks, without hiding audio or particle children.
    TInlineComponentArray<UMeshComponent*> Meshes(Jetpack);
    for(auto* Mesh:Meshes) {Mesh->SetVisibility(false,false);Mesh->SetHiddenInGame(true,false);}
}

void UDakotaGliderJetpackVisualComponent::SetExhaust(bool Active,int32 FuelIndex)
{
    if(!Jetpack || (ExhaustActive==Active && DisplayedFuelIndex==FuelIndex)) return;
    const auto* Wings=Cast<ADakotaGliderEquipment>(GetOwner());
    const bool IntegratedEngine=Wings && Wings->VectorWings;
    auto* Function=Jetpack->FindFunction(TEXT("UpdateJetPackVFX"));
    auto* Thrust=Function?FindFProperty<FBoolProperty>(Function,TEXT("IsThrusting")):nullptr;
    auto* CanThrust=Function?FindFProperty<FBoolProperty>(Function,TEXT("CanThrust")):nullptr;
    auto* CurrentFuel=FindFProperty<FIntProperty>(Jetpack->GetClass(),TEXT("mCurrentFuelType"));
    auto* IsThrusting=FindFProperty<FBoolProperty>(Jetpack->GetClass(),TEXT("mIsThrusting"));
    if(!Thrust || !CanThrust || !CurrentFuel || !IsThrusting)
    {
        UE_LOG(LogWingDevelopment,Error,TEXT("stock jetpack visual function signature mismatch"));
        CreationFailed=true;ExhaustActive=false;ReleaseVisuals();return;
    }
    if(DisplayedFuelIndex!=FuelIndex)
    {
        CurrentFuel->SetPropertyValue_InContainer(Jetpack,FuelIndex);
        // Native notification broadcasts the fuel-type change, allowing the
        // shipped Blueprint to select particle templates before activation.
        if(auto* Notify=Jetpack->FindFunction(TEXT("OnRep_CurrentFuelType")))
            Jetpack->ProcessEvent(Notify,nullptr);
    }
    IsThrusting->SetPropertyValue_InContainer(Jetpack,Active);
    FStructOnScope Args(Function);
    Thrust->SetPropertyValue_InContainer(Args.GetStructMemory(),Active);
    CanThrust->SetPropertyValue_InContainer(Args.GetStructMemory(),Active);
    // Keep the native SetIsThrusting path disabled: it includes RPC/gameplay
    // noise handling. Call the shipped Blueprint's presentation hooks directly.
    Jetpack->ProcessEvent(Function,Args.GetStructMemory());
    if(IntegratedEngine) RouteVectorExhaust();
    ExhaustActive=Active;DisplayedFuelIndex=FuelIndex;
}

void UDakotaGliderJetpackVisualComponent::TickComponent(float Dt,ELevelTick TickType,FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(Dt,TickType,TickFunction);
    auto* Wings=Cast<ADakotaGliderEquipment>(GetOwner());
    auto* Character=Wings?Wings->GetInstigatorCharacter():nullptr;
    auto* Move=Character?Cast<UFGCharacterMovementComponent>(Character->GetCharacterMovement()):nullptr;
    if(GetNetMode()==NM_DedicatedServer || !Wings || !Wings->PoweredWings || !Wings->IsEquipped()
        || !Character || !Character->IsAliveAndWell() || Character->IsRagdolled() || Character->IsDrivingVehicle()
        || (Move && Move->IsInHyperPipe()))
    {
        ReleaseVisuals();return;
    }
    if(Jetpack && (!IsValid(Jetpack) || AttachedCharacter.Get()!=Character)) ReleaseVisuals();
    if(!Jetpack && !CreateVisuals(Character)) return;
    // Resolve fuel indices from the stock fuel list rather than assuming its order.
    int32 FuelIndex=0;
    float StockFuelCapacity=1.f;
    const auto* ActiveFuel=Wings->FindFuel(Wings->CurrentFuelIndex);
    const auto FuelClass=Wings->FuelBoostActive && ActiveFuel?ActiveFuel->FuelClass:Wings->GetWingHUDFuelClass();
    if(auto* Allowed=FindFProperty<FArrayProperty>(Jetpack->GetClass(),TEXT("mAllowedFuelTypes")))
    {
        FScriptArrayHelper Values(Allowed,Allowed->ContainerPtrToValuePtr<void>(Jetpack));
        auto* Inner=CastField<FObjectPropertyBase>(Allowed->Inner);
        for(int32 I=0;Inner && I<Values.Num();++I)
            if(auto* Fuel=Cast<UFGJetPackFuelParameters>(Inner->GetObjectPropertyValue(Values.GetRawPtr(I))))
                if(Fuel->mFuelTypeDesc==FuelClass) {FuelIndex=I;StockFuelCapacity=Fuel->mMaxFuel;break;}
    }
    // Mirror fuel only for the stock presentation's RTPCs. The cosmetic actor
    // never consumes/refills fuel or runs the native jetpack tick.
    if(auto* Fuel=FindFProperty<FFloatProperty>(Jetpack->GetClass(),TEXT("mCurrentFuel")))
        Fuel->SetPropertyValue_InContainer(Jetpack,float(Wings->GetWingHUDFuelPercent())*StockFuelCapacity);
    const bool Thrust=(Wings->IsGliding() && Wings->FuelBoostActive && !Wings->Airbraking) || Wings->HasHoverSupport();
    SetExhaust(Thrust,FuelIndex);
    if(!IsValid(Jetpack)) return;
    // Exhaust can stay active while its energy source changes. Audio follows
    // that source independently, using the same grid-hover predicate as the HUD.
    SetEngineAudioSource(!Wings->IsFlightActive() || !Thrust?EEngineSource::Off:Wings->ShouldShowHoverPowerHUD()?EEngineSource::Grid:EEngineSource::Fuel);
    if(Wings->VectorWings) RouteVectorExhaust();
    UpdateBoostAudio(Dt);
    UpdateGridAudio(Dt);
}

void UDakotaGliderJetpackVisualComponent::ReleaseVisuals()
{
    SetEngineAudioSource(EEngineSource::Off);
    // Cleanup also handles failed/incomplete creation and an invalid actor.
    StopBoostAudio();StopGridAudio();
    if(IsValid(Jetpack))
    {
        if(ExhaustActive) SetExhaust(false,DisplayedFuelIndex);
        if(IsValid(Jetpack))
        {
            UAkGameplayStatics::StopActor(Jetpack);
            SetVisualCharacter(Jetpack,nullptr);
            Jetpack->Destroy();
        }
    }
    BoostVoice=nullptr;BoostPlayingId=0;
    GridVoice=nullptr;GridPlayingId=0;GridAudioUpdateRemaining=0.f;
    Jetpack=nullptr;AttachedCharacter.Reset();ExhaustActive=BoostAudioActive=false;AudioUpdateRemaining=0.f;DisplayedFuelIndex=INDEX_NONE;
    StockExhaustFrames.Empty();
}

FString UDakotaGliderJetpackVisualComponent::ValidateExhaustFrameMath()
{
#if WITH_EDITOR
    const FTransform Outlet(FRotator(13.f,175.f,0.f),FVector(-56.f,12.f,35.f),FVector(3,1,1));
    for(const FVector Axis:{FVector::ForwardVector,-FVector::ForwardVector,FVector::RightVector,
        -FVector::RightVector,FVector::UpVector,-FVector::UpVector})
    {
        const FTransform Source(FRotationMatrix::MakeFromX(Axis).ToQuat(),FVector(10,-4,7));
        const FTransform Target=MapStockExhaustToOutlet(Outlet,Source);
        if(!Target.TransformPosition(Source.GetLocation()).Equals(Outlet.GetLocation(),0.001))
            return TEXT("FAIL: authored particle origin did not map to nozzle lip");
        if(!Target.TransformVector(Axis).Equals(Outlet.GetUnitAxis(EAxis::X)*3.0,0.001))
            return TEXT("FAIL: stock plume direction/axial scale did not map rearward");
        for(const EAxis::Type Side:{EAxis::Y,EAxis::Z})
            if(!FMath::IsNearlyEqual(Target.TransformVector(Source.GetUnitAxis(Side)).Size(),1.0,0.001))
                return TEXT("FAIL: plume direction correction changed exhaust width");
    }
    return TEXT("PASS: six stock emission axes and authored offsets map to rear nozzle frames, preserving 3x length and original width");
#else
    return TEXT("Exhaust frame checks are editor-only");
#endif
}

void UDakotaGliderJetpackVisualComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ReleaseVisuals();Super::EndPlay(Reason);
}

bool UDakotaGliderJetpackVisualComponent::CallAudioHook(FName Name)
{
    auto* Function=IsValid(Jetpack)?Jetpack->FindFunction(Name):nullptr;
    if(!Function || Function->NumParms!=0)
    {
        if(!AudioHookErrorLogged)
        {
            UE_LOG(LogWingDevelopment,Error,TEXT("missing stock jetpack audio hook %s"),*Name.ToString());
            AudioHookErrorLogged=true;
        }
        return false;
    }
    Jetpack->ProcessEvent(Function,nullptr);
    return true;
}

void UDakotaGliderJetpackVisualComponent::StopBoostAudio()
{
    if(BoostAudioActive && IsValid(BoostVoice))
    {
        if(BoostReleaseEvent) BoostVoice->PostAkEvent(BoostReleaseEvent);
        if(BoostStopEvent) BoostVoice->PostAkEvent(BoostStopEvent);
        // Also stop our own playing ID, so abrupt equipment/boost transitions
        // cannot leave a thrust loop running even if the stock stop differs.
    }
    if(BoostPlayingId) UAkGameplayStatics::StopPlayingId(int32(BoostPlayingId),100);
    BoostPlayingId=0;
    BoostAudioActive=false;AudioUpdateRemaining=0.f;
}

bool UDakotaGliderJetpackVisualComponent::PrepareGridAudio()
{
    if(GridVoice) return true;
    if(GridAudioLoadFailed || !IsValid(Jetpack)) return false;
    // Verified against the current shipped AssetRegistry and stock engine bank.
    // Runtime references preserve the game's actual media and bus routing.
    auto Load=[](const TCHAR* Name)
    {
        auto* Event=LoadObject<UAkAudioEvent>(nullptr,*FString::Printf(TEXT("/Game/WwiseAudio/Events/Equipment/HoverPack/%s.%s"),Name,Name));
        if(Event && !Event->IsLoaded()) Event->LoadData();
        return Event;
    };
    GridStartEvent=Load(TEXT("Play_HoverPack_Engine"));
    GridStopEvent=Load(TEXT("Stop_HoverPack_Engine"));
    if(!GridStartEvent || !GridStopEvent)
    {
        GridAudioLoadFailed=true;
        UE_LOG(LogWingDevelopment,Error,TEXT("stock hoverpack engine Wwise events are unavailable"));
        return false;
    }
    GridVoice=NewObject<UAkComponent>(Jetpack,TEXT("WingGridHoverWwise"),RF_Transient);
    GridVoice->SetAutoActivate(true);
    GridVoice->SetStopWhenOwnerDestroyed(true);
    GridVoice->SetupAttachment(Jetpack->GetRootComponent());
    Jetpack->AddInstanceComponent(GridVoice);
    GridVoice->RegisterComponent();
    return true;
}

void UDakotaGliderJetpackVisualComponent::SetEngineAudioSource(EEngineSource Source)
{
    if(Source==EngineSource) return;
    // Stop the previous source first, including its owned playing ID. Source
    // changes do not retrigger VFX, equip hooks, fuel or movement logic.
    if(EngineSource==EEngineSource::Fuel)
    {
        StopBoostAudio();
#if WITH_EDITOR
        ++FuelStopEdges;
#endif
    }
    if(EngineSource==EEngineSource::Grid)
    {
        StopGridAudio();
#if WITH_EDITOR
        ++GridStopEdges;
#endif
    }
    EngineSource=Source;
    if(Source==EEngineSource::Fuel)
    {
        BoostPlayingId=BoostVoice && BoostStartEvent?BoostVoice->PostAkEvent(BoostStartEvent):0;
        BoostAudioActive=BoostPlayingId!=0;AudioUpdateRemaining=0.f;
#if WITH_EDITOR
        ++FuelStartEdges;
#endif
    }
    else if(Source==EEngineSource::Grid)
    {
        if(PrepareGridAudio())
        {
            GridAudioUpdateRemaining=0.f;
            UpdateGridAudio(0.f);
            GridPlayingId=GridVoice->PostAkEvent(GridStartEvent);
        }
#if WITH_EDITOR
        ++GridStartEdges;
#endif
    }
    UE_LOG(LogWingDevelopment,Verbose,TEXT("engine audio source=%d fuelId=%u gridId=%u"),int32(Source),BoostPlayingId,GridPlayingId);
}

void UDakotaGliderJetpackVisualComponent::UpdateGridAudio(float Dt)
{
    if(EngineSource!=EEngineSource::Grid || !GridVoice) return;
    GridAudioUpdateRemaining-=FMath::Max(Dt,0.f);
    if(GridAudioUpdateRemaining>0.f) return;
    const auto* Wings=Cast<ADakotaGliderEquipment>(GetOwner());
    const auto* Character=Wings?Wings->GetInstigatorCharacter():nullptr;
    const float Speed=Character?Character->GetVelocity().Size():0.f;
    const float Percent=FMath::Clamp(Speed/(VectorWingFlight::HoverSpeed*VectorWingFlight::SprintMultiplier)*100.f,0.f,100.f);
    // RTPC_HoverPack hashes to 673488200, the 0..100 movement parameter in
    // the shipped engine bank. Set it only on this owned emitter, never globally.
    GridVoice->SetRTPCValue(nullptr,Percent,100,TEXT("RTPC_HoverPack"));
    GridAudioUpdateRemaining=.1f;
}

void UDakotaGliderJetpackVisualComponent::StopGridAudio()
{
    if(GridPlayingId && IsValid(GridVoice) && GridStopEvent) GridVoice->PostAkEvent(GridStopEvent);
    if(GridPlayingId) UAkGameplayStatics::StopPlayingId(int32(GridPlayingId),100);
    GridPlayingId=0;GridAudioUpdateRemaining=0.f;
}

FString UDakotaGliderJetpackVisualComponent::ValidateEngineAudioTransitions()
{
#if WITH_EDITOR
    auto* Audio=NewObject<UDakotaGliderJetpackVisualComponent>();
    // Exercise actual source transitions without posting audio in a commandlet.
    // Keep exhaust active across every transition to cover the original coupling.
    Audio->ExhaustActive=true;
    for(auto Source:{EEngineSource::Fuel,EEngineSource::Grid,EEngineSource::Fuel,EEngineSource::Off,EEngineSource::Grid,EEngineSource::Off})
        for(int32 Frame=0;Frame<120;++Frame) Audio->SetEngineAudioSource(Source);
    if(Audio->FuelStartEdges!=2 || Audio->FuelStopEdges!=2 || Audio->GridStartEdges!=2 || Audio->GridStopEdges!=2)
        return TEXT("FAIL: held power state repeats starts or source changes miss stops");
    if(!Audio->ExhaustActive || Audio->EngineSource!=EEngineSource::Off || Audio->BoostPlayingId || Audio->GridPlayingId)
        return TEXT("FAIL: audio transition changed exhaust or left an owned playing ID");
    Audio->ReleaseVisuals();Audio->ReleaseVisuals();
    if(Audio->ExhaustActive || Audio->BoostVoice || Audio->GridVoice) return TEXT("FAIL: repeated cleanup left presentation state");
    return TEXT("PASS: held fuel/grid states start once; fuel-grid-fuel switches stop the previous source with unchanged exhaust; stop/restart and repeated cleanup; actual playback requires game test");
#else
    return TEXT("Editor checks only");
#endif
}

void UDakotaGliderJetpackVisualComponent::PrepareBoostAudio(bool LocalPlayer)
{
    // These paths were verified in the installed game's AssetRegistry.bin.
    // The SDK strips these assets; load the shipped objects at runtime so their
    // real cooked bank/media dependencies are retained instead of cooking stubs.
    const FString Folder=LocalPlayer?TEXT("/Game/WwiseAudio/Events/Equipment/JetPack/"):
        TEXT("/Game/WwiseAudio/Events/Equipment/Equipment_Gear/JetPack/JetPack_3p/");
    const FString Suffix=LocalPlayer?TEXT(""):TEXT("_3p");
    auto LoadEvent=[&](const TCHAR* BaseName)
    {
        const FString Name=FString(BaseName)+Suffix;
        auto* Event=LoadObject<UAkAudioEvent>(nullptr,*(Folder+Name+TEXT(".")+Name));
        if(Event && !Event->IsLoaded()) Event->LoadData();
        return Event;
    };
    BoostStartEvent=LoadEvent(TEXT("Play_EQ_JetPack_Activate"));
    BoostReleaseEvent=LoadEvent(TEXT("Play_EQ_JetPack_ThrottleOff"));
    BoostStopEvent=LoadEvent(TEXT("Play_EQ_JetPack_Deactivate"));
    if(!BoostStartEvent || !BoostReleaseEvent || !BoostStopEvent)
    {
        UE_LOG(LogWingDevelopment,Error,TEXT("stock jetpack Wwise assets missing: start=%s release=%s stop=%s"),
            *GetNameSafe(BoostStartEvent),*GetNameSafe(BoostReleaseEvent),*GetNameSafe(BoostStopEvent));
        return;
    }
    BoostVoice=NewObject<UAkComponent>(Jetpack,TEXT("WingBoostWwise"),RF_Transient);
    BoostVoice->SetAutoActivate(true);
    BoostVoice->SetStopWhenOwnerDestroyed(true);
    BoostVoice->SetupAttachment(Jetpack->GetRootComponent());
    Jetpack->AddInstanceComponent(BoostVoice);
    BoostVoice->RegisterComponent();
    UE_LOG(LogWingDevelopment,Verbose,TEXT("stock boost Wwise event %s id=%u attached to backpack"),
        *BoostStartEvent->GetPathName(),BoostStartEvent->GetShortID());
}

void UDakotaGliderJetpackVisualComponent::UpdateBoostAudio(float DeltaSeconds)
{
    if(!BoostAudioActive || !IsValid(Jetpack)) return;
    AudioUpdateRemaining-=FMath::Max(DeltaSeconds,0.f);
    if(AudioUpdateRemaining<=0.f)
    {
        // Same stock helper used by the jetpack for active audio parameters.
        CallAudioHook(TEXT("SetActiveAudioRTPCs"));
        AudioUpdateRemaining=.1f;
    }
}

FString UDakotaGliderJetpackVisualComponent::ValidateStockAudioHooks()
{
    auto* Stock=GetDefault<UDakotaGliderJetpackVisualComponent>()->JetpackClass.LoadSynchronous();
    if(!Stock) return TEXT("Missing stock jetpack class");
    for(const TCHAR* Name:{TEXT("OnStartThrusting"),TEXT("OnStopThrusting"),TEXT("SetActiveAudioRTPCs")})
    {
        auto* Function=Stock->FindFunctionByName(Name);
        if(!Function || Function->NumParms!=0) return FString::Printf(TEXT("Stock jetpack hook signature changed: %s"),Name);
    }
    if(!FindFProperty<FFloatProperty>(Stock,TEXT("mCurrentFuel"))) return TEXT("Stock jetpack presentation fuel property changed");
    return TEXT("PASS: stock jetpack start/stop audio hooks, active RTPC helper and presentation fuel property are present");
}
