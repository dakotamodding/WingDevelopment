#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DakotaGliderSettings.generated.h"

class UModConfiguration;

UENUM(BlueprintType)
enum class EDakotaWingTextMode : uint8
{
    Always UMETA(DisplayName="Always"),
    InFlight UMETA(DisplayName="In Flight"),
    Never UMETA(DisplayName="Never")
};

/** Local flight preferences stored by SML's Mod Config menu. */
UCLASS()
class WINGDEVELOPMENT_API UDakotaGliderSettings : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure,Category="Dakota Glider|Settings",meta=(WorldContext="WorldContext"))
    static EDakotaWingTextMode GetWingTextMode(const UObject* WorldContext);

    UFUNCTION(BlueprintPure,Category="Dakota Glider|Settings",meta=(WorldContext="WorldContext"))
    static bool GetAllowInventoryDuringFlight(const UObject* WorldContext);

    UFUNCTION(BlueprintPure,Category="Dakota Glider|Settings",meta=(WorldContext="WorldContext"))
    static bool GetCenteredFlightCamera(const UObject* WorldContext);

    static bool GetUnlimitedPitch(const UObject* WorldContext);
    static bool GetUnlimitedRoll(const UObject* WorldContext);

    UFUNCTION(BlueprintPure,Category="Dakota Glider|Settings")
    static bool IsWingTextVisible(EDakotaWingTextMode Mode,bool Equipped,bool Flying);

    /** Mark nested authoring templates so Blueprint reinstancing retains them. */
    UFUNCTION(BlueprintCallable,Category="Dakota Glider|Editor")
    static void PrepareConfigurationTemplates(UModConfiguration* Configuration);
};
