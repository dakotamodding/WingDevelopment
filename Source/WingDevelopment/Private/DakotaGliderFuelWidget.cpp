#include "DakotaGliderEquipment.h"
#include "VectorWingComponent.h"

TSubclassOf<UFGItemDescriptor> ADakotaGliderEquipment::GetWingHUDFuelClass() const
{
    const auto* Fuel=FindFuel(RemainingFuelSeconds>SMALL_NUMBER?CurrentFuelIndex:FindAvailableFuel());
    // With no inventory left, keep the preferred (or best) fuel icon visible.
    if(!Fuel) Fuel=FindFuel(SelectedFuelIndex);
    if(!Fuel && !BoostFuels.IsEmpty()) Fuel=FindFuel(BoostFuels[0].FuelId);
    return Fuel?Fuel->FuelClass:nullptr;
}

double ADakotaGliderEquipment::GetWingHUDFuelPercent() const
{
    const auto* Fuel=FindFuel(CurrentFuelIndex);
    return Fuel?FMath::Clamp(RemainingFuelSeconds/Fuel->Duration,0.f,1.f):0.f;
}

bool ADakotaGliderEquipment::GetWingHUDIsBurningFuel() const
{
    return FuelBoostActive && !Airbraking;
}

bool ADakotaGliderEquipment::ShouldShowHoverPowerHUD() const
{
    return VectorWings && bGliding && IsHovering() && VectorFlight && VectorFlight->HasGridPower();
}

double ADakotaGliderEquipment::GetWingHUDHoverDistance() const
{
    return VectorWings && VectorFlight?VectorFlight->GetConnectionFraction():1.0;
}

bool ADakotaGliderEquipment::GetWingHUDHoverHasPower() const
{
    return VectorWings && VectorFlight && VectorFlight->HasGridPower();
}

EHoverPackMode ADakotaGliderEquipment::GetWingHUDHoverMode() const
{
    if(!VectorWings || !bGliding || !IsHovering()) return EHoverPackMode::HPM_Inactive;
    return HasHoverSupport()?EHoverPackMode::HPM_Hover:EHoverPackMode::HPM_HoverSlowFall;
}
