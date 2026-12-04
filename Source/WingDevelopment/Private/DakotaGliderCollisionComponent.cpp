#include "DakotaGliderCollisionComponent.h"
#include "DakotaGliderEquipment.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

UDakotaGliderCollisionComponent::UDakotaGliderCollisionComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UDakotaGliderCollisionComponent::BeginFlight(ADakotaGliderEquipment* Equipment)
{
    auto* Character=Cast<ACharacter>(GetOwner());
    auto* Capsule=Character?Character->GetCapsuleComponent():nullptr;
    if(!Capsule) return;
    if(Captured && !OwnsCapsuleSize()) Release();
    if(!Captured)
    {
        SavedHalfHeight=Capsule->GetUnscaledCapsuleHalfHeight();
        SavedRadius=Capsule->GetUnscaledCapsuleRadius();
        // Keep the root, mesh, camera and horizontal clearance fixed. Taking
        // 20cm off each end removes the invisible overhead portion of the
        // standing capsule without making a sphere or disabling collision.
        FlightHalfHeight=FMath::Max(SavedRadius,SavedHalfHeight-20.f);
        Captured=true;
        Capsule->SetCapsuleHalfHeight(FlightHalfHeight,true);
    }
    SourceEquipment=Equipment;
    SetComponentTickEnabled(true);
}

bool UDakotaGliderCollisionComponent::OwnsCapsuleSize() const
{
    const auto* Character=Cast<ACharacter>(GetOwner());
    const auto* Capsule=Character?Character->GetCapsuleComponent():nullptr;
    return Capsule && FMath::IsNearlyEqual(Capsule->GetUnscaledCapsuleHalfHeight(),FlightHalfHeight,.01f)
        && FMath::IsNearlyEqual(Capsule->GetUnscaledCapsuleRadius(),SavedRadius,.01f);
}

void UDakotaGliderCollisionComponent::Release()
{
    Captured=false;
    SourceEquipment.Reset();
    SetComponentTickEnabled(false);
}

bool UDakotaGliderCollisionComponent::TryRestore()
{
    if(!Captured) return true;
    if(!OwnsCapsuleSize())
    {
        // Native crouch/slide/vehicle handling has taken ownership. Do not
        // overwrite its new shape with a stale pre-flight height.
        Release();
        return true;
    }
    auto* Character=Cast<ACharacter>(GetOwner());
    auto* Capsule=Character->GetCapsuleComponent();
    const float Scale=Capsule->GetShapeScale();
    const FCollisionShape Standing=FCollisionShape::MakeCapsule(SavedRadius*Scale,SavedHalfHeight*Scale);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(DakotaGliderRestoreCapsule),false,Character);
    const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
    auto Fits=[&](const FVector& Center)
    {
        return !GetWorld()->OverlapBlockingTestByChannel(Center,Capsule->GetComponentQuat(),
            Capsule->GetCollisionObjectType(),Standing,Params,Response);
    };
    if(!Fits(Capsule->GetComponentLocation()))
    {
        // Ground contact may occupy the restored capsule's lower end. Try
        // keeping its current bottom fixed; never expand through a ceiling.
        const FVector Shift=Capsule->GetUpVector()*(SavedHalfHeight-FlightHalfHeight)*Scale;
        if(!Fits(Capsule->GetComponentLocation()+Shift)) return false;
        FHitResult Hit;
        Capsule->MoveComponent(Shift,Capsule->GetComponentQuat(),true,&Hit);
        if(!Fits(Capsule->GetComponentLocation())) return false;
    }
    Capsule->SetCapsuleSize(SavedRadius,SavedHalfHeight,true);
    Release();
    return true;
}

void UDakotaGliderCollisionComponent::EndFlight(ADakotaGliderEquipment* Equipment)
{
    if(SourceEquipment.Get()!=Equipment) return;
    SourceEquipment.Reset();
    TryRestore();
}

void UDakotaGliderCollisionComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime,TickType,TickFunction);
    const auto* Equipment=SourceEquipment.Get();
    if(!Equipment || !Equipment->IsGliding()) TryRestore();
}
