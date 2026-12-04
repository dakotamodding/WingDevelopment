#include "DakotaGliderMovement.h"
#include "DakotaGliderEquipment.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "DakotaGliderWingAnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

FString UDakotaGliderDiagnostics::RunRuntimeWingChecks(UWorld* World)
{
#if !UE_BUILD_SHIPPING
    UWorld* OwnedWorld=nullptr;
    if(!World)
    {
        UWorld::InitializationValues Settings;
        Settings.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
        World=OwnedWorld=UWorld::CreateWorld(EWorldType::GamePreview,false,
            MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("DakotaCookedWingCheck")),
            GetTransientPackage(),false,ERHIFeatureLevel::Num,&Settings);
    }
    ON_SCOPE_EXIT { if(OwnedWorld) OwnedWorld->DestroyWorld(false); };
    auto* Class=LoadClass<ADakotaGliderEquipment>(nullptr,TEXT("/WingDevelopment/Equipment/Equip_DakotaGlider.Equip_DakotaGlider_C"));
    auto* Wings=Class && World ? World->SpawnActor<ADakotaGliderEquipment>(Class) : nullptr;
    if(!Wings) return TEXT("ERROR: no runtime wing equipment");
    auto* Mesh=Wings->ExpandableWings.Get();
    Mesh->SetSkeletalMeshAsset(Wings->ExpandableWingMesh);
    Mesh->SetAnimInstanceClass(UDakotaGliderWingAnimInstance::StaticClass());
    Mesh->SetComponentTickEnabled(true);
    const uint64 SavedFrame=GFrameCounter;
    ON_SCOPE_EXIT { GFrameCounter=SavedFrame; };
    FString Result=FString::Printf(TEXT("World=%s BegunPlay=%d Mesh=%s Animation=%s Length=%.6f\n"),
        *World->GetName(),Wings->HasActorBegunPlay(),*GetNameSafe(Mesh->GetSkeletalMeshAsset()),
        *GetNameSafe(Wings->WingDeployment),Wings->WingDeployment?Wings->WingDeployment->GetPlayLength():-1.f);
    for(float Open : {0.f,0.25f,0.5f,0.75f,1.f,0.f})
    {
        ++GFrameCounter;
        Wings->SetWingOpenAmount(Open);
        Mesh->TickComponent(1.f/60.f,LEVELTICK_All,nullptr);
        auto* Pose=Cast<UDakotaGliderWingAnimInstance>(Mesh->GetAnimInstance());
        Result+=FString::Printf(TEXT("RequestedOpen=%.2f Controller=%s PoseOpen=%.4f\n"),Open,
            *GetNameSafe(Mesh->GetAnimInstance()),Pose?Pose->OpenAmount:-1.f);
        FBox Bounds(ForceInit);
        const auto& Transforms=Mesh->GetComponentSpaceTransforms();
        for(int32 Index=0;Index<Transforms.Num();++Index)
        {
            const FVector Point=Transforms[Index].GetLocation();
            Bounds+=Point;
            const FString Name=Mesh->GetBoneName(Index).ToString();
            if(Name.StartsWith(TEXT("wing_")))
                Result+=FString::Printf(TEXT("  %s %.4f %.4f %.4f\n"),*Name,Point.X,Point.Y,Point.Z);
        }
        Result+=FString::Printf(TEXT("BoneBoundsSpan=%.4f X=[%.4f,%.4f] Y=[%.4f,%.4f]\n"),
            Bounds.GetSize().Y,Bounds.Min.X,Bounds.Max.X,Bounds.Min.Y,Bounds.Max.Y);
    }
    Wings->Destroy();
    return Result;
#else
    return TEXT("Development checks are disabled in Shipping builds");
#endif
}
