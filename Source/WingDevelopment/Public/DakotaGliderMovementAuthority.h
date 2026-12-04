#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"

/** Server-side flight override. Restore explicitly on every flight/owner exit. */
struct FDakotaGliderMovementAuthority
{
    void Enable(UCharacterMovementComponent* Component,bool IsAuthority)
    {
        if(!IsAuthority || !Component || Movement.Get()==Component) return;
        Restore();
        Movement=Component;
        SavedAcceptClientPosition=Component->bServerAcceptClientAuthoritativePosition;
        SavedIgnoreClientErrors=Component->bIgnoreClientMovementErrorChecksAndCorrection;
        // Adopt only moves that pass the existing game error checks/tolerance.
        // Do not enable unrestricted client authority or change global limits.
        Component->bIgnoreClientMovementErrorChecksAndCorrection=false;
        Component->bServerAcceptClientAuthoritativePosition=true;
    }

    void Restore()
    {
        if(auto* Component=Movement.Get())
        {
            Component->bServerAcceptClientAuthoritativePosition=SavedAcceptClientPosition;
            Component->bIgnoreClientMovementErrorChecksAndCorrection=SavedIgnoreClientErrors;
        }
        Movement.Reset();
    }

private:
    TWeakObjectPtr<UCharacterMovementComponent> Movement;
    bool SavedAcceptClientPosition=false;
    bool SavedIgnoreClientErrors=false;
};
