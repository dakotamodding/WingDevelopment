#include "DakotaGliderMovement.h"

#if WITH_EDITOR
#include "DakotaGliderEquipment.h"
#include "DakotaGliderWingAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "SkinnedAssetCompiler.h"
#include "Misc/ScopeExit.h"
#endif

FString UDakotaGliderDiagnostics::InspectVectorWingModel()
{
#if WITH_EDITOR
    auto* Class=LoadClass<ADakotaGliderEquipment>(nullptr,TEXT("/WingDevelopment/Equipment/Equip_VectorWings.Equip_VectorWings_C"));
    const auto* Defaults=Class?GetDefault<ADakotaGliderEquipment>(Class):nullptr;
    auto* Asset=Defaults?Defaults->ExpandableWingMesh.Get():nullptr;
    auto* Animation=Defaults?Defaults->WingDeployment.Get():nullptr;
    auto* Legacy=LoadObject<USkeletalMesh>(nullptr,TEXT("/WingDevelopment/Visuals/Mechanical/SK_MechanicalFlightWings.SK_MechanicalFlightWings"));
    auto* Pickup=LoadObject<UStaticMesh>(nullptr,TEXT("/WingDevelopment/Visuals/Vector/SM_VectorWings_Pickup.SM_VectorWings_Pickup"));
    if(!Asset || !Animation || !Legacy || !Pickup) return TEXT("FAIL: missing Vector mesh, animation or pickup");
    TArray<USkinnedAsset*> Pending{Asset,Legacy};
    FSkinnedAssetCompilingManager::Get().FinishCompilation(Pending);
    if(Asset->GetSkeleton()!=Legacy->GetSkeleton() || Animation->GetSkeleton()!=Asset->GetSkeleton())
        return TEXT("FAIL: Vector mesh does not use the shared skeleton/animation");
    const auto& Ref=Asset->GetRefSkeleton();
    const auto& Old=Legacy->GetRefSkeleton();
    if(Ref.GetNum()!=Old.GetNum()) return TEXT("FAIL: imported Vector bone count differs from legacy");
    for(int32 Bone=0;Bone<Ref.GetNum();++Bone)
        if(Ref.GetBoneName(Bone)!=Old.GetBoneName(Bone) || Ref.GetParentIndex(Bone)!=Old.GetParentIndex(Bone)
            || !Ref.GetRefBonePose()[Bone].Equals(Old.GetRefBonePose()[Bone],0.01f))
            return TEXT("FAIL: imported reference bone differs from legacy: ")+Ref.GetBoneName(Bone).ToString();
    const auto* Render=Asset->GetResourceForRendering();
    if(!Render || Render->LODRenderData.IsEmpty()) return TEXT("FAIL: missing imported render data");
    const auto& LOD=Render->LODRenderData[0];
    int32 Triangles=0;
    for(const auto& Section:LOD.RenderSections) Triangles+=Section.NumTriangles;
    if(!Animation->IsBoneCompressedDataValid()) return TEXT("FAIL: deployment lacks compressed bone data");
    auto* Mesh=NewObject<USkeletalMeshComponent>(GetTransientPackage());
    Mesh->SetSkeletalMeshAsset(Asset);
    auto Vector=[](const FVector& V){return FString::Printf(TEXT("[%.6f,%.6f,%.6f]"),V.X,V.Y,V.Z);};
    TArray<FString> Samples;
    for(int32 Step=0;Step<=60;++Step)
    {
        const float Open=float(Step)/60.f;
        // Sample the compressed sequence explicitly. A commandlet has no scene
        // tick and can leave a transient component's cached pose at its rest pose.
        TArray<FTransform> ComponentPose;
        ComponentPose.SetNum(Ref.GetNum());
        TArray<FMatrix44f> Matrices;
        Matrices.SetNum(Ref.GetNum());
        FAnimExtractContext Context(Open*Animation->GetPlayLength(),false);
        Context.bEnforceCompressedDataSampling=true;
        for(int32 Bone=0;Bone<Ref.GetNum();++Bone)
        {
            FTransform Local=Ref.GetRefBonePose()[Bone];
            const int32 SkeletonIndex=Animation->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(Ref.GetBoneName(Bone));
            if(SkeletonIndex!=INDEX_NONE) Animation->GetBoneTransform(Local,FSkeletonPoseBoneIndex(SkeletonIndex),Context,false);
            const int32 Parent=Ref.GetParentIndex(Bone);
            ComponentPose[Bone]=Parent==INDEX_NONE?Local:Local*ComponentPose[Parent];
            Matrices[Bone]=Asset->GetRefBasesInvMatrix()[Bone]*FMatrix44f(ComponentPose[Bone].ToMatrixWithScale());
        }
        TArray<FVector3f> Positions;
        USkinnedMeshComponent::ComputeSkinnedPositions(Mesh,Positions,Matrices,LOD,*LOD.GetSkinWeightVertexBuffer());
        FBox Bounds(ForceInit);
        for(const auto& Position:Positions) Bounds+=FVector(Position);
        if(!Bounds.IsValid || Bounds.Min.ContainsNaN() || Bounds.Max.ContainsNaN()) return TEXT("FAIL: invalid skinned Vector geometry");
        // An unchanged bounding box is valid while internal feathers move.
        // The caller compares the sampled endpoint/midpoint geometry to source.
        Samples.Add(FString::Printf(TEXT("{\"open\":%.6f,\"min_cm\":%s,\"max_cm\":%s}"),
            Open,*Vector(Bounds.Min),*Vector(Bounds.Max)));
    }
    return FString::Printf(TEXT("{\"bones\":%d,\"lod0_render_vertices\":%u,\"triangles\":%d,\"sections\":%d,\"uv_channels\":%u,\"materials\":%d,\"shared_reference_pose_matches\":true,\"animation_seconds\":%.6f,\"pickup_min_cm\":%s,\"pickup_max_cm\":%s,\"poses\":[%s]}"),
        Ref.GetNum(),LOD.GetNumVertices(),Triangles,LOD.RenderSections.Num(),
        LOD.StaticVertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords(),Asset->GetMaterials().Num(),
        Animation->GetPlayLength(),*Vector(Pickup->GetBoundingBox().Min),*Vector(Pickup->GetBoundingBox().Max),*FString::Join(Samples,TEXT(",")));
#else
    return TEXT("Vector model inspection is editor-only");
#endif
}
