#include "DakotaGliderMovement.h"
#include "DakotaGliderEquipment.h"
#include "DakotaGliderVisualComponent.h"
#include "DakotaGliderWingLayout.h"
#include "FGCharacterPlayer.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

FString UDakotaGliderDiagnostics::RunMountRestorationChecks()
{
#if WITH_EDITOR
    auto* Asset=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/FactoryGame/Character/Player/Mesh/SK_Pioneer_01.SK_Pioneer_01"));
    auto* Loop=LoadObject<UAnimSequence>(nullptr,TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/HypertubeIdle_02.HypertubeIdle_02"));
    if(!Asset || !Loop) return TEXT("FAIL: missing stock character/flight pose");
    UWorld::InitializationValues Settings;
    Settings.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    auto* World=UWorld::CreateWorld(EWorldType::EditorPreview,false,
        MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("WingMountRestorationCheck")),
        GetTransientPackage(),false,ERHIFeatureLevel::Num,&Settings);
    if(!World) return TEXT("FAIL: could not create mount check world");
    ON_SCOPE_EXIT {World->DestroyWorld(false);};
    auto* Character=World->SpawnActor<AFGCharacterPlayer>();
    auto* Equipment=World->SpawnActor<ADakotaGliderEquipment>();
    if(!Character || !Equipment) return TEXT("FAIL: could not create mount fixtures");
    auto* Mesh=NewObject<USkeletalMeshComponent>(Character);
    Mesh->SetupAttachment(Character->GetRootComponent());
    Mesh->SetSkeletalMeshAsset(Asset);
    Mesh->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Mesh->RegisterComponentWithWorld(World);
    auto* Visual=Equipment->FlightVisuals.Get();
    FName BackSocket(TEXT("spine_03"));
    if(!Mesh->DoesSocketExist(BackSocket)) BackSocket=TEXT("spine_01");
    if(!Mesh->DoesSocketExist(BackSocket)) BackSocket=NAME_None;
    const FQuat Stowed=UDakotaGliderVisualComponent::MakeStowedMountRotation(Asset,BackSocket);
    int32 Cases=0;
    for(float Phase:{0.f,0.25f,0.7f})
        for(float Blend:{0.f,0.15f,0.65f,1.f})
            for(bool Immediate:{false,true})
            {
                Mesh->SetRelativeRotation(FRotator(0.f,-90.f,0.f));
                Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
                Mesh->SetAnimation(Loop);
                Mesh->SetPosition(Phase*Loop->GetPlayLength(),false);
                Mesh->TickAnimation(0.f,false);
                Mesh->RefreshBoneTransforms();
                if(!Visual->CapturePresentation(Equipment,Character,Mesh)) return TEXT("FAIL: could not capture mount presentation");
                Visual->FlightBlend=Blend;
                Visual->ConfigurePose(Equipment,Mesh);
                Mesh->TickAnimation(0.1f,false);
                Mesh->RefreshBoneTransforms();
                auto Point=[Mesh](FName Bone){return Mesh->GetSocketTransform(Bone,RTS_Component).GetLocation();};
                const FQuat Body=Visual->MakeBodyFrame(Point(TEXT("neck_01"))-Point(TEXT("spine_01")),
                    Point(TEXT("upperarm_r"))-Point(TEXT("upperarm_l")));
                const FQuat Socket=Mesh->GetSocketTransform(BackSocket,RTS_Component).GetRotation();
                const FQuat PreviousMount=(Socket.Inverse()*Body).GetNormalized();
                Visual->UpdateWingMount(Equipment,Mesh,Body,1.f);
                if(Equipment->WingMount->GetRelativeRotation().Quaternion().AngularDistance(PreviousMount)>0.00001)
                    return TEXT("FAIL: fully deployed mount alignment changed");
                Mesh->SetWorldRotation(FRotator(-60.f+Phase*90.f,Phase*360.f,-70.f+Blend*140.f));
                Visual->UpdateWingMount(Equipment,Mesh,Body,Blend);
                if(Immediate) Visual->FinishPresentation(true);
                else
                {
                    Visual->FinishPresentation(false);
                    Visual->FlightBlend=0.f;
                    Visual->RestorePresentation();
                }
                if(Equipment->WingMount->GetRelativeRotation().Quaternion().AngularDistance(Stowed)>0.00001)
                    return TEXT("FAIL: exit cleanup left the flight mount rotation behind");
                // SDK character meshes can be single-bone placeholders. Inject
                // a stale torso frame as well, to exercise the reset-frame race.
                const FQuat StaleBody=(Body*FRotator(23.f+Phase*40.f,17.f+Blend*90.f,31.f).Quaternion()).GetNormalized();
                Visual->UpdateWingMount(Equipment,Mesh,StaleBody,0.f);
                if(Equipment->WingMount->GetAttachParent()!=Mesh
                    || Equipment->WingMount->GetAttachSocketName()!=BackSocket
                    || Equipment->WingMount->GetRelativeRotation().Quaternion().AngularDistance(Stowed)>0.00001)
                    return FString::Printf(TEXT("FAIL: failed to restore spine-relative wing mount; phase %.2f blend %.2f immediate %d parent %d socket %s expected %s actual %s difference %.5f degrees"),
                        Phase,Blend,Immediate,Equipment->WingMount->GetAttachParent()==Mesh,*Equipment->WingMount->GetAttachSocketName().ToString(),
                        *Stowed.Rotator().ToString(),*Equipment->WingMount->GetRelativeRotation().ToString(),
                        FMath::RadiansToDegrees(Equipment->WingMount->GetRelativeRotation().Quaternion().AngularDistance(Stowed)));
                if(!Equipment->WingMount->GetRelativeLocation().Equals(Stowed.RotateVector(FVector(0,0,DakotaGliderWingLayout::BackOffset)),0.001f))
                    return TEXT("FAIL: folded wing back clearance did not restore");
                if(Visual->PresentationCaptured || Visual->FlightBlend!=0.f)
                    return TEXT("FAIL: exit retained flight presentation state");
                ++Cases;
            }
    auto* FirstPersonMesh=NewObject<USkeletalMeshComponent>(Character);
    FirstPersonMesh->SetupAttachment(Character->GetRootComponent());
    FirstPersonMesh->SetSkeletalMeshAsset(Asset);
    FirstPersonMesh->RegisterComponentWithWorld(World);
    auto* EquippedCharacter=FindFProperty<FObjectPropertyBase>(Equipment->GetClass(),TEXT("mPlayerCharacter"));
    if(!EquippedCharacter) return TEXT("FAIL: missing native equipped character property");
    EquippedCharacter->SetObjectPropertyValue_InContainer(Equipment,Character);
    ON_SCOPE_EXIT {EquippedCharacter->SetObjectPropertyValue_InContainer(Equipment,nullptr);};
    for(int32 Cycle=0;Cycle<3;++Cycle)
    {
        if(Visual->SelectMountMesh(Mesh,FirstPersonMesh,true)!=Mesh
            || Visual->SelectMountMesh(Mesh,FirstPersonMesh,false)!=FirstPersonMesh
            || Visual->SelectMountMesh(Mesh,Mesh,false)!=Mesh
            || Visual->SelectMountMesh(Mesh,nullptr,false)!=Mesh)
            return TEXT("FAIL: folded wings did not select the active camera body mesh");
        Mesh->SetVisibility(false,true);
        auto* Active=Visual->SelectMountMesh(Mesh,FirstPersonMesh,false);
        Visual->UpdateWingMount(Equipment,Active,FQuat::Identity,0.f);
        if(Equipment->WingMount->GetAttachParent()!=FirstPersonMesh || !Equipment->WingMount->IsVisible())
            return TEXT("FAIL: first-person wing attachment/visibility did not follow the active mesh");
        const FTransform Before=Equipment->WingMount->GetComponentTransform();
        Mesh->SetRelativeRotation(FRotator(0.f,37.f+Cycle*70.f,0.f));
        if(!Equipment->WingMount->GetComponentTransform().Equals(Before,0.001f))
            return TEXT("FAIL: hidden third-person mesh still moves the first-person backpack");
        FirstPersonMesh->SetVisibility(false,true);
        Visual->UpdateWingMount(Equipment,Visual->SelectMountMesh(Mesh,Mesh,false),FQuat::Identity,0.f);
        if(Equipment->WingMount->GetAttachParent()!=Mesh || !Equipment->WingMount->IsVisible())
            return TEXT("FAIL: third-person wing attachment/visibility did not restore");
    }
    FString BoneNames;
    for(int32 Index=0;Index<FMath::Min(Asset->GetRefSkeleton().GetNum(),32);++Index)
        BoneNames+=Asset->GetRefSkeleton().GetBoneName(Index).ToString()+TEXT(" ");
    return FString::Printf(TEXT("PASS: %d exit cases restore the folded mount; three 1P/3P attachment cycles follow the active body and restore visibility; hidden 3P mesh rotation cannot move the 1P backpack; flight keeps the 3P body; SDK back socket %s; bones %s"),Cases,*BackSocket.ToString(),*BoneNames);
#else
    return TEXT("Wing mount checks run in the editor commandlet");
#endif
}
