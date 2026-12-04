#include "VectorWingComponent.h"
#include "VectorHoverAnimInstance.h"
#include "DakotaGliderEquipment.h"
#include "DakotaGliderMovement.h"
#include "FGCharacterPlayer.h"
#include "FGCharacterMovementComponent.h"
#include "FGPowerConnectionComponent.h"
#include "FGPowerInfoComponent.h"
#include "FGPowerCircuit.h"
#include "FGNoise.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Net/UnrealNetwork.h"
#include "CollisionQueryParams.h"
#include "Components/SkeletalMeshComponent.h"

UVectorWingComponent::UVectorWingComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = false;
}

ADakotaGliderEquipment* UVectorWingComponent::Wings() const
{
    return Cast<ADakotaGliderEquipment>(GetOwner());
}

bool UVectorWingComponent::ReadJumpHeld(APlayerController* Controller, UInputAction* Action)
{
    if (!Controller || !Action) return false;
    if (const auto* Input = Cast<UEnhancedPlayerInput>(Controller->PlayerInput))
        if (Input->GetActionValue(Action).Get<bool>()) return true;
    const auto* LocalPlayer = Controller->GetLocalPlayer();
    const auto* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
    if (Subsystem)
        for (const FKey& Key : Subsystem->QueryKeysMappedToAction(Action))
            if (Controller->IsInputKeyDown(Key)) return true;
    return false;
}

void UVectorWingComponent::SetHovering(bool Hover)
{
    auto* Equipment = Wings();
    Hover = Hover && Equipment && Equipment->VectorWings;
    if (Hovering == Hover) return;
    Hovering = Hover;
    if (Equipment)
    {
        Equipment->OnVectorModeChanged();
        if (Equipment->HasAuthority()) Equipment->ForceNetUpdate();
    }
}

void UVectorWingComponent::OnRep_Hovering()
{
    if (auto* Equipment = Wings()) Equipment->OnVectorModeChanged();
}

bool UVectorWingComponent::HasSupport() const
{
    const auto* Equipment = Wings();
    return Equipment && (GridPower || Equipment->FuelBoostActive || Equipment->HasFlightFuel());
}

void UVectorWingComponent::RequestHover(bool Hover)
{
    auto* Equipment = Wings();
    auto* Character = Equipment ? Equipment->GetInstigatorCharacter() : nullptr;
    if (!Equipment || !Equipment->VectorWings || !Character || !Character->IsLocallyControlled()) return;
    auto* Move = Cast<UFGCharacterMovementComponent>(Character->GetCharacterMovement());
    if (!Move || Character->IsDrivingVehicle() || Character->IsRagdolled() || !Character->IsAliveAndWell()
        || Move->IsInHyperPipe() || Move->MovementMode == MOVE_Swimming) return;
    if (Hover && !HasSupport()) return;
    if (!Equipment->bGliding)
    {
        // Start in hover even while rising. Wing deployment retains its existing
        // falling check unless this is an intentional hover-to-wing transition.
        SetHovering(Hover);
        Equipment->RequestGliding(true);
        if (!Equipment->bGliding) SetHovering(false);
    }
    else
    {
        Equipment->GlideMode->SetHoverRequested(Hover);
        SetHovering(Hover);
    }
    RequireJumpRelease = true;
    JumpHoldTime = 0.f;
    LastCrouchPress = -1.0;
}

bool UVectorWingComponent::HandleInput(float Dt, bool Jump, bool Crouch, bool CanInput,
    const FVector2D& Movement, bool Sprint, float ViewYaw)
{
    auto* Equipment = Wings();
    auto* Character = Equipment ? Equipment->GetInstigatorCharacter() : nullptr;
    if (!Equipment || !Equipment->VectorWings || !Character) return false;
    const double Time = GetWorld()->GetTimeSeconds();
    const bool PressedJump = InputPrimed && Jump && !WasJumpHeld;
    const bool PressedCrouch = InputPrimed && Crouch && !WasCrouchHeld;
    WasJumpHeld = Jump;
    WasCrouchHeld = Crouch;
    InputPrimed = true;
    bool Consumed = false;
    if (!CanInput)
    {
        JumpSequence.Reset();
        JumpHoldTime = 0.f;
        LastCrouchPress = -1.0;
        RequireJumpRelease = Jump;
    }
    else
    {
        if (!Jump) RequireJumpRelease = false;
        if (PressedJump && JumpSequence.Press(Time))
        {
            RequestHover(!Hovering);
            Consumed = true;
        }
        if (!Equipment->bGliding && !Consumed)
        {
            JumpHoldTime = Jump && !RequireJumpRelease ? JumpHoldTime + Dt : 0.f;
            if (JumpHoldTime >= 0.3f)
            {
                RequestHover(true);
                Consumed = true;
            }
        }
        if (Hovering && PressedCrouch)
        {
            if (LastCrouchPress >= 0.0 && Time - LastCrouchPress <= 0.3)
            {
                Equipment->RequestGliding(false);
                LastCrouchPress = -1.0;
                Consumed = true;
            }
            else LastCrouchPress = Time;
        }
        const auto* Move = Character->GetCharacterMovement();
        if (Move && Move->IsMovingOnGround() && !Equipment->bGliding && !PressedJump)
            JumpSequence.Reset();
    }
    if (Equipment->GlideMode)
    {
        const float Vertical = CanInput ? float(Jump && !RequireJumpRelease) - float(Crouch) : 0.f;
        Equipment->GlideMode->SetHoverInput(CanInput ? Movement : FVector2D::ZeroVector,
            Vertical,ViewYaw,CanInput && Sprint);
    }
    return Consumed;
}

void UVectorWingComponent::EnsurePowerConsumer()
{
    auto* Equipment = Wings();
    if (PowerConnection || !Equipment || !Equipment->HasAuthority()) return;
    PowerInfo = NewObject<UFGPowerInfoComponent>(Equipment,NAME_None,RF_Transient);
    PowerInfo->SetIsReplicated(false);
    PowerInfo->RegisterComponent();
    PowerInfo->SetMaximumTargetConsumption(VectorWingFlight::PowerConsumption);
    PowerConnection = NewObject<UFGPowerConnectionComponent>(Equipment,NAME_None,RF_Transient);
    PowerConnection->SetupAttachment(Equipment->GetRootComponent());
    PowerConnection->SetIsHidden(true);
    PowerConnection->SetIsReplicated(false);
    PowerConnection->SetPowerInfo(PowerInfo);
    PowerConnection->RegisterComponent();
}

void UVectorWingComponent::SetPowerSource(UFGPowerConnectionComponent* Source, AFGBuildableRailroadTrack* Track)
{
    if (ConnectedSource == Source && ConnectedTrack == Track) return;
    // Disconnect first so a moving player can never bridge separate grids.
    if (PowerConnection) PowerConnection->ClearHiddenConnections();
    ConnectedSource = Source;
    ConnectedTrack = Track;
    if (PowerConnection && Source) PowerConnection->AddHiddenConnection(Source);
}

void UVectorWingComponent::UpdatePower()
{
    auto* Equipment = Wings();
    auto* Character = Equipment ? Equipment->GetInstigatorCharacter() : nullptr;
    if (!Character) return;
    EnsurePowerConsumer();
    const FVector Origin = Character->GetActorLocation();
    TArray<FOverlapResult> Overlaps;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(VectorWingPower),false,Character);
    GetWorld()->OverlapMultiByObjectType(Overlaps,Origin,FQuat::Identity,
        FCollisionObjectQueryParams::AllObjects,FCollisionShape::MakeSphere(VectorWingFlight::PowerRadius),Query);
    UFGPowerConnectionComponent* Best = nullptr;
    AFGBuildableRailroadTrack* BestTrack = nullptr;
    float BestDistanceSquared = FMath::Square(VectorWingFlight::PowerRadius);
    TSet<AActor*> Visited;
    auto Consider = [&](UFGPowerConnectionComponent* Source, AFGBuildableRailroadTrack* Track, const FVector& Position)
    {
        auto* Circuit = IsValid(Source) ? Source->GetPowerCircuit() : nullptr;
        const float DistanceSquared = FVector::DistSquared(Origin,Position);
        if (!Circuit || !Circuit->HasPower() || Circuit->IsFuseTriggered() || DistanceSquared > BestDistanceSquared) return;
        Best = Source;
        BestTrack = Track;
        BestDistanceSquared = DistanceSquared;
    };
    for (const auto& Hit : Overlaps)
    {
        auto* Actor = Hit.GetActor();
        if (!IsValid(Actor) || Visited.Contains(Actor) || !Actor->IsA<AFGBuildable>()) continue;
        Visited.Add(Actor);
        if (auto* Track = Cast<AFGBuildableRailroadTrack>(Actor))
        {
            const auto Position = Track->FindTrackPositionClosestToWorldLocation(Origin);
            FVector Location,Direction;
            Track->GetWorldLocationAndDirectionAtPosition(Position,Location,Direction);
            Consider(Track->GetThirdRail(),Track,Location);
        }
        else
        {
            TInlineComponentArray<UFGPowerConnectionComponent*> Connections(Actor);
            for (auto* Connection : Connections)
                if (!Connection->IsHidden()) Consider(Connection,nullptr,Connection->GetComponentLocation());
        }
    }
    if (!Best && IsValid(ConnectedSource) && DisconnectedTime < 0.1f)
    {
        DisconnectedTime += 0.1f;
        return;
    }
    DisconnectedTime = 0.f;
    SetPowerSource(Best,BestTrack);
    ConnectionFraction = Best ? FMath::Sqrt(BestDistanceSquared) / VectorWingFlight::PowerRadius : 1.f;
    GridPower = Best && Best->GetPowerCircuit() && Best->GetPowerCircuit()->HasPower()
        && !Best->GetPowerCircuit()->IsFuseTriggered();
}

void UVectorWingComponent::Update(float Dt)
{
    auto* Equipment = Wings();
    auto* Character = Equipment ? Equipment->GetInstigatorCharacter() : nullptr;
    const auto* Move = Character ? Cast<UFGCharacterMovementComponent>(Character->GetCharacterMovement()) : nullptr;
    if (!Equipment || !Equipment->VectorWings) return;
    UpdateAnimations(Dt);
    if (!Character || !Equipment->IsEquipped() || !Character->IsAliveAndWell() || Character->IsRagdolled()
        || Character->IsDrivingVehicle() || (Move && (Move->IsInHyperPipe() || Move->MovementMode == MOVE_Swimming)))
    {
        if (Equipment && Equipment->bGliding) Equipment->RequestGliding(false);
        Stop();
        ReleasePower();
        return;
    }
    if (!Equipment->HasAuthority()) return;
    PowerSearchRemaining -= Dt;
    if (PowerSearchRemaining <= 0.f)
    {
        PowerSearchRemaining = 0.1f;
        UpdatePower();
    }
    if (PowerInfo) PowerInfo->SetTargetConsumption(Hovering && Equipment->bGliding ? VectorWingFlight::PowerConsumption : 0.f);
    if (GridPower && PowerConnection)
    {
        auto* Circuit = PowerConnection->GetPowerCircuit();
        if (!Circuit || !Circuit->HasPower() || Circuit->IsFuseTriggered()) GridPower = false;
    }
    if (Hovering && Equipment->bGliding && HasSupport())
    {
        HadHoverSupport = true;
        NoiseRemaining -= Dt;
        if (NoiseRemaining <= 0.f)
        {
            NoiseRemaining = 0.2f;
            if (!HoverNoise) HoverNoise = LoadClass<UFGNoise>(nullptr,
                TEXT("/Game/FactoryGame/-Shared/Blueprint/NoiseTypes/Equipment/Noise_Hoverpack.Noise_Hoverpack_C"));
            if (HoverNoise) UFGNoise::MakeNoiseOfType(HoverNoise,Character,Character->GetActorLocation());
        }
    }
}

FString UVectorWingComponent::GetStatusText() const
{
    if (GridPower)
        return FString::Printf(TEXT("GRID | signal %.0f%%%s"),(1.f-ConnectionFraction)*100.f,
            ConnectionFraction >= 0.5f ? TEXT(" | range warning") : TEXT(""));
    return HasSupport() ? TEXT("FUEL | outside powered range") : TEXT("NO POWER | hold Jump to slow fall");
}

void UVectorWingComponent::Stop()
{
    SetHovering(false);
    JumpSequence.Reset();
    JumpHoldTime = 0.f;
    LastCrouchPress = -1.0;
    InputPrimed = false;
    RequireJumpRelease = true;
}

void UVectorWingComponent::ReleasePower()
{
    ReleaseAnimation(FirstPersonAnimation);
    ReleaseAnimation(ThirdPersonAnimation);
    HoverPoseWeight=0.f;
    if (PowerInfo) PowerInfo->SetTargetConsumption(0.f);
    if (PowerConnection) PowerConnection->ClearHiddenConnections();
    ConnectedSource = nullptr;
    ConnectedTrack = nullptr;
    GridPower = false;
    ConnectionFraction = 1.f;
}

void UVectorWingComponent::ReleaseAnimation(FVectorHoverAnimationBinding& Binding)
{
    auto* Mesh=Binding.Mesh.Get();
    if(Mesh && Mesh->OverridePostProcessAnimBP==Binding.OwnedClass)
    {
        Mesh->HandleExistingParallelEvaluationTask(true,true);
        Mesh->SetOverridePostProcessAnimBP(Binding.PreviousOverride,false);
        Mesh->InitializeAnimScriptInstance(false);
        Mesh->SetDisablePostProcessBlueprint(Binding.PreviouslyDisabled);
    }
    Binding=FVectorHoverAnimationBinding();
}

void UVectorWingComponent::BindAnimation(FVectorHoverAnimationBinding& Binding,USkeletalMeshComponent* Mesh,
    TSubclassOf<UVectorHoverAnimInstance> Class)
{
    if(!Mesh || !Class) {ReleaseAnimation(Binding);return;}
    if(Binding.ExternalOverride) return;
    if(Binding.Mesh.Get()!=Mesh)
    {
        ReleaseAnimation(Binding);
        Binding.Mesh=Mesh;
        Binding.PreviousOverride=Mesh->OverridePostProcessAnimBP;
        Binding.PreviouslyDisabled=Mesh->GetDisablePostProcessBlueprint();
        Binding.OwnedClass=Class;
        Mesh->HandleExistingParallelEvaluationTask(true,true);
        Mesh->SetOverridePostProcessAnimBP(Class,false);
        Mesh->InitializeAnimScriptInstance(false);
        Mesh->RecalcRequiredBones(Mesh->GetPredictedLODLevel());
        Mesh->SetDisablePostProcessBlueprint(false);
    }
    if(Mesh->OverridePostProcessAnimBP!=Binding.OwnedClass)
    {
        // A later equipment animation pass owns this mesh until hover ends.
        Binding.ExternalOverride=true;
        return;
    }
    if(!Mesh->GetPostProcessInstance())
    {
        Mesh->InitializeAnimScriptInstance(false);
        Mesh->RecalcRequiredBones(Mesh->GetPredictedLODLevel());
    }
}

void UVectorWingComponent::UpdateAnimations(float Dt)
{
    auto* Equipment=Wings();
    auto* Player=Equipment?Equipment->GetInstigatorCharacter():nullptr;
    const bool Active=Player && Equipment->IsEquipped() && Hovering && Player->IsAliveAndWell()
        && !Player->IsDrivingVehicle() && !Player->IsRagdolled();
    HoverPoseWeight=FMath::FInterpConstantTo(HoverPoseWeight,Active?1.f:0.f,FMath::Max(Dt,0.f),4.f);
    if(GetNetMode()==NM_DedicatedServer || !Player || HoverPoseWeight<=0.f)
    {
        ReleaseAnimation(FirstPersonAnimation);
        ReleaseAnimation(ThirdPersonAnimation);
        return;
    }
    BindAnimation(ThirdPersonAnimation,Player->GetMesh3P(),ThirdPersonHoverAnimation);
    if(Player->IsLocallyControlled()) BindAnimation(FirstPersonAnimation,Player->GetMesh1P(),FirstPersonHoverAnimation);
    const FVector Velocity=Player->GetActorQuat().UnrotateVector(Player->GetVelocity());
    const auto* Hand=Player->GetEquipmentInSlot(EEquipmentSlot::ES_ARMS);
    const bool KeepTool=(Hand && Hand->IsEquipped()) || Player->IsBuildGunEquipped();
    for(auto* Binding : {&FirstPersonAnimation,&ThirdPersonAnimation})
        if(Binding->Mesh && Binding->Mesh->OverridePostProcessAnimBP==Binding->OwnedClass)
            if(auto* Pose=Cast<UVectorHoverAnimInstance>(Binding->Mesh->GetPostProcessInstance()))
            {
                Pose->BlendAlpha=HoverPoseWeight;
                Pose->LocalVelocity=Velocity;
                Pose->PreserveToolPose=KeepTool;
                Pose->LowerBodyOnly=Binding==&FirstPersonAnimation;
            }
}

void UVectorWingComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ReleasePower();
    Super::EndPlay(Reason);
}

void UVectorWingComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(UVectorWingComponent,Hovering,COND_SimulatedOnly);
    DOREPLIFETIME(UVectorWingComponent,GridPower);
    DOREPLIFETIME(UVectorWingComponent,HadHoverSupport);
    DOREPLIFETIME(UVectorWingComponent,ConnectionFraction);
}
