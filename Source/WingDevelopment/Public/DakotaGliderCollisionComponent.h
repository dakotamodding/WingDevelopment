#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DakotaGliderCollisionComponent.generated.h"

class ADakotaGliderEquipment;

/** Shorter airborne capsule; deferred restoration survives equipment removal. */
UCLASS()
class WINGDEVELOPMENT_API UDakotaGliderCollisionComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UDakotaGliderCollisionComponent();
    void BeginFlight(ADakotaGliderEquipment* Equipment);
    void EndFlight(ADakotaGliderEquipment* Equipment);
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* TickFunction) override;
private:
    friend class UDakotaGliderDiagnostics;
    bool TryRestore();
    bool OwnsCapsuleSize() const;
    void Release();
    TWeakObjectPtr<ADakotaGliderEquipment> SourceEquipment;
    float SavedHalfHeight = 0.f;
    float SavedRadius = 0.f;
    float FlightHalfHeight = 0.f;
    bool Captured = false;
};
