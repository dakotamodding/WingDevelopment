#include "DakotaGliderMovement.h"
#include "DakotaGliderEquipment.h"
#include "DakotaGliderSettings.h"
#include "DakotaGliderVisualComponent.h"
#include "FGCharacterPlayer.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

FString UDakotaGliderDiagnostics::RunFlightPreferenceChecks()
{
#if WITH_EDITOR
    auto Locked=ADakotaGliderEquipment::MakeFlightInputGate(false);
    const auto Allowed=ADakotaGliderEquipment::MakeFlightInputGate(true);
    if(!Locked.mInventory || Allowed.mInventory || !Allowed.mJump || !Allowed.mUse
        || !Allowed.mBuildGun || !Allowed.mDismantle || !Allowed.mResourceScanner)
        return TEXT("FAIL: inventory preference changed equipment restrictions");
    Locked.mInventory=false;
    if(!(Locked==Allowed)) return TEXT("FAIL: inventory preference changes unrelated input gates");
    if(UDakotaGliderSettings::GetAllowInventoryDuringFlight(nullptr)
        || UDakotaGliderSettings::GetCenteredFlightCamera(nullptr))
        return TEXT("FAIL: missing configuration must preserve existing defaults");

    UWorld::InitializationValues Settings;
    Settings.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    auto* World=UWorld::CreateWorld(EWorldType::EditorPreview,false,
        MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("WingFlightPreferenceCheck")),
        GetTransientPackage(),false,ERHIFeatureLevel::Num,&Settings);
    if(!World) return TEXT("FAIL: could not create preference check world");
    ON_SCOPE_EXIT {World->DestroyWorld(false);};
    auto* Character=World->SpawnActor<AFGCharacterPlayer>();
    if(!Character) return TEXT("FAIL: could not create camera check character");
    auto* OffsetProperty=FindFProperty<FStructProperty>(Character->GetClass(),TEXT("mCameraOffset3P"));
    auto* TargetProperty=FindFProperty<FStructProperty>(Character->GetClass(),TEXT("mTargetCameraOffset"));
    if(!OffsetProperty || !TargetProperty) return TEXT("FAIL: stock camera offset properties missing");
    auto* Offset=OffsetProperty->ContainerPtrToValuePtr<FVector>(Character);
    auto* Target=TargetProperty->ContainerPtrToValuePtr<FVector>(Character);
    const FVector Original(17.f,53.f,29.f);
    *Offset=Original;
    auto* Visual=NewObject<UDakotaGliderVisualComponent>(Character);
    for(int32 Cycle=0;Cycle<3;++Cycle)
    {
        *Target=Original;
        Visual->UpdateCenteredCamera(Character,true);
        Visual->UpdateCenteredCamera(Character,true);
        if(!Offset->Equals(FVector(17.f,0.f,29.f)) || !Target->Equals(FVector(17.f,0.f,29.f)))
            return TEXT("FAIL: camera centering must preserve forward and vertical offsets");
        Visual->UpdateCenteredCamera(nullptr,false);
        if(!Offset->Equals(Original)) return TEXT("FAIL: normal shoulder offset did not restore");
    }
    return TEXT("PASS: inventory toggle changes only its input gate; missing config preserves defaults; centered camera preserves height/forward offset and restores shoulder offset across repeated toggles");
#else
    return TEXT("Flight preference checks run in the editor commandlet");
#endif
}
