#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "WingHUDLibrary.generated.h"

class UUserWidget;

/** Adapts the stock equipment-slot content widgets to Vector Wings state. */
UCLASS()
class WINGDEVELOPMENT_API UWingHUDLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable,Category="Wing Development|HUD")
    static void UpdateVectorWidget(UUserWidget* Host);
    UFUNCTION(BlueprintCallable,Category="Wing Development|Authoring",meta=(DevelopmentOnly))
    static FString ConfigureVectorHUD();
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString VerifyVectorHUD();
};
