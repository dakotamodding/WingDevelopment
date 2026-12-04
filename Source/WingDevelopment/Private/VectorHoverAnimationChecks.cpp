#include "VectorHoverAnimInstance.h"
#include "DakotaGliderPoseAnimInstance.h"

#if WITH_EDITOR
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNode_LinkedInputPose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeExit.h"
#include "SkinnedAssetCompiler.h"
#include "ReferenceSkeleton.h"
#endif

FString UVectorHoverAnimInstance::RunPoseChecks()
{
#if WITH_EDITOR
    // SDK meshes contain only a root. Exercise the tool ancestor mask against
    // an explicit hierarchy instead of treating that placeholder as coverage.
    FReferenceSkeleton MaskSkeleton;
    {
        FReferenceSkeletonModifier Modifier(MaskSkeleton,nullptr);
        auto Add=[&](const TCHAR* Name,int32 Parent)
        {
            Modifier.Add(FMeshBoneInfo(FName(Name),Name,Parent),FTransform::Identity);
        };
        Add(TEXT("root"),INDEX_NONE);
        Add(TEXT("pelvis"),0);
        Add(TEXT("spine_01"),1);
        Add(TEXT("clavicle_r"),2);
        Add(TEXT("hand_r"),3);
        Add(TEXT("tool_socket"),4);
        Add(TEXT("ik_hand_root"),0);
        Add(TEXT("camera"),2);
        Add(TEXT("thigh_l"),1);
        Add(TEXT("calf_l"),8);
        Add(TEXT("foot_l"),9);
        Add(TEXT("thigh_r"),1);
        Add(TEXT("calf_r"),11);
    }
    for(bool HasTool : {false,true})
        for(int32 Bone=0;Bone<MaskSkeleton.GetNum();++Bone)
            if(PreserveInputBone(MaskSkeleton,Bone,HasTool,true)!=(Bone<8))
                return TEXT("FAIL: first-person legs-only mask changed tool parent chain or missed leg ")
                    +MaskSkeleton.GetBoneName(Bone).ToString();
    UWorld::InitializationValues Settings;
    Settings.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false)
        .CreateAISystem(false).ShouldSimulatePhysics(false);
    auto* World=UWorld::CreateWorld(EWorldType::EditorPreview,false,
        MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("VectorHoverPoseCheck")),
        GetTransientPackage(),false,ERHIFeatureLevel::Num,&Settings);
    if(!World) return TEXT("FAIL: could not create animation check world");
    ON_SCOPE_EXIT {World->DestroyWorld(false);};
    World->WorldType=EWorldType::Game;
    const uint64 SavedFrame=GFrameCounter;
    ON_SCOPE_EXIT {GFrameCounter=SavedFrame;};
    TArray<FString> PlaceholderViews;
    for(bool FirstPerson : {true,false})
    {
        const FString Name=FirstPerson?TEXT("1P"):TEXT("3P");
        const FString MeshPath=FirstPerson
            ? TEXT("/Game/FactoryGame/Character/Player/Mesh/SK_Pioneer_1P_01.SK_Pioneer_1P_01")
            : TEXT("/Game/FactoryGame/Character/Player/Mesh/SK_Pioneer_01.SK_Pioneer_01");
        const FString ClassPath=FString::Printf(TEXT("/WingDevelopment/Visuals/Animations/ABP_VectorHover_%s.ABP_VectorHover_%s_C"),*Name,*Name);
        const FString WalkPath=FString::Printf(TEXT("/Game/FactoryGame/Character/Player/Animation/%s/Walk_01.Walk_01"),
            FirstPerson?TEXT("FirstPerson"):TEXT("ThirdPerson"));
        auto* Asset=LoadObject<USkeletalMesh>(nullptr,*MeshPath);
        auto* Walk=LoadObject<UAnimSequence>(nullptr,*WalkPath);
        auto* Class=LoadClass<UVectorHoverAnimInstance>(nullptr,*ClassPath);
        if(!Asset || !Walk || !Class) return TEXT("FAIL: missing stock walk/mesh or hover overlay ")+Name;
        TArray<USkinnedAsset*> CompilingAssets{Asset};
        FSkinnedAssetCompilingManager::Get().FinishCompilation(CompilingAssets);
        auto* Actor=World->SpawnActor<AActor>();
        auto* Mesh=NewObject<USkeletalMeshComponent>(Actor);
        Actor->SetRootComponent(Mesh);
        Mesh->SetSkeletalMeshAsset(Asset);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetAnimInstanceClass(UDakotaGliderPoseAnimInstance::StaticClass());
        Mesh->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        Mesh->RegisterComponentWithWorld(World);
        auto* Main=Cast<UDakotaGliderPoseAnimInstance>(Mesh->GetAnimInstance());
        if(!Main) return TEXT("FAIL: source animation controller did not initialize ")+Name;
        Main->FlightLoop=Walk;
        Main->FlightWeight=1.f;
        const FTransform OriginalTransform=Mesh->GetComponentTransform();
        auto Evaluate=[&]()
        {
            ++GFrameCounter;
            Mesh->TickAnimation(1.f/60.f,false);
            Mesh->RefreshBoneTransforms();
            return Mesh->GetBoneSpaceTransforms();
        };
        const auto Baseline=Evaluate();
        if(Baseline.IsEmpty()) return TEXT("FAIL: source character mesh produced no bones ")+Name;
        Mesh->SetOverridePostProcessAnimBP(Class,false);
        Mesh->InitializeAnimScriptInstance(false);
        Mesh->RecalcRequiredBones(Mesh->GetPredictedLODLevel());
        Mesh->SetDisablePostProcessBlueprint(false);
        auto* Pose=Cast<UVectorHoverAnimInstance>(Mesh->GetPostProcessInstance());
        if(!Pose || !Pose->GetLinkedInputPoseNode()) return TEXT("FAIL: post-process input pose did not initialize ")+Name;
        if(Mesh->GetAnimInstance()!=Main) return TEXT("FAIL: overlay replaced the main animation controller ")+Name;
        Pose->BlendAlpha=0.f;
        Pose->LowerBodyOnly=FirstPerson;
        const auto Passthrough=Evaluate();
        if(Passthrough.Num()!=Baseline.Num()) return TEXT("FAIL: incoming pose bone count changed ")+Name;
        const auto& Skeleton=Asset->GetRefSkeleton();
        const bool Placeholder=Skeleton.GetNum()<=1;
        if(Placeholder) PlaceholderViews.Add(Name);
        auto MatchesInput=[&](const TArray<FTransform>& Transforms,bool OnlyTools)
        {
            const auto& Input=Pose->GetLinkedInputPoseNode()->CachedInputPose;
            if(Input.GetNumBones()==0) return false;
            const auto& BoneMap=Input.GetBoneContainer().GetBoneIndicesArray();
            for(FCompactPoseBoneIndex Index : Input.ForEachBoneIndex())
            {
                const int32 Bone=BoneMap[Index.GetInt()];
                if(OnlyTools && !PreserveInputBone(Skeleton,Bone,true,FirstPerson)) continue;
                if(!Transforms[Bone].Equals(Input[Index],.001f)) return false;
            }
            return true;
        };
        if(!MatchesInput(Passthrough,false))
                return TEXT("FAIL: zero-weight overlay changed incoming animation ")+Name;

        Pose->BlendAlpha=1.f;
        Pose->PreserveToolPose=true;
        Pose->LocalVelocity=FVector::ZeroVector;
        const auto HoverIdle=Evaluate();
        bool BodyChanged=false;
        int32 PreservedBones=0;
        const auto& Input=Pose->GetLinkedInputPoseNode()->CachedInputPose;
        const auto& BoneMap=Input.GetBoneContainer().GetBoneIndicesArray();
        for(FCompactPoseBoneIndex Index : Input.ForEachBoneIndex())
        {
            const int32 Bone=BoneMap[Index.GetInt()];
            if(PreserveInputBone(Skeleton,Bone,true,FirstPerson))
            {
                ++PreservedBones;
                if(!Input[Index].Equals(HoverIdle[Bone],.001f))
                    return TEXT("FAIL: hover changed live tool/head bone ")+Skeleton.GetBoneName(Bone).ToString()+TEXT(" ")+Name;
            }
            else BodyChanged|=!Input[Index].Equals(HoverIdle[Bone],.001f);
        }
        if(!Placeholder && (!BodyChanged || PreservedBones<10))
            return FString::Printf(TEXT("FAIL: hover body/mask did not apply %s; body=%d preserved=%d input=%d map=%d source=%d"),
                *Name,BodyChanged,PreservedBones,Input.GetNumBones(),BoneMap.Num(),Baseline.Num());
        for(const FVector Velocity : {FVector(820,0,0),FVector(-820,0,0),FVector(0,820,0),
            FVector(0,-820,0),FVector(1558,0,0),FVector(0,0,500),FVector(0,0,-500)})
        {
            Pose->LocalVelocity=Velocity;
            const auto Direction=Evaluate();
            bool Changed=false;
            for(int32 Bone=0;Bone<Direction.Num();++Bone)
            {
                if(Direction[Bone].ContainsNaN()) return TEXT("FAIL: invalid directional hover pose ")+Name;
                if(!PreserveInputBone(Skeleton,Bone,true,FirstPerson)) Changed|=!Direction[Bone].Equals(HoverIdle[Bone],.001f);
            }
            if(!MatchesInput(Direction,true)) return TEXT("FAIL: directional hover changed a live tool/head bone ")+Name;
            if(!Placeholder && !Changed) return TEXT("FAIL: directional/vertical hover pose did not change ")+Name;
        }
        Pose->BlendAlpha=0.f;
        const auto Released=Evaluate();
        if(!MatchesInput(Released,false)) return TEXT("FAIL: hover fade did not restore incoming animation ")+Name;
        Mesh->SetOverridePostProcessAnimBP(nullptr,false);
        Mesh->InitializeAnimScriptInstance(false);
        if(Mesh->GetAnimInstance()!=Main || !Mesh->GetComponentTransform().Equals(OriginalTransform))
            return TEXT("FAIL: hover cleanup changed main animation or mesh transform ")+Name;
    }
    return FString::Printf(TEXT("PASS: first-person tool ancestor/leg mask with and without equipped tool; 1P/3P post-process input pose, finite direction/vertical evaluation, zero-weight passthrough and restoration retain main controller/mesh transform; full body/tool checks skipped for SDK root-only meshes [%s]; visual gameplay test required"),
        *FString::Join(PlaceholderViews,TEXT(", ")));
#else
    return TEXT("Hover animation checks run in the editor commandlet");
#endif
}
