#pragma once

#include "CoreMinimal.h"
#include "EnhancedActionKeyMapping.h"

class APlayerController;
class UInputAction;
struct FWingTelemetryReadout;

/** Read-only presentation of the player's effective keyboard/mouse mappings. */
namespace WingHUDInput
{
    void Read(const TArray<FEnhancedActionKeyMapping>& Mappings,APlayerController* Controller,
        const UInputAction* Movement,const UInputAction* Jump,const UInputAction* Crouch,
        const UInputAction* Sprint,FWingTelemetryReadout& Out);
#if WITH_EDITOR
    FString RunChecks();
#endif
}
