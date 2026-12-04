#include "DakotaGliderEquipment.h"
#include "DakotaGliderMovement.h"
#include "DakotaGliderSettings.h"
#include "FGCharacterPlayer.h"
#include "FGCharacterMovementComponent.h"
#include "FGInventoryComponentEquipment.h"
#include "FGPlayerController.h"
#include "InputMappingContext.h"
#include "UObject/UnrealType.h"

FDisabledInputGate ADakotaGliderEquipment::MakeFlightInputGate(bool AllowInventory)
{
    // CL 513885 UFGCharacterMovementComponent::OnMovementModeChanged,
    // CMM_PipeHyper: native mask 0x3071 before the optional inventory access.
    FDisabledInputGate Gate;
    Gate.mJump=true;
    Gate.mInventory=!AllowInventory;
    Gate.mDismantle=true;
    Gate.mUse=true;
    Gate.mResourceScanner=true;
    Gate.mBuildGun=true;
    return Gate;
}

void ADakotaGliderEquipment::UpdateFlightEquipmentRestrictions()
{
    auto* Character=GetInstigatorCharacter();
    if(!IsGliding() || !Character || !Character->IsAliveAndWell() || Character->IsRagdolled())
    {
        ReleaseFlightEquipmentRestrictions();
        return;
    }
    auto* Controller=Cast<AFGPlayerController>(Character->GetController());
    if(InputLockedCharacter.Get()!=Character || InputLockedController.Get()!=Controller)
    {
        ReleaseFlightEquipmentRestrictions();
        InputLockedCharacter=Character;
        InputLockedController=Controller;
        const auto* Hand=Character->GetEquipmentInSlot(EEquipmentSlot::ES_ARMS);
        RestoreHandEquipment=Hand && Hand->IsEquipped();
        FlightInventoryAllowed=UDakotaGliderSettings::GetAllowInventoryDuringFlight(this);
        if(Controller) Controller->SetMovementModeDisabledInputGate(MakeFlightInputGate(FlightInventoryAllowed));
    }
    const bool AllowInventory=UDakotaGliderSettings::GetAllowInventoryDuringFlight(this);
    if(Controller && AllowInventory!=FlightInventoryAllowed)
    {
        FlightInventoryAllowed=AllowInventory;
        Controller->SetMovementModeDisabledInputGate(MakeFlightInputGate(AllowInventory));
    }
    auto BlockContext=[&](UInputMappingContext* Context)
    {
        if(Controller && Character->IsLocallyControlled() && Context && !BlockedEquipmentContexts.Contains(Context))
        {
            // Owned disabled bindings compose with the game's other bindings.
            // Removing our handles never enables a context another system blocks.
            BlockedEquipmentContexts.Add(Context,Controller->BindDisabledMappingContext(Context,100000,this));
        }
    };
    if(Controller && Character->IsLocallyControlled())
    {
        const auto* Property=FindFProperty<FArrayProperty>(Character->GetClass(),TEXT("mMappingContexts"));
        if(Property)
        {
            // Read the actual player Blueprint's context list, including remapped
            // keyboard/gamepad controls, instead of hardcoding individual keys.
            const auto& Contexts=*Property->ContainerPtrToValuePtr<TArray<FPlayerMappingContext>>(Character);
            for(const auto& Entry : Contexts)
                if(EnumHasAnyFlags(Entry.ContextCategory,EPlayerMappingContextCategory::EquipmentHandling|EPlayerMappingContextCategory::EquipmentActions))
                    BlockContext(Entry.MappingContext);
        }
    }
    if(auto* Hand=Character->GetEquipmentInSlot(EEquipmentSlot::ES_ARMS))
    {
        BlockContext(Hand->GetMappingContext());
        // Native tube entry puts away the selected arms equipment. This removes
        // its custom bindings and stops held tool/weapon use, not just its mesh.
        if(Hand->IsEquipped()) Character->UnequipEquipment(Hand);
    }
}

void ADakotaGliderEquipment::ReleaseFlightEquipmentRestrictions()
{
    auto* Character=InputLockedCharacter.Get();
    auto* Controller=InputLockedController.Get();
    auto* Move=Character?Cast<UFGCharacterMovementComponent>(Character->GetCharacterMovement()):nullptr;
    const bool OurMovement=Move && GlideMode && Move->MovementMode==MOVE_Custom
        && Move->CustomMovementMode==static_cast<uint8>(ECustomMovementMode::CMM_ModularMovement)
        && Move->GetCurrentModularMovementMode()==GlideMode;
    const bool RestoreHand=RestoreHandEquipment;
    InputLockedCharacter.Reset();
    InputLockedController.Reset();
    RestoreHandEquipment=false;
    FlightInventoryAllowed=false;
    if(Controller)
    {
        Controller->UnbindAllMappingContextsByObject(this);
        // A new native mode (tube/swimming/etc.) may already have installed its
        // own gate. Only clear ours for normal movement or our modular mode.
        if(Controller->GetPawn()==Character && Move
            && ((Move->MovementMode!=MOVE_Custom && Move->MovementMode!=MOVE_Swimming)
                || OurMovement))
            Controller->ResetMovementModeDisabledInputGate();
    }
    BlockedEquipmentContexts.Empty();
    if(RestoreHand && Character && Character->IsAliveAndWell() && !Character->IsRagdolled()
        && !Character->IsDrivingVehicle() && Move && Move->MovementMode!=MOVE_Swimming
        && (Move->MovementMode!=MOVE_Custom || OurMovement))
    {
        // Match tube exit: restore the selected inventory item, not a temporary
        // build-gun override. A holstered/empty hand remains holstered/empty.
        if(auto* Inventory=Character->GetEquipmentSlot(EEquipmentSlot::ES_ARMS))
            if(auto* Hand=Inventory->GetEquipmentInInventory())
                if(!Hand->IsEquipped()) Character->EquipEquipment(Hand);
    }
}
