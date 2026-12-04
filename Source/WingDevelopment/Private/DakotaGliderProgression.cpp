#include "DakotaGliderEquipment.h"
#include "DakotaGliderPhysics.h"
#include "VectorWingComponent.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGSchematicManager.h"
#include "FGDynamicStruct.h"
#include "WingAdaComponent.h"

float ADakotaGliderEquipment::GetEffectiveDrag() const
{
    return DragMultiplier*DakotaGliderPhysics::ResearchDragFactor(DragResearchLevel);
}

float ADakotaGliderEquipment::GetEffectiveMaxSpeed() const
{
    return MaxFlightSpeed*DakotaGliderPhysics::ResearchSpeedFactor(SpeedResearchLevel);
}

void ADakotaGliderEquipment::RefreshSharedResearch()
{
    if(!HasAuthority()) return;
    auto* Manager=AFGSchematicManager::Get(GetWorld());
    if(!Manager) return;
    auto Count=[&](const TArray<TSubclassOf<UFGSchematic>>& Schematics)
    {
        int32 Result=0;
        for(const auto& Schematic : Schematics)
            if(Schematic && Manager->IsSchematicPurchased(Schematic)) ++Result;
        return FMath::Clamp(Result,0,3);
    };
    const int32 Drag=Count(DragResearch),Speed=Count(SpeedResearch);
    if(Drag!=DragResearchLevel || Speed!=SpeedResearchLevel)
    {
        DragResearchLevel=Drag;SpeedResearchLevel=Speed;
        ForceNetUpdate();
    }
}

const FWingBoostFuel* ADakotaGliderEquipment::FindFuel(int32 FuelId) const
{
    return BoostFuels.FindByPredicate([FuelId](const FWingBoostFuel& Fuel)
    {
        return Fuel.FuelId==FuelId && Fuel.FuelClass && FMath::IsFinite(Fuel.Duration) && Fuel.Duration>0.f
            && FMath::IsFinite(Fuel.Acceleration) && Fuel.Acceleration>0.f
            && FMath::IsFinite(Fuel.MaxSpeedMultiplier) && Fuel.MaxSpeedMultiplier>=1.f && Fuel.MaxSpeedMultiplier<=2.f;
    });
}

int32 ADakotaGliderEquipment::ChooseFuel(TFunctionRef<bool(TSubclassOf<UFGItemDescriptor>)> Available) const
{
    if(!PoweredWings) return INDEX_NONE;
    if(const auto* Preferred=FindFuel(SelectedFuelIndex))
        if(Available(Preferred->FuelClass)) return Preferred->FuelId;
    for(const auto& Fuel:BoostFuels)
        if(FindFuel(Fuel.FuelId) && Available(Fuel.FuelClass)) return Fuel.FuelId;
    return INDEX_NONE;
}

int32 ADakotaGliderEquipment::FindAvailableFuel() const
{
    const auto* Character=GetInstigatorCharacter();
    const auto* Inventory=Character?Character->GetInventory():nullptr;
    return ChooseFuel([Inventory](TSubclassOf<UFGItemDescriptor> Type) {return Inventory && Inventory->HasItems(Type,1);});
}

bool ADakotaGliderEquipment::HasFlightFuel() const
{
    return PoweredWings && ((RemainingFuelSeconds>SMALL_NUMBER && FindFuel(CurrentFuelIndex))
        || FindAvailableFuel()!=INDEX_NONE);
}

void ADakotaGliderEquipment::GetSupportedConsumableTypes(TArray<TSubclassOf<UFGItemDescriptor>>& OutTypes) const
{
    OutTypes.Reset();
    if(PoweredWings)
        for(const auto& Fuel:BoostFuels)
            if(FindFuel(Fuel.FuelId)) OutTypes.AddUnique(Fuel.FuelClass);
}

TArray<TSubclassOf<UFGItemDescriptor>> ADakotaGliderEquipment::GetWingMenuFuelTypes() const
{
    TArray<TSubclassOf<UFGItemDescriptor>> Types;
    GetSupportedConsumableTypes(Types);
    return Types;
}

int32 ADakotaGliderEquipment::GetWingMenuCurrentFuelIndex() const
{
    return GetWingMenuFuelTypes().IndexOfByKey(GetWingHUDFuelClass());
}

int32 ADakotaGliderEquipment::GetWingMenuPreferredFuelIndex() const
{
    return GetWingMenuFuelTypes().IndexOfByKey(GetSelectedConsumableType());
}

TSubclassOf<UFGItemDescriptor> ADakotaGliderEquipment::GetSelectedConsumableType() const
{
    const auto* Fuel=PoweredWings?FindFuel(SelectedFuelIndex):nullptr;
    return Fuel?Fuel->FuelClass:nullptr;
}

void ADakotaGliderEquipment::SetSelectedConsumableType(TSubclassOf<UFGItemDescriptor> Type)
{
    if(!PoweredWings) return;
    const auto* Fuel=BoostFuels.FindByPredicate([Type](const FWingBoostFuel& Entry) {return Entry.FuelClass==Type;});
    if(Type && (!Fuel || !FindFuel(Fuel->FuelId))) return;
    SelectedFuelIndex=Fuel?Fuel->FuelId:0;
    if(!HasAuthority()) Server_SelectFuel(SelectedFuelIndex);
    else {FlushItemState();ForceNetUpdate();}
}

void ADakotaGliderEquipment::Server_SelectFuel_Implementation(int32 Index)
{
    if(!PoweredWings || (Index!=0 && !FindFuel(Index))) return;
    SelectedFuelIndex=Index;
    FlushItemState();ForceNetUpdate();
}

void ADakotaGliderEquipment::LoadFromItemState_Implementation(const FFGDynamicStruct& State)
{
    Super::LoadFromItemState_Implementation(State);
    if(const auto* Fuel=State.GetValuePtr<FDakotaWingFuelState>())
        RestoreFuelState(*Fuel);
}

FFGDynamicStruct ADakotaGliderEquipment::SaveToItemState_Implementation() const
{
    return FFGDynamicStruct(CaptureFuelState());
}

FDakotaWingFuelState ADakotaGliderEquipment::CaptureFuelState() const
{
    FDakotaWingFuelState Fuel;
    Fuel.FuelSeconds=RemainingFuelSeconds;Fuel.CurrentFuel=CurrentFuelIndex;Fuel.SelectedFuel=SelectedFuelIndex;
    return Fuel;
}

void ADakotaGliderEquipment::RestoreFuelState(const FDakotaWingFuelState& Fuel)
{
    const auto* Current=FindFuel(Fuel.CurrentFuel);
    CurrentFuelIndex=Current?Fuel.CurrentFuel:1;
    RemainingFuelSeconds=Current && FMath::IsFinite(Fuel.FuelSeconds)?FMath::Clamp(Fuel.FuelSeconds,0.f,Current->Duration):0.f;
    SelectedFuelIndex=FindFuel(Fuel.SelectedFuel)?Fuel.SelectedFuel:0;
}

float ADakotaGliderEquipment::GetBoostMultiplier(bool Requested) const
{
    const auto* Fuel=FindFuel(CurrentFuelIndex);
    return PoweredWings && IsGliding() && !Airbraking && Requested && FuelBoostActive && Fuel?Fuel->MaxSpeedMultiplier:1.f;
}

float ADakotaGliderEquipment::GetBoostAcceleration(bool Requested) const
{
    const auto* Fuel=FindFuel(CurrentFuelIndex);
    // Solid Biofuel adds thrust even though it does not raise the speed cap.
    return PoweredWings && IsGliding() && !Airbraking && Requested && FuelBoostActive && Fuel?Fuel->Acceleration:0.f;
}

void ADakotaGliderEquipment::UpdateFuelAndResearch(float DeltaSeconds)
{
    if(!HasAuthority()) return;
    const float Dt=FMath::Max(DeltaSeconds,0.f);
    ResearchPollRemaining-=Dt;
    if(ResearchPollRemaining<=0.f) {RefreshSharedResearch();ResearchPollRemaining=.5f;}
    const bool PreviousBoost=FuelBoostActive;
    const bool HadUsableFuel=HasFlightFuel();
    FuelBoostActive=false;
    auto* Character=GetInstigatorCharacter();
    auto* Inventory=Character?Character->GetInventory():nullptr;
    const bool HoverNeedsFuel=IsHovering() && !VectorFlight->HasGridPower();
    const bool WingNeedsFuel=IsGliding() && WantsBoost && !Airbraking;
    if(PoweredWings && bGliding && (HoverNeedsFuel || WingNeedsFuel)
        && Character && Character->IsAliveAndWell() && !Character->IsRagdolled() && Inventory)
    {
        float UnpaidTime=Dt*(HoverNeedsFuel?FMath::Max(HoverFuelRate,0.01f):1.f);
        // Only the server consumes inventory. Finish the paid tank before
        // honoring a changed preference or looking for the best fallback.
        while(UnpaidTime>SMALL_NUMBER)
        {
            if(RemainingFuelSeconds<=SMALL_NUMBER)
            {
                const int32 Index=FindAvailableFuel();
                const auto* Fuel=FindFuel(Index);
                if(!Fuel) break;
                Inventory->Remove(Fuel->FuelClass,1);
                CurrentFuelIndex=Index;
                RemainingFuelSeconds=Fuel->Duration;
                FlushItemState();ForceNetUpdate();
            }
            const float Burn=FMath::Min(UnpaidTime,RemainingFuelSeconds);
            RemainingFuelSeconds-=Burn;UnpaidTime-=Burn;
            FuelBoostActive=true;
        }
    }
    if(FuelBoostActive)
    {
        FuelSaveRemaining-=Dt;
        if(FuelSaveRemaining<=0.f) {FlushItemState();FuelSaveRemaining=1.f;}
    }
    if(PreviousBoost!=FuelBoostActive) {FlushItemState();ForceNetUpdate();}
    const uint8 Warning=WingAda::Depletion(HadUsableFuel,HasFlightFuel(),FuelBoostActive,IsHovering(),
        VectorWings && VectorFlight->HasGridPower());
    if(Warning!=WingAda::NoWarning)
        if(auto* Narrative=UWingAdaComponent::Ensure(Character)) Narrative->FuelDepleted(Warning);
}
