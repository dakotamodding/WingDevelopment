#include "DakotaGliderMovement.h"
#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryState.h"
#include "Engine/Blueprint.h"
#include "UObject/UnrealType.h"
#endif

FString UDakotaGliderDiagnostics::InspectHoverPackAudio(const FString& RegistryFile)
{
#if WITH_EDITOR
    FAssetRegistryState Registry;
    if(!FAssetRegistryState::LoadFromDisk(*RegistryFile,FAssetRegistryLoadOptions(),Registry)) return TEXT("FAIL: cannot read copied registry");
    TArray<FAssetData> Assets;Registry.GetAllAssets({},Assets);
    FString Report;
    for(const auto& Asset:Assets)
        if(Asset.PackageName.ToString().StartsWith(TEXT("/Game/WwiseAudio/")) && Asset.AssetName.ToString().Contains(TEXT("Hover")))
            Report+=Asset.GetSoftObjectPath().ToString()+TEXT(" class=")+Asset.AssetClassPath.ToString()+TEXT("\n");
    auto* Class=LoadClass<UObject>(nullptr,TEXT("/Game/FactoryGame/Equipment/HoverPack/Equip_HoverPack.Equip_HoverPack_C"));
    if(!Class) return TEXT("FAIL: missing hoverpack class");
    auto* CDO=Class->GetDefaultObject();
    for(TFieldIterator<FProperty> It(Class,EFieldIteratorFlags::ExcludeSuper);It;++It)
    {
        FString Value;It->ExportText_InContainer(0,Value,CDO,nullptr,CDO,PPF_None);
        Report+=FString::Printf(TEXT("PROPERTY %s %s = %s\n"),*It->GetCPPType(),*It->GetName(),*Value.Left(1500));
    }
    for(TFieldIterator<UFunction> It(Class,EFieldIteratorFlags::ExcludeSuper);It;++It)
    {
        Report+=TEXT("FUNCTION ")+It->GetName()+TEXT(" (");
        for(TFieldIterator<FProperty> P(*It);P;++P)
            if(P->HasAnyPropertyFlags(CPF_Parm)) Report+=P->GetCPPType()+TEXT(" ")+P->GetName()+TEXT(", ");
        Report+=TEXT(")\n");
    }
    return Report;
#else
    return TEXT("Editor inspection only");
#endif
}
