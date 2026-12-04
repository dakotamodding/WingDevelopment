#include "DakotaGliderSettings.h"
#include "Configuration/ConfigManager.h"
#include "Configuration/Properties/ConfigPropertyInteger.h"
#include "Configuration/Properties/ConfigPropertyBool.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

namespace
{
const UConfigProperty* FindFlightSetting(const UObject* WorldContext,const FString& Name)
{
    const auto* World=WorldContext?WorldContext->GetWorld():nullptr;
    const auto* Instance=World?World->GetGameInstance():nullptr;
    const auto* Manager=Instance?Instance->GetSubsystem<UConfigManager>():nullptr;
    static const FConfigId Id{TEXT("WingDevelopment"),TEXT("")};
    const auto* Root=Manager?Manager->GetConfigurationRootSection(Id):nullptr;
    const auto* Property=Root?Root->SectionProperties.Find(Name):nullptr;
    return Property?Property->Get():nullptr;
}
}

EDakotaWingTextMode UDakotaGliderSettings::GetWingTextMode(const UObject* WorldContext)
{
    const auto* Value=Cast<UConfigPropertyInteger>(FindFlightSetting(WorldContext,TEXT("WingTextDisplay")));
    // Match the factory default until configuration loads, or if it is invalid.
    if(!Value || Value->Value<0 || Value->Value>int32(EDakotaWingTextMode::Never))
        return EDakotaWingTextMode::InFlight;
    return EDakotaWingTextMode(Value->Value);
}

bool UDakotaGliderSettings::GetAllowInventoryDuringFlight(const UObject* WorldContext)
{
    const auto* Value=Cast<UConfigPropertyBool>(FindFlightSetting(WorldContext,TEXT("AllowInventoryDuringFlight")));
    return Value && Value->Value;
}

bool UDakotaGliderSettings::GetCenteredFlightCamera(const UObject* WorldContext)
{
    const auto* Value=Cast<UConfigPropertyBool>(FindFlightSetting(WorldContext,TEXT("CenteredFlightCamera")));
    return Value && Value->Value;
}

bool UDakotaGliderSettings::GetUnlimitedPitch(const UObject* WorldContext)
{
    const auto* Value=Cast<UConfigPropertyBool>(FindFlightSetting(WorldContext,TEXT("UnlimitedPitch")));
    return Value && Value->Value;
}

bool UDakotaGliderSettings::GetUnlimitedRoll(const UObject* WorldContext)
{
    const auto* Value=Cast<UConfigPropertyBool>(FindFlightSetting(WorldContext,TEXT("UnlimitedRoll")));
    return Value && Value->Value;
}

bool UDakotaGliderSettings::IsWingTextVisible(EDakotaWingTextMode Mode,bool Equipped,bool Flying)
{
    return Equipped && (Mode==EDakotaWingTextMode::Always || (Mode==EDakotaWingTextMode::InFlight && Flying));
}

void UDakotaGliderSettings::PrepareConfigurationTemplates(UModConfiguration* Configuration)
{
#if WITH_EDITOR
    if(!Configuration || !Configuration->RootSection) return;
    Configuration->RootSection->SetFlags(RF_Public|RF_ArchetypeObject|RF_Transactional);
    for(const auto& Pair:Configuration->RootSection->SectionProperties)
        if(Pair.Value) Pair.Value->SetFlags(RF_Public|RF_ArchetypeObject|RF_Transactional);
#endif
}
