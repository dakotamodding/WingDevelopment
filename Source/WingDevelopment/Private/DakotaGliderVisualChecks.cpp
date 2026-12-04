#include "DakotaGliderMovement.h"
#include "DakotaGliderPoseAnimInstance.h"
#include "DakotaGliderEquipment.h"
#include "DakotaGliderVisualComponent.h"
#include "DakotaGliderJetpackVisualComponent.h"
#include "DakotaGliderWingLayout.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "DakotaGliderWingAnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGPassengerSeat.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

FString UDakotaGliderDiagnostics::RunVehicleCameraChecks()
{
#if WITH_EDITOR
    UWorld::InitializationValues Settings;
    Settings.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    auto* World=UWorld::CreateWorld(EWorldType::EditorPreview,false,
        MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("WingVehiclePresentationCheck")),
        GetTransientPackage(),false,ERHIFeatureLevel::Num,&Settings);
    if(!World) return TEXT("FAIL: could not create presentation check world");
    ON_SCOPE_EXIT {World->DestroyWorld(false);};
    auto* Wings=World->SpawnActor<ADakotaGliderEquipment>();
    if(!Wings) return TEXT("FAIL: could not create wing equipment");
    auto* Character=World->SpawnActor<AFGCharacterPlayer>();
    auto* Seat=World->SpawnActor<AFGPassengerSeat>();
    auto* EquippedCharacter=FindFProperty<FObjectPropertyBase>(Wings->GetClass(),TEXT("mPlayerCharacter"));
    auto* DrivenVehicle=FindFProperty<FObjectPropertyBase>(AFGCharacterPlayer::StaticClass(),TEXT("mDrivenVehicle"));
    if(!Character || !Seat || !EquippedCharacter || !DrivenVehicle)
        return TEXT("FAIL: could not create seated presentation check");
    EquippedCharacter->SetObjectPropertyValue_InContainer(Wings,Character);
    ON_SCOPE_EXIT {EquippedCharacter->SetObjectPropertyValue_InContainer(Wings,nullptr);};
    Wings->UpdateVisuals(Character);
    if(!Wings->ExpandableWings->IsVisible()) return TEXT("FAIL: equipped wings started hidden on foot");
    DrivenVehicle->SetObjectPropertyValue_InContainer(Character,Seat);
    Wings->UpdateVisuals(Character);
    if(Wings->ExpandableWings->IsVisible()) return TEXT("FAIL: equipped wings stayed visible in a passenger seat");
    Wings->DisableEquipment();
    Wings->UpdateVisuals(Character);
    if(Wings->ExpandableWings->IsVisible()) return TEXT("FAIL: a presentation refresh revealed wings while seated");
    DrivenVehicle->SetObjectPropertyValue_InContainer(Character,nullptr);
    Wings->UpdateVisuals(Character);
    if(!Wings->ExpandableWings->IsVisible() || !Wings->FlightVisuals->IsComponentTickEnabled()
        || !Wings->ExpandableWings->IsComponentTickEnabled())
        return TEXT("FAIL: exiting the seat did not restore on-foot appearance and ticks");
    EquippedCharacter->SetObjectPropertyValue_InContainer(Wings,nullptr);
    for(bool Powered:{false,true})
        for(int32 Cycle=0;Cycle<3;++Cycle)
        {
            Wings->PoweredWings=Powered;
            Wings->DisableEquipment();
            if(Wings->FlightVisuals->IsComponentTickEnabled() || Wings->ExpandableWings->IsComponentTickEnabled()
                || Wings->JetpackVisuals->IsComponentTickEnabled())
                return TEXT("FAIL: vehicle disable did not suspend presentation ticks");
            // Exercise the deployment recovery without a second Equip call.
            Wings->ResumeFlightPresentation();
            if(!Wings->FlightVisuals->IsComponentTickEnabled() || !Wings->ExpandableWings->IsComponentTickEnabled()
                || Wings->JetpackVisuals->IsComponentTickEnabled()!=Powered)
                return TEXT("FAIL: redeployment did not restore presentation ticks");
            Wings->ResumeFlightPresentation();
        }
    return TEXT("PASS: wing visuals hide while seated and return on exit; repeated equipment disable and redeploy restore body/camera presentation, wing animation and powered-only jetpack ticks without Equip");
#else
    return TEXT("Vehicle presentation checks run in the editor commandlet");
#endif
}

FString UDakotaGliderDiagnostics::RunVisualChecks()
{
#if WITH_EDITOR
    auto* MeshAsset=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/FactoryGame/Character/Player/Mesh/SK_Pioneer_01.SK_Pioneer_01"));
    auto* Loop=LoadObject<UAnimSequence>(nullptr,TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/HypertubeIdle_02.HypertubeIdle_02"));
    if(!MeshAsset || !Loop) return TEXT("Missing character mesh or hypertube loop");
    UWorld::InitializationValues Settings;
    Settings.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World=UWorld::CreateWorld(EWorldType::EditorPreview,false,
        MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("DakotaVisualCheck")),
        GetTransientPackage(),false,ERHIFeatureLevel::Num,&Settings);
    if(!World) return TEXT("Could not create transient visual test world");
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Actor=World->SpawnActor<AActor>();
    auto* Mesh=NewObject<USkeletalMeshComponent>(Actor);
    Actor->SetRootComponent(Mesh);
    Mesh->SetSkeletalMeshAsset(MeshAsset);
    Mesh->SetAnimInstanceClass(UAnimInstance::StaticClass());
    Mesh->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Mesh->RegisterComponentWithWorld(World);
    FPoseSnapshot Snapshot;
    Mesh->SnapshotPose(Snapshot);
    if(!Snapshot.bIsValid) return TEXT("Could not capture entry pose");
    const FTransform OriginalTransform=Mesh->GetComponentTransform();
    Mesh->SetAnimInstanceClass(UDakotaGliderPoseAnimInstance::StaticClass());
    auto* Pose=Cast<UDakotaGliderPoseAnimInstance>(Mesh->GetAnimInstance());
    if(!Pose) return TEXT("Scoped pose instance did not initialize");
    Pose->FlightLoop=Loop;
    Pose->EntryPose=Snapshot;
    for(float Weight : {0.f,0.5f,1.f,0.5f,0.f})
    {
        Pose->FlightWeight=Weight;
        Mesh->TickAnimation(1.f/60.f,false);
        Mesh->RefreshBoneTransforms();
        if(Mesh->GetComponentSpaceTransforms().IsEmpty()) return TEXT("Pose did not evaluate any bones");
        for(const FTransform& Bone : Mesh->GetComponentSpaceTransforms())
            if(Bone.ContainsNaN()) return TEXT("Pose evaluation produced an invalid bone transform");
    }
    if(!Mesh->GetComponentTransform().Equals(OriginalTransform)) return TEXT("Pose sampling moved the component");
    Mesh->SetAnimInstanceClass(UAnimInstance::StaticClass());
    if(!Mesh->GetAnimInstance() || Mesh->GetAnimInstance()->GetClass()!=UAnimInstance::StaticClass())
        return TEXT("Normal animation controller did not restore");
    auto* EquipmentClass=LoadClass<ADakotaGliderEquipment>(nullptr,TEXT("/WingDevelopment/Equipment/Equip_DakotaGlider.Equip_DakotaGlider_C"));
    auto* Wings=EquipmentClass ? World->SpawnActor<ADakotaGliderEquipment>(EquipmentClass) : nullptr;
    if(!Wings || !Wings->ExpandableWingMesh || !Wings->WingDeployment) return TEXT("Missing expandable wing assets");
    if(!Wings->WingDeployment->IsBoneCompressedDataValid()) return TEXT("Wing deployment has no valid compressed animation data");
    for(double Time : {0.,0.25,0.5,0.75,1.})
        for(int32 Index=0;Index<Wings->WingDeployment->GetSkeleton()->GetReferenceSkeleton().GetNum();++Index)
        {
            FTransform Raw,Compressed;
            Wings->WingDeployment->GetBoneTransform(Raw,FSkeletonPoseBoneIndex(Index),FAnimExtractContext(Time),true);
            FAnimExtractContext Context(Time);
            Context.bEnforceCompressedDataSampling=true;
            Wings->WingDeployment->GetBoneTransform(Compressed,FSkeletonPoseBoneIndex(Index),Context,false);
            if(!Raw.Equals(Compressed,0.01f)) return FString::Printf(TEXT("Compressed wing pose differs from raw at %.2fs bone %d"),Time,Index);
        }
    // Exercise actual game-world evaluation across separate frame counters, not
    // only repeated samples in one editor frame.
    World->WorldType=EWorldType::Game;
    const uint64 SavedFrameCounter=GFrameCounter;
    ON_SCOPE_EXIT { GFrameCounter=SavedFrameCounter; };
    auto* Assembly=Wings->ExpandableWings.Get();
    Assembly->SetSkeletalMeshAsset(Wings->ExpandableWingMesh);
    Assembly->SetAnimInstanceClass(UDakotaGliderWingAnimInstance::StaticClass());
    Assembly->SetComponentTickEnabled(true);
    if(!Cast<UDakotaGliderWingAnimInstance>(Assembly->GetAnimInstance())) return TEXT("Wing pose controller did not initialize");
    const auto* RenderData=Wings->ExpandableWingMesh->GetResourceForRendering();
    if(!RenderData || RenderData->LODRenderData.IsEmpty()) return TEXT("Skeletal wings have no mesh data");
    const auto& LOD=RenderData->LODRenderData[0];
    const int32 Bones=Wings->ExpandableWingMesh->GetRefSkeleton().GetNum();
    if(Bones<49 || Bones>50) return FString::Printf(TEXT("Expected 49 wing bones (optional FBX scene root); got %d"),Bones);
    if(!FMath::IsNearlyEqual(Wings->WingDeployment->GetPlayLength(),1.f,0.001f)) return TEXT("Deployment pose strip must be one second");
    if(Wings->WingDeployment->GetSkeleton()!=Wings->ExpandableWingMesh->GetSkeleton()) return TEXT("Wing skeleton/animation mismatch");
    auto Sample=[&](float Open)
    {
        ++GFrameCounter;
        Wings->SetWingOpenAmount(Open);
        Assembly->TickComponent(1.f/60.f,LEVELTICK_All,nullptr);
        TArray<FMatrix44f> RefToLocal;
        Assembly->GetCurrentRefToLocalMatrices(RefToLocal,0);
        TArray<FVector3f> Positions;
        USkinnedMeshComponent::ComputeSkinnedPositions(Assembly,Positions,RefToLocal,LOD,*LOD.GetSkinWeightVertexBuffer());
        FBox Bounds(ForceInit);
        for(const FVector3f& Position : Positions) Bounds+=FVector(Position);
        return Bounds;
    };
    FBox Closed(ForceInit),Opened(ForceInit),Previous(ForceInit);
    for(int32 Step=0;Step<=60;++Step)
    {
        const FBox Bounds=Sample(float(Step)/60.f);
        if(Step>0 && Bounds.Equals(Previous,0.001f)) return FString::Printf(TEXT("Normal animation tick did not advance wing geometry at step %d"),Step);
        Previous=Bounds;
        if(!Bounds.IsValid || Bounds.Min.ContainsNaN() || Bounds.Max.ContainsNaN()) return TEXT("Invalid animated wing vertices");
        if(Bounds.Min.Z+DakotaGliderWingLayout::BackOffset<12.f) return FString::Printf(TEXT("Wing assembly enters body clearance at step %d; min Z %.2f"),Step,Bounds.Min.Z);
        if(!FMath::IsNearlyEqual(Bounds.Min.Y,-Bounds.Max.Y,0.5)) return FString::Printf(TEXT("Left/right wings are not symmetric at step %d: Y [%.3f,%.3f], X [%.3f,%.3f], Z [%.3f,%.3f]"),Step,Bounds.Min.Y,Bounds.Max.Y,Bounds.Min.X,Bounds.Max.X,Bounds.Min.Z,Bounds.Max.Z);
        if(Step==0) Closed=Bounds;
        if(Step==60) Opened=Bounds;
    }
    if(!FMath::IsNearlyEqual(Closed.GetSize().Y,56.f,0.5f)
        || !FMath::IsNearlyEqual(Opened.GetSize().Y,368.25f,1.f))
        return FString::Printf(TEXT("Wing scale/axes incorrect: folded span %.2f open %.2f; X [%.2f,%.2f]"),Closed.GetSize().Y,Opened.GetSize().Y,Opened.Min.X,Opened.Max.X);
    if(Opened.Max.X>25.f || Opened.Min.X>-60.f) return TEXT("Wing forward axis reversed or rotated; blades must trail toward -X");
    // Reversal and redeployment sample the same pose strip; no independent clock.
    for(float Open : {0.75f,0.3f,0.6f,0.f,1.f,0.f})
    {
        const FBox Bounds=Sample(Open);
        if(Open==0.f && !Bounds.Equals(Closed,0.05f)) return TEXT("Stowed pose did not restore after interruption");
        if(Open==1.f && !Bounds.Equals(Opened,0.05f)) return TEXT("Deployed pose did not restore after interruption");
    }
    if(!Assembly->IsComponentTickEnabled()) return TEXT("Wing mesh must use its normal animation tick");
    for(float Open : {0.f,1.f})
    {
        Sample(Open);
        Assembly->InitAnim(true);
        if(!Sample(Open).Equals(Open==0.f?Closed:Opened,0.05f))
            return FString::Printf(TEXT("Wing pose lost after animation reinitialization at open amount %.1f"),Open);
        Assembly->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        Assembly->SetAnimation(Wings->WingDeployment);
        Assembly->SetPosition((1.f-Open)*Wings->WingDeployment->GetPlayLength(),false);
        Assembly->TickAnimation(0.f,false);
        Assembly->RefreshBoneTransforms();
        if(!Sample(Open).Equals(Open==0.f?Closed:Opened,0.05f))
            return TEXT("Cached deployment ignores the actual animation position after reset");
    }
    return FString::Printf(TEXT("PASS: character pose initializes/blends/restores without component motion; skeletal wing %d bones/%d vertices; %.2fcm folded and %.2fcm open; 61 skinned-vertex poses preserve clearance/symmetry; reverse/redeploy restores endpoints; normal component ticks evaluate 61 distinct deployment samples; instance/foreign-controller resets recover; compressed poses match source"),Bones,LOD.GetNumVertices(),Closed.GetSize().Y,Opened.GetSize().Y);

#else
    return TEXT("Visual lifecycle checks run in the editor commandlet");
#endif
}
