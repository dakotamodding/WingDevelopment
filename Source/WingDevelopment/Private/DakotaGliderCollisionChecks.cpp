#include "DakotaGliderMovement.h"
#include "DakotaGliderCollisionComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Misc/ScopeExit.h"

FString UDakotaGliderDiagnostics::RunCollisionChecks()
{
#if WITH_EDITOR
    UWorld::InitializationValues Settings;
    Settings.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World=UWorld::CreateWorld(EWorldType::EditorPreview,false,
        MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("DakotaCollisionCheck")),
        GetTransientPackage(),false,ERHIFeatureLevel::Num,&Settings);
    if(!World) return TEXT("Could not create collision test world");
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Character=World->SpawnActor<ACharacter>();
    auto* Capsule=Character->GetCapsuleComponent();
    Capsule->SetCapsuleSize(40.f,96.f);
    Character->SetActorLocation(FVector::ZeroVector);
    auto* Actor=World->SpawnActor<AActor>();
    auto* Obstacle=NewObject<UBoxComponent>(Actor);
    Actor->SetRootComponent(Obstacle);
    Obstacle->SetBoxExtent(FVector(200.f,200.f,10.f));
    Obstacle->SetCollisionProfileName(TEXT("BlockAll"));
    Obstacle->RegisterComponentWithWorld(World);
    Actor->SetActorLocation(FVector(0,0,100.f)); // Underside at 90cm.
    auto* Collision=NewObject<UDakotaGliderCollisionComponent>(Character);
    Character->AddInstanceComponent(Collision);
    Collision->RegisterComponent();
    TArray<FString> Failures;
    auto Check=[&](bool Pass,const TCHAR* Name) { if(!Pass) Failures.Add(Name); };
    auto Blocked=[&]()
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(DakotaGliderCollisionCheck),false,Character);
        return World->OverlapBlockingTestByChannel(Capsule->GetComponentLocation(),Capsule->GetComponentQuat(),
            Capsule->GetCollisionObjectType(),Capsule->GetCollisionShape(),Params,
            FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
    };
    Check(Blocked(),TEXT("standing_capsule_detects_overhead_obstacle"));
    const FVector OriginalLocation=Character->GetActorLocation();
    Collision->BeginFlight(nullptr);
    Check(FMath::IsNearlyEqual(Capsule->GetUnscaledCapsuleHalfHeight(),76.f),TEXT("flight_capsule_top_is_twenty_cm_lower"));
    Check(FMath::IsNearlyEqual(Capsule->GetUnscaledCapsuleRadius(),40.f),TEXT("flight_capsule_keeps_horizontal_clearance"));
    Check(Character->GetActorLocation().Equals(OriginalLocation),TEXT("deployment_does_not_shift_player_or_camera_origin"));
    Check(!Blocked(),TEXT("flight_capsule_clears_overhead_obstacle"));
    Collision->EndFlight(nullptr);
    Check(Collision->Captured && FMath::IsNearlyEqual(Capsule->GetUnscaledCapsuleHalfHeight(),76.f),TEXT("retraction_below_ceiling_defers_expansion"));
    Collision->BeginFlight(nullptr);
    Check(FMath::IsNearlyEqual(Collision->SavedHalfHeight,96.f),TEXT("redeploy_while_pending_preserves_original_height"));
    Collision->EndFlight(nullptr);
    Obstacle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Check(Collision->TryRestore() && FMath::IsNearlyEqual(Capsule->GetUnscaledCapsuleHalfHeight(),96.f),TEXT("normal_height_restores_after_ceiling_clears"));
    Collision->BeginFlight(nullptr);
    Actor->SetActorLocation(FVector(0,0,-87.f)); // Floor top at -77cm.
    Obstacle->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Collision->EndFlight(nullptr);
    Check(!Collision->Captured && FMath::IsNearlyEqual(Capsule->GetUnscaledCapsuleHalfHeight(),96.f),TEXT("ground_contact_restores_normal_height"));
    Check(FMath::IsNearlyEqual(float(Character->GetActorLocation().Z),20.f,.01f) && !Blocked(),TEXT("restoration_preserves_capsule_bottom_without_floor_penetration"));
    Obstacle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Collision->BeginFlight(nullptr);
    Capsule->SetCapsuleHalfHeight(40.f);
    Collision->EndFlight(nullptr);
    Check(!Collision->Captured && FMath::IsNearlyEqual(Capsule->GetUnscaledCapsuleHalfHeight(),40.f),TEXT("native_crouch_or_slide_shape_is_not_overwritten"));
    return Failures.IsEmpty()?TEXT("PASS: 20cm lower capsule top; unchanged radius/root; ceiling clearance; safe deferred restoration and redeploy; ground restoration without penetration; native capsule ownership handoff")
        :FString::Join(Failures,TEXT(", "));
#else
    return TEXT("Collision checks require an editor world");
#endif
}
