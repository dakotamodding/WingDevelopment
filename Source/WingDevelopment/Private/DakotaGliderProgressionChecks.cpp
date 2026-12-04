#include "DakotaGliderMovement.h"
#include "DakotaGliderEquipment.h"
#include "DakotaGliderPhysics.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Misc/ScopeExit.h"
#include "FGDynamicStruct.h"

FString UDakotaGliderDiagnostics::RunProgressionChecks()
{
#if !UE_BUILD_SHIPPING
    using namespace DakotaGliderPhysics;
    TArray<FString> Failures;
    auto Check=[&](bool Pass,const TCHAR* Name) {if(!Pass) Failures.Add(Name);};
    struct FFrame {const TCHAR* Path;float Drag;float Speed;};
    for(const auto Frame : {
        FFrame{TEXT("/WingDevelopment/Equipment/Equip_DakotaGlider.Equip_DakotaGlider_C"),.9775f,5850.f},
        FFrame{TEXT("/WingDevelopment/Equipment/Equip_MechanicalFlightWings.Equip_MechanicalFlightWings_C"),.8075f,9750.f},
        FFrame{TEXT("/WingDevelopment/Equipment/Equip_PoweredFlightWings.Equip_PoweredFlightWings_C"),.85f,13000.f},
        FFrame{TEXT("/WingDevelopment/Equipment/Equip_VectorWings.Equip_VectorWings_C"),.85f,13000.f}})
    {
        auto* Class=LoadClass<ADakotaGliderEquipment>(nullptr,Frame.Path);
        if(!Class) {Failures.Add(TEXT("missing_frame_class"));continue;}
        auto* Equipment=Class->GetDefaultObject<ADakotaGliderEquipment>();
        const int32 OldDrag=Equipment->DragResearchLevel,OldSpeed=Equipment->SpeedResearchLevel;
        ON_SCOPE_EXIT {Equipment->DragResearchLevel=OldDrag;Equipment->SpeedResearchLevel=OldSpeed;};
        Check(Equipment->DragResearch.Num()==3 && Equipment->SpeedResearch.Num()==3,TEXT("all_frames_bind_shared_research"));
        Equipment->DragResearchLevel=Equipment->SpeedResearchLevel=3;
        Check(FMath::IsNearlyEqual(Equipment->GetEffectiveDrag(),Frame.Drag,.00001f),TEXT("fully_researched_drag_preserves_frame_base"));
        Check(FMath::IsNearlyEqual(Equipment->GetEffectiveMaxSpeed(),Frame.Speed,.01f),TEXT("fully_researched_speed_preserves_frame_base"));
    }
    for(int32 Fps : {30,60,120,144})
        for(float Override : {1.5f,2.f})
        {
            float Current=1,Start=1,Target=1,Remaining=0;
            AdvanceBoostLimit(Override,1.f/Fps,Current,Start,Target,Remaining);
            Check(FMath::IsNearlyEqual(Current,Override),TEXT("fuel_override_replaces_active_speed_cap"));
            const float NormalMax=13000.f;
            FVector Velocity(Override*NormalMax,0,0);
            for(int32 I=0;I<2*Fps;++I)
            {
                const float Previous=Current;
                AdvanceBoostLimit(1.f,1.f/Fps,Current,Start,Target,Remaining);
                const auto Result=Step(Velocity,0,0,0,1.f/Fps,0,0,1400,BankedLiftGain,0,NormalMax*Current);
                Check(Current<=Previous+.00001f && Current>=1.f-.00001f,TEXT("boost_release_cap_is_monotonic"));
                if(I==0) Check(Current>Override-.01f,TEXT("boost_release_does_not_snap_to_normal_cap"));
                Check(FMath::IsFinite(float(Result.Velocity.Size())) && Result.Velocity.Size()<=NormalMax*Current+.1f,TEXT("boost_release_velocity_follows_eased_cap"));
                Velocity=Result.Velocity;
            }
            Check(FMath::IsNearlyEqual(Current,1.f,.0001f) && FMath::IsNearlyEqual(float(Velocity.Size()),NormalMax,.1f),TEXT("boost_release_completes_in_two_seconds_at_all_frame_rates"));
        }
    FDakotaGliderSavedMove Original;
    Original.Pitch=-12;Original.BankCommand=31;Original.BoostRequested=true;Original.AirbrakeRequested=true;
    Original.BoostLimit=1.78f;Original.BoostLimitStart=2.f;Original.BoostLimitTarget=1.f;Original.BoostBlendRemaining=1.3f;
    TArray<uint8> Bytes;
    FMemoryWriter Writer(Bytes);Original.SerializeSavedMoveData(Writer);
    FDakotaGliderSavedMove Restored;
    FMemoryReader Reader(Bytes);Restored.SerializeSavedMoveData(Reader);
    Check(Restored.Pitch==Original.Pitch && Restored.BankCommand==Original.BankCommand
        && Restored.BoostRequested==Original.BoostRequested && Restored.AirbrakeRequested==Original.AirbrakeRequested
        && Restored.BoostLimit==Original.BoostLimit && Restored.BoostLimitStart==Original.BoostLimitStart
        && Restored.BoostLimitTarget==Original.BoostLimitTarget && Restored.BoostBlendRemaining==Original.BoostBlendRemaining,
        TEXT("prediction_serialization_preserves_boost_recovery_state"));
    Check(!Original.CanCombineMove(&Restored),TEXT("custom_flight_steps_remain_uncombined_after_roundtrip"));
    Restored.AirbrakeRequested=false;
    Check(!Original.CanCombineMove(&Restored),TEXT("airbrake_input_edges_are_not_combined_away"));
    Restored.AirbrakeRequested=true;
    Restored.BoostRequested=false;
    Check(!Original.CanCombineMove(&Restored),TEXT("boost_input_edges_are_not_combined_away"));
    for(float Speed : {19500.f,26000.f})
    {
        const auto Result=Step(FVector(Speed,0,0),-5,0,60,1.f/120.f,980,.85f,1400,BankedLiftGain,1,Speed,3500);
        Check(!Result.Velocity.ContainsNaN() && Result.Velocity.Size()<=Speed+.1f,TEXT("powered_flight_is_finite_and_bounded_at_both_boost_limits"));
    }
    for(int32 Fps : {30,60,120,144})
    {
        FVector Velocity(26000,0,0);
        for(int32 I=0;I<Fps;++I)
        {
            const float PreviousSpeed=Velocity.Size();
            const auto Brake=Step(Velocity,0,0,0,1.f/Fps,0,0,1400,BankedLiftGain,0,30000,0,true);
            Check(Brake.Velocity.Size()<PreviousSpeed && Brake.Velocity.Size()>0,TEXT("airbrake_dissipates_speed_without_stopping_or_reversing"));
            Velocity=Brake.Velocity;
        }
        Check(FMath::IsNearlyEqual(float(Velocity.Size()),26000.f*FMath::Exp(-1.5f),.2f),TEXT("airbrake_strength_is_frame_rate_independent"));
    }
    const FVector Initial(18000,0,-500);
    const auto BrakedBoost=Step(Initial,-45,27,42,1.f/120,980,.85,1400,BankedLiftGain,1,26000,3500,true);
    const auto BrakedCoast=Step(Initial,-45,27,42,1.f/120,980,.85,1400,BankedLiftGain,0,26000,0,true);
    Check(BrakedBoost.Velocity.Equals(BrakedCoast.Velocity,.001),TEXT("airbrake_overrides_both_dive_and_powered_thrust"));
    Check(BrakedBoost.Attitude.AngularDistance(MakeAttitude(-45,27,42))<.0001,TEXT("airbrake_preserves_pilot_attitude"));
    return Failures.IsEmpty()?TEXT("PASS: frame research and 195/260m/s ceilings; two-second boost recovery; prediction serialization and boost/brake input edges; finite boosted physics; airbrake deceleration at 30/60/120/144fps; brake suppresses dive/powered thrust and preserves attitude")
        :FString::Join(Failures,TEXT(", "));
#else
    return TEXT("Development checks are disabled in Shipping builds");
#endif
}

FString UDakotaGliderDiagnostics::RunWingFuelChecks()
{
#if !UE_BUILD_SHIPPING
    auto* Class=LoadClass<ADakotaGliderEquipment>(nullptr,TEXT("/WingDevelopment/Equipment/Equip_PoweredFlightWings.Equip_PoweredFlightWings_C"));
    if(!Class) return TEXT("Missing powered wings");
    auto* Wings=Class->GetDefaultObject<ADakotaGliderEquipment>();
    const auto Original=Wings->CaptureFuelState();
    const bool WasFlying=Wings->bGliding,WasBoosting=Wings->FuelBoostActive,WasBraking=Wings->Airbraking;
    ON_SCOPE_EXIT {Wings->RestoreFuelState(Original);Wings->bGliding=WasFlying;Wings->FuelBoostActive=WasBoosting;Wings->Airbraking=WasBraking;};
    TArray<FString> Failures;
    auto Check=[&](bool Pass,const TCHAR* Name) {if(!Pass) Failures.Add(Name);};
    struct FExpected {int32 Id;float Acceleration;float Duration;float Multiplier;};
    const FExpected Expected[]={{6,2500,20,2},{5,1800,12,1.75f},{2,1200,8,1.5f},{1,800,5,1.35f},{4,500,3,1.2f},{3,300,2,1}};
    Check(Wings->BoostFuels.Num()==6,TEXT("six_fuels_required"));
    const auto Types=Wings->GetWingMenuFuelTypes();
    Check(Types.Num()==6,TEXT("all_six_available_in_menu"));
    Wings->bGliding=Wings->FuelBoostActive=true;Wings->Airbraking=false;
    int32 Position=0;
    for(const auto& E:Expected)
    {
        const auto* Fuel=Wings->FindFuel(E.Id);
        if(!Fuel) {Failures.Add(TEXT("missing_fuel_definition"));continue;}
        Check(Wings->BoostFuels.IsValidIndex(Position) && Wings->BoostFuels[Position].FuelId==E.Id,TEXT("best_to_worst_priority"));
        Check(Fuel->Acceleration==E.Acceleration && Fuel->Duration==E.Duration && FMath::IsNearlyEqual(Fuel->MaxSpeedMultiplier,E.Multiplier),TEXT("approved_fuel_balance"));
        Wings->CurrentFuelIndex=Wings->SelectedFuelIndex=E.Id;
        Wings->RemainingFuelSeconds=E.Duration*.5f;
        Check(Wings->GetBoostAcceleration(true)==E.Acceleration,TEXT("fuel_specific_thrust_including_one_times_cap"));
        Check(FMath::IsNearlyEqual(Wings->GetBoostMultiplier(true),E.Multiplier),TEXT("fuel_specific_speed_cap"));
        Check(FMath::IsNearlyEqual(Wings->GetWingHUDFuelPercent(),.5),TEXT("hud_fraction_uses_current_fuel_capacity"));
        Check(Wings->GetWingHUDFuelClass()==Fuel->FuelClass,TEXT("paid_tank_hud_uses_actual_fuel"));
        Check(Wings->GetWingMenuCurrentFuelIndex()==Position && Wings->GetWingMenuPreferredFuelIndex()==Position,TEXT("menu_indices_follow_display_order_not_save_ids"));
        Check(Wings->ChooseFuel([](TSubclassOf<UFGItemDescriptor>){return true;})==E.Id,TEXT("manual_preference_beats_higher_grade_fuel"));
        // The SDK's FFGDynamicStruct allocator is a stub. Exercise the real
        // reflected state serialization and the gameplay restore routine.
        auto State=Wings->CaptureFuelState();
        TArray<uint8> Bytes;
        FMemoryWriter Writer(Bytes);
        FDakotaWingFuelState::StaticStruct()->SerializeItem(Writer,&State,nullptr);
        FDakotaWingFuelState Restored;
        FMemoryReader Reader(Bytes);
        FDakotaWingFuelState::StaticStruct()->SerializeItem(Reader,&Restored,nullptr);
        Wings->CurrentFuelIndex=1;Wings->SelectedFuelIndex=0;Wings->RemainingFuelSeconds=0;
        Wings->RestoreFuelState(Restored);
        Check(Wings->CurrentFuelIndex==E.Id && Wings->SelectedFuelIndex==E.Id && Wings->RemainingFuelSeconds==E.Duration*.5f,TEXT("save_round_trip_preserves_each_fuel_and_paid_time"));
        Wings->Airbraking=true;
        Check(Wings->GetBoostAcceleration(true)==0 && Wings->GetBoostMultiplier(true)==1,TEXT("braking_suppresses_all_fuels"));
        Wings->Airbraking=false;
        Check(Wings->GetBoostAcceleration(false)==0 && Wings->GetBoostMultiplier(false)==1,TEXT("released_boost_adds_no_thrust"));
        ++Position;
    }
    Wings->SelectedFuelIndex=0;
    Check(Wings->ChooseFuel([](TSubclassOf<UFGItemDescriptor>){return true;})==6,TEXT("new_equipment_defaults_to_best_fuel"));
    Wings->SelectedFuelIndex=3;
    auto* Solid=Wings->FindFuel(3);
    Check(Solid && Wings->ChooseFuel([Solid](TSubclassOf<UFGItemDescriptor> Type){return Type!=Solid->FuelClass;})==6,TEXT("missing_preferred_fuel_falls_back_to_best"));
    Check(Wings->ChooseFuel([](TSubclassOf<UFGItemDescriptor>){return false;})==INDEX_NONE,TEXT("empty_inventory_cannot_refill"));
    for(int32 Id:{1,2})
    {
        FDakotaWingFuelState Old;Old.CurrentFuel=Old.SelectedFuel=Id;Old.FuelSeconds=2.5f;
        Wings->RestoreFuelState(Old);
        Check(Wings->CurrentFuelIndex==Id && Wings->SelectedFuelIndex==Id && Wings->RemainingFuelSeconds==2.5f,TEXT("legacy_fuel_and_turbofuel_save_ids_preserved"));
    }
    FDakotaWingFuelState Invalid;Invalid.CurrentFuel=Invalid.SelectedFuel=404;Invalid.FuelSeconds=20;
    Wings->RestoreFuelState(Invalid);
    Check(Wings->RemainingFuelSeconds==0 && Wings->SelectedFuelIndex==0,TEXT("invalid_saved_fuel_cannot_create_a_tank"));
    return Failures.IsEmpty()?TEXT("PASS: six approved fuel balances; Solid Biofuel thrust at 1x cap; menu order and selection; preferred-first/best fallback; paid tank HUD; all fuel save round-trips and legacy IDs; airbrake/release; empty and invalid fuel states")
        :FString::Join(Failures,TEXT(", "));
#else
    return TEXT("Development checks are disabled in Shipping builds");
#endif
}
