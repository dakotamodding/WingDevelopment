#include "DakotaGliderMovement.h"
#include "WingDevelopmentLog.h"
#include "DakotaGliderEquipment.h"
#include "DakotaGliderPhysics.h"
#include "DakotaGliderSettings.h"
#include "DakotaGliderCameraModifier.h"
#include "DakotaGliderVisualComponent.h"
#include "VectorWingComponent.h"
#include "VectorWingFlight.h"
#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "GameFramework/PhysicsVolume.h"

namespace
{
    // The engine exposes this accessor to derived movement components. Form a
    // base-class member pointer in that protected scope, then invoke it on the
    // actual component; no component replacement or downcast is needed.
    struct FMovementPacketAccess : UCharacterMovementComponent
    {
        static const FCharacterNetworkMoveData* Get(const UCharacterMovementComponent* Component)
        {
            const auto Getter=&FMovementPacketAccess::GetCurrentNetworkMoveData;
            return (Component->*Getter)();
        }
    };
}

UDakotaGliderMovement::UDakotaGliderMovement()
{
    InitSavedMoveData<FDakotaGliderSavedMove>();
}

void UDakotaGliderMovement::BeginFlight(float Heading)
{
    LocalSteeringInput=FVector2D::ZeroVector;
    LocalBoostRequested=LocalAirbrakeRequested=false;
    LocalHoverRequested=false;
    LocalHoverInput=FVector2D::ZeroVector;
    LocalHoverVertical=0.f;
    LocalHoverViewYaw=Heading;
    LocalHoverSprint=false;
    const auto* Move = GetMovementComponent();
    const auto* Player = Move ? Cast<AFGCharacterPlayer>(Move->GetOwner()) : nullptr;
    LocalUnlimitedPitch = Player && Player->IsLocallyControlled() && UDakotaGliderSettings::GetUnlimitedPitch(Player);
    LocalUnlimitedRoll = Player && Player->IsLocallyControlled() && UDakotaGliderSettings::GetUnlimitedRoll(Player);
    if (auto* Data = GetMovementData<FDakotaGliderSavedMove>())
    {
        Data->Pitch = DakotaGliderPhysics::TrimPitchDegrees;
        Data->Yaw = FRotator::NormalizeAxis(Heading);
        Data->ForwardInput = Data->RightInput = Data->BankCommand = 0.f;
        Data->BoostRequested=false;
        Data->AirbrakeRequested=false;
        Data->HoverRequested=false;
        Data->PreviousHover=false;
        Data->HoverInput=FVector2D::ZeroVector;
        Data->HoverVertical=0.f;
        Data->HoverViewYaw=Heading;
        Data->HoverSprint=false;
        Data->UnlimitedPitch=LocalUnlimitedPitch;
        Data->UnlimitedRoll=LocalUnlimitedRoll;
        Data->BoostLimit=Data->BoostLimitStart=Data->BoostLimitTarget=1.f;
        Data->BoostBlendRemaining=0.f;
        FlightAttitude = DakotaGliderPhysics::MakeAttitude(Data->Pitch,Data->Yaw,Data->BankCommand);
    }
}

FQuat UDakotaGliderMovement::GetFlightCameraFrame() const
{
    const auto* Data = GetMovementData<FDakotaGliderSavedMove>();
    if (!Data) return FlightAttitude;
    // A full roll must wrap seamlessly. Use the pilot angles before converting
    // to a quaternion so a pitch loop cannot flip the reduced bank at vertical.
    const float CameraBank = Data->UnlimitedRoll ? Data->BankCommand : Data->BankCommand * 0.5f;
    return DakotaGliderPhysics::MakeAttitude(Data->Pitch,Data->Yaw,CameraBank,Data->UnlimitedPitch,Data->UnlimitedRoll);
}

void UDakotaGliderMovement::SetSteeringInput(const FVector2D& Input)
{
    LocalSteeringInput=FVector2D(FMath::Clamp(Input.X,-1.0,1.0),FMath::Clamp(Input.Y,-1.0,1.0));
    if(auto* Data = GetMovementData<FDakotaGliderSavedMove>())
    {
        Data->ForwardInput = float(LocalSteeringInput.Y);
        Data->RightInput = float(LocalSteeringInput.X);
    }
}

void UDakotaGliderMovement::SetBoostRequested(bool Requested)
{
    LocalBoostRequested=Requested;
    if(auto* Data=GetMovementData<FDakotaGliderSavedMove>()) Data->BoostRequested=Requested;
}

float UDakotaGliderMovement::GetSpeedOverride() const
{
    const auto* Data=GetMovementData<FDakotaGliderSavedMove>();
    return Data?Data->BoostLimit:1.f;
}

void UDakotaGliderMovement::SetAirbrakeRequested(bool Requested)
{
    LocalAirbrakeRequested=Requested;
    if(auto* Data=GetMovementData<FDakotaGliderSavedMove>()) Data->AirbrakeRequested=Requested;
}

void UDakotaGliderMovement::SetHoverRequested(bool Requested)
{
    LocalHoverRequested=Requested;
    if(auto* Data=GetMovementData<FDakotaGliderSavedMove>()) Data->HoverRequested=Requested;
}

void UDakotaGliderMovement::SetHoverInput(const FVector2D& Input,float Vertical,float ViewYaw,bool Sprint)
{
    LocalHoverInput=Input.GetClampedToMaxSize(1.f);
    LocalHoverVertical=FMath::Clamp(Vertical,-1.f,1.f);
    LocalHoverViewYaw=FRotator::NormalizeAxis(ViewYaw);
    LocalHoverSprint=Sprint;
}

void UDakotaGliderMovement::PhysMovement(float DeltaSeconds)
{
    auto* Move = GetMovementComponent();
    auto* Player = Move ? Cast<AFGCharacterPlayer>(Move->GetOwner()) : nullptr;
    auto* Equipment = Player ? Cast<ADakotaGliderEquipment>(Player->GetEquipmentInSlot(EEquipmentSlot::ES_BACK)) : nullptr;
    if (!Move || !Player || !Move->UpdatedComponent) return;
    if (!Equipment || !Player->IsAliveAndWell())
    {
        Move->SetMovementMode(MOVE_Falling);
        return;
    }
    if (Move->GetPhysicsVolume() && Move->GetPhysicsVolume()->bWaterVolume)
    {
        Equipment->StopFromMovement();
        Move->SetMovementMode(MOVE_Swimming);
        return;
    }
    auto* Controls = GetMovementData<FDakotaGliderSavedMove>();
    if(!Controls) return;
    // Satisfactory serializes the END snapshot into FFGCharacterNetworkMoveData.
    // Receiving that payload does not install its pilot commands before Phys.
    // Read the current packet on authority and during prediction replay. Copying
    // its attitude too would advance the client's completed turn a second time.
    const auto* NetworkMove=static_cast<const FFGCharacterNetworkMoveData*>(FMovementPacketAccess::Get(Move));
    const auto* ReplayedMove=static_cast<const FSavedMove_FGMovement*>(Move->GetCurrentReplayedSavedMove());
    if(NetworkMove && NetworkMove->ModularMovementMode==this && NetworkMove->ModularMovementDataContainer)
        Controls->CopyPilotCommandsFrom(*static_cast<const FDakotaGliderSavedMove*>(NetworkMove->ModularMovementDataContainer.Get()));
    else if(ReplayedMove && ReplayedMove->mEndModularMovementMode==this && ReplayedMove->mEndModularMovementModeDataContainer)
        Controls->CopyPilotCommandsFrom(*static_cast<const FDakotaGliderSavedMove*>(ReplayedMove->mEndModularMovementModeDataContainer.Get()));
    else if(!ReplayedMove && Player->IsLocallyControlled())
    {
        Controls->ForwardInput=float(LocalSteeringInput.Y);
        Controls->RightInput=float(LocalSteeringInput.X);
        Controls->BoostRequested=LocalBoostRequested;
        Controls->AirbrakeRequested=LocalAirbrakeRequested;
        Controls->UnlimitedPitch=LocalUnlimitedPitch;
        Controls->UnlimitedRoll=LocalUnlimitedRoll;
        Controls->HoverRequested=LocalHoverRequested;
        Controls->HoverInput=LocalHoverInput;
        Controls->HoverVertical=LocalHoverVertical;
        Controls->HoverViewYaw=LocalHoverViewYaw;
        Controls->HoverSprint=LocalHoverSprint;
    }
    if (!FMath::IsFinite(Controls->Pitch) || !FMath::IsFinite(Controls->Yaw)
        || !FMath::IsFinite(Controls->ForwardInput) || !FMath::IsFinite(Controls->RightInput)
        || !FMath::IsFinite(Controls->BankCommand) || !FMath::IsFinite(Controls->BoostLimit)
        || !FMath::IsFinite(Controls->BoostLimitStart) || !FMath::IsFinite(Controls->BoostLimitTarget)
        || !FMath::IsFinite(Controls->BoostBlendRemaining)
        || !FMath::IsFinite(Controls->HoverVertical) || !FMath::IsFinite(Controls->HoverViewYaw)
        || Controls->HoverInput.ContainsNaN()
        || Controls->BoostLimit<1.f || Controls->BoostLimit>2.001f)
    {
        Equipment->StopFromMovement();
        return;
    }
    // Run inside CharacterMovement, including collision sweeps and native prediction.
    // Simulated proxies use the game's replicated movement, not a second integrator.
    if (Player->GetLocalRole() == ROLE_SimulatedProxy) return;
    const bool Hovering=Equipment->VectorWings && Controls->HoverRequested;
    Equipment->VectorFlight->SetHovering(Hovering);
    if(Controls->PreviousHover && !Hovering)
    {
        Controls->Pitch=DakotaGliderPhysics::TrimPitchDegrees;
        Controls->BankCommand=0.f;
    }
    Controls->PreviousHover=Hovering;
    Equipment->SetAirbraking(!Hovering && Controls->AirbrakeRequested);
    Equipment->SetBoostRequested(!Hovering && Controls->BoostRequested && !Controls->AirbrakeRequested);
    float Remaining = FMath::Clamp(DeltaSeconds, 0.f, 0.5f);
    while (Remaining > SMALL_NUMBER && IsActiveMovementMode())
    {
        const float Dt = FMath::Min(Remaining, 1.f / 120.f);
        Remaining -= Dt;
        if(Hovering)
        {
            const FVector PreviousVelocity=Move->Velocity;
            Move->Velocity=VectorWingFlight::StepHover(PreviousVelocity,Controls->HoverInput.GetClampedToMaxSize(1.f),
                Controls->HoverVertical,Controls->HoverViewYaw,Controls->HoverSprint,Equipment->HasHoverSupport(),
                Equipment->VectorFlight->CanSlowFall(),Dt,-Move->GetGravityZ());
            const FVector Delta=(PreviousVelocity+Move->Velocity)*(0.5f*Dt);
            FlightAttitude=FRotator(0.f,Controls->HoverViewYaw,0.f).Quaternion();
            FHitResult HoverHit;
            Move->SafeMoveUpdatedComponent(Delta,FlightAttitude,true,HoverHit);
            if(HoverHit.IsValidBlockingHit())
            {
                Move->Velocity=FVector::VectorPlaneProject(Move->Velocity,HoverHit.Normal);
                Move->SlideAlongSurface(Delta,1.f-HoverHit.Time,HoverHit.Normal,HoverHit,true);
                if(!Equipment->HasHoverSupport() && HoverHit.Normal.Z>=Move->GetWalkableFloorZ())
                {
                    Equipment->StopFromMovement();
                    break;
                }
            }
            continue;
        }
        const float Heading = Move->Velocity.SizeSquared2D() > 1.f
            ? Move->Velocity.Rotation().Yaw : Player->GetActorRotation().Yaw;
        DakotaGliderPhysics::AdvanceControls(FVector2D(Controls->RightInput, Controls->ForwardInput),
            Heading, Dt, Controls->Pitch, Controls->Yaw, Controls->BankCommand,
            Controls->UnlimitedPitch, Controls->UnlimitedRoll);
        DakotaGliderPhysics::AdvanceBoostLimit(Equipment->GetBoostMultiplier(Controls->BoostRequested),Dt,
            Controls->BoostLimit,Controls->BoostLimitStart,Controls->BoostLimitTarget,Controls->BoostBlendRemaining);
        const auto Step = DakotaGliderPhysics::Step(Move->Velocity, Controls->Pitch, Controls->Yaw,
            Controls->BankCommand, Dt, -Move->GetGravityZ(),Equipment->GetEffectiveDrag(),1400.f,DakotaGliderPhysics::BankedLiftGain,
            DakotaGliderPhysics::GetDiveBoostScale(Controls->ForwardInput),Equipment->GetEffectiveMaxSpeed()*Controls->BoostLimit,
            Equipment->GetBoostAcceleration(Controls->BoostRequested),Controls->AirbrakeRequested,
            Controls->UnlimitedPitch,Controls->UnlimitedRoll);
        Move->Velocity = Step.Velocity;
        FlightAttitude = Step.Attitude;
        FHitResult Hit;
        const float FlightHeading = Move->Velocity.SizeSquared2D() > 1.f ? Move->Velocity.Rotation().Yaw : Heading;
        Move->SafeMoveUpdatedComponent(Step.Displacement, FRotator(0.f, FlightHeading, 0.f).Quaternion(), true, Hit);
        if (Hit.IsValidBlockingHit())
        {
            // Hand ground and obstacle resolution back to normal falling physics.
            // Retain downward velocity so the game decides landing/fall damage.
            Equipment->StopFromMovement();
            break;
        }
    }
    // Publish the exact attitude that produced this movement update, after simulation.
    Equipment->ApplyFlightAttitude(FlightAttitude);
    UE_LOG(LogWingDevelopment,VeryVerbose,TEXT("flight move role=%d replay=%d packet=%d dt=%.4f input=(%.3f,%.3f) pitch=%.2f bank=%.2f brake=%d boost=%d"),
        int32(Player->GetLocalRole()),ReplayedMove!=nullptr,NetworkMove && NetworkMove->ModularMovementMode==this,
        DeltaSeconds,Controls->RightInput,Controls->ForwardInput,Controls->Pitch,Controls->BankCommand,
        Controls->AirbrakeRequested,Controls->BoostRequested);
}

FString UDakotaGliderDiagnostics::RunFlightChecks()
{
#if !UE_BUILD_SHIPPING
    using namespace DakotaGliderPhysics;
    TArray<FString> Failures;
    auto Check = [&Failures](bool Pass, const TCHAR* Name) { if (!Pass) Failures.Add(Name); };
    FVector V(1400, 0, 0);
    const float OriginalSpeed = V.Size();
    for (int I = 0; I < 1200; ++I) V = Step(V, 20.f, 0.f, 0.f, 1.f/120.f, 0.f, 0.f).Velocity;
    Check(FMath::Abs(V.Size() - OriginalSpeed) < 1.f, TEXT("lift_must_not_add_speed"));
    V = FVector(1400, 0, 0);
    FVector Position = FVector::ZeroVector;
    const double InitialEnergy = 0.5 * V.SizeSquared();
    for (int I = 0; I < 1200; ++I)
    {
        auto R = Step(V, I < 400 ? -40.f : 25.f, 0.f, 0.f, 1.f/120.f,980.f,1.f,1400.f,BankedLiftGain,0.f);
        Position += R.Displacement; V = R.Velocity;
    }
    const double FinalEnergy = 0.5 * V.SizeSquared() + 980.0 * Position.Z;
    Check(FinalEnergy < InitialEnergy, TEXT("original_airframe_loses_energy_when_arcade_drive_is_off"));
    auto Simulate = [](float FrameDt) {
        FVector Velocity(1800,0,-200), Location(0,0,10000);
        for (float Time = 0.f; Time < 4.f - FrameDt*0.5f; Time += FrameDt)
        {
            float Left=FrameDt;
            while(Left>SMALL_NUMBER) {const float Dt=FMath::Min(Left,1.f/120.f);Left-=Dt;auto R=Step(Velocity,-5.f,0.f,0.f,Dt);Velocity=R.Velocity;Location+=R.Displacement;}
        }
        return Location;
    };
    Check(FVector::Dist(Simulate(1.f/30.f), Simulate(1.f/120.f)) < 15.f, TEXT("frame_rate_consistency"));
    V = FVector(2000,0,-300);
    float HighestZ=0.f, Z=0.f;
    for(int I=0;I<180;++I) {auto R=Step(V,25.f,0.f,0.f,1.f/120.f);V=R.Velocity;Z+=R.Displacement.Z;HighestZ=FMath::Max(HighestZ,Z);}
    Check(HighestZ > 50.f && V.Size() < FVector(2000,0,-300).Size(), TEXT("pull_up_trades_speed_for_altitude"));
    for(float Pitch : {-65.f,0.f,40.f})
    {
        auto R=Step(FVector::ZeroVector,Pitch,90.f,0.f,1.f/120.f);
        Check(!R.Velocity.ContainsNaN(),TEXT("zero_speed_stability"));
    }
    float Pitch=-5.f,Yaw=0.f,Bank=0.f;
    Check(FromMovementAction(FVector2D(1,0)).Equals(FVector2D(0,1)),TEXT("game_forward_axis_maps_to_pitch"));
    Check(FromMovementAction(FVector2D(0,1)).Equals(FVector2D(1,0)),TEXT("game_strafe_axis_maps_to_bank"));
    AdvanceControls(FVector2D(0,1),0.f,0.1f,Pitch,Yaw,Bank);
    Check(Pitch < -5.f,TEXT("forward_input_dives"));
    AdvanceControls(FVector2D(0,-1),0.f,0.2f,Pitch,Yaw,Bank);
    Check(Pitch > -5.f,TEXT("back_input_pulls_up"));
    AdvanceControls(FVector2D(-1,0),0.f,0.1f,Pitch,Yaw,Bank);
    Check(Bank < 0.f && FMath::IsNearlyZero(Yaw),TEXT("left_input_banks_left_without_heading_proxy"));
    AdvanceControls(FVector2D(1,0),0.f,0.3f,Pitch,Yaw,Bank);
    Check(Bank > 0.f && FMath::IsNearlyZero(Yaw),TEXT("right_input_banks_right_without_heading_proxy"));
    const float HeldPitch=Pitch,HeldBank=Bank;
    for(int I=0;I<240;++I) AdvanceControls(FVector2D::ZeroVector,0.f,1.f/120.f,Pitch,Yaw,Bank);
    Check(FMath::IsNearlyEqual(Pitch,HeldPitch) && FMath::IsNearlyEqual(Bank,HeldBank),TEXT("release_holds_pitch_and_bank"));
    auto SimulateSteering=[](float FrameDt) {
        FVector Velocity(1800,0,-200),Location(0,0,10000);
        float NosePitch=-5.f,NoseYaw=0.f,BankAngle=0.f;
        for(int Frame=0;Frame<FMath::RoundToInt(4.f/FrameDt);++Frame)
        {
            float Left=FrameDt;
            while(Left>SMALL_NUMBER)
            {
                const float Dt=FMath::Min(Left,1.f/120.f);Left-=Dt;
                AdvanceControls(FVector2D(0.6f,0.25f),Velocity.Rotation().Yaw,Dt,NosePitch,NoseYaw,BankAngle);
                auto R=Step(Velocity,NosePitch,NoseYaw,BankAngle,Dt);Velocity=R.Velocity;Location+=R.Displacement;
            }
        }
        return Location;
    };
    Check(FVector::Dist(SimulateSteering(1.f/30.f),SimulateSteering(1.f/120.f))<15.f,TEXT("steering_frame_rate_consistency"));
    for(int Fps : {30,60,120,144})
    {
        float P=-5.f,Y=0.f,B=0.f;
        const float FrameDt=1.f/float(Fps);
        auto AdvanceFor=[&](float Duration,const FVector2D& Input)
        {
            float Remaining=Duration;
            while(Remaining>SMALL_NUMBER)
            {
                const float Dt=FMath::Min(Remaining,FrameDt);Remaining-=Dt;
                const float PreviousPitch=P;
                const float PreviousBank=B;
                AdvanceControls(Input,0.f,Dt,P,Y,B);
                Check(FVector2D(B-PreviousBank,P-PreviousPitch).Size()<=75.f*Dt+0.0001f,TEXT("combined_pitch_roll_step_never_exceeds_shared_seventy_five_degree_rate"));
                if(Input.X==0.f && FMath::Abs(PreviousBank)<0.0001f && FMath::Abs(B)<0.0001f
                    && Dt>0.00001f && ((Input.Y>0.f && P>-64.99f) || (Input.Y<0.f && P<39.99f)))
                    Check(FMath::Abs((P-PreviousPitch)/Dt+float(Input.Y)*75.f)<0.03f,TEXT("pitch_angular_rate_stays_seventy_five_degrees_per_second_through_trim"));
            }
        };
        AdvanceFor(0.4f,FVector2D(0,1));
        Check(FMath::Abs(P+35.f)<0.01f,TEXT("single_axis_half_dive_at_point_four_seconds"));
        AdvanceFor(0.4f-FrameDt,FVector2D(0,1));
        Check(P>-64.99f,TEXT("single_axis_pitch_must_not_reach_limit_early"));
        AdvanceFor(FrameDt,FVector2D(0,1));
        Check(FMath::Abs(P+65.f)<0.01f,TEXT("single_axis_full_dive_at_point_eight_seconds"));
        AdvanceFor(0.8f,FVector2D(0,-1));
        Check(FMath::Abs(P+5.f)<0.01f,TEXT("single_axis_pitch_reversal_crosses_trim_at_point_eight_seconds"));
        AdvanceFor(0.6f-FrameDt,FVector2D(0,-1));
        Check(P<39.99f,TEXT("must_not_reach_forty_degree_pull_up_early"));
        AdvanceFor(FrameDt,FVector2D(0,-1));
        Check(FMath::Abs(P-40.f)<0.01f,TEXT("single_axis_full_pitch_reversal_at_one_point_four_seconds"));
        AdvanceFor(0.6f,FVector2D::ZeroVector);
        Check(FMath::Abs(P-40.f)<0.01f,TEXT("pitch_release_holds_full_pull_up"));
        P=TrimPitchDegrees;
        AdvanceFor(0.3f,FVector2D(0,-1));
        Check(FMath::Abs(P-17.5f)<0.01f,TEXT("half_pull_up_at_point_three_seconds"));
        AdvanceFor(0.3f,FVector2D(0,-1));
        Check(FMath::Abs(P-40.f)<0.01f,TEXT("full_forty_degree_pull_up_from_trim_at_point_six_seconds"));
        AdvanceFor(0.6f,FVector2D(0,1));
        Check(FMath::Abs(P+5.f)<0.01f,TEXT("downward_pitch_crosses_trim_without_rate_change"));
        AdvanceFor(0.8f,FVector2D(0,1));
        Check(FMath::Abs(P+65.f)<0.01f,TEXT("reverse_from_full_pull_up_to_full_dive_in_one_point_four_seconds"));
        AdvanceFor(0.8f,FVector2D::ZeroVector);
        Check(FMath::Abs(P+65.f)<0.01f,TEXT("pitch_release_holds_full_dive"));
        P=TrimPitchDegrees;
        AdvanceFor(0.4f,FVector2D(1,0));
        Check(FMath::Abs(B-30.f)<0.01f,TEXT("single_axis_half_bank_at_point_four_seconds"));
        AdvanceFor(0.4f,FVector2D(1,0));
        Check(FMath::Abs(B-60.f)<0.01f,TEXT("single_axis_sixty_degree_bank_at_point_eight_seconds"));
        AdvanceFor(0.8f,FVector2D(-1,0));
        Check(FMath::Abs(B)<0.01f,TEXT("single_axis_bank_reversal_crosses_level_at_point_eight_seconds"));
        AdvanceFor(0.8f,FVector2D(-1,0));
        Check(FMath::Abs(B+60.f)<0.01f,TEXT("single_axis_bank_reversal_remains_one_point_six_seconds"));
        AdvanceFor(0.8f,FVector2D::ZeroVector);
        Check(FMath::Abs(B+60.f)<0.01f,TEXT("roll_release_holds_full_bank"));
        P=TrimPitchDegrees;B=0.f;
        const float DiagonalLimitTime=0.8f*FMath::Sqrt(2.f);
        AdvanceFor(0.8f,FVector2D(1,1));
        Check(FMath::Abs(B-42.4264f)<0.02f && FMath::Abs(P+47.4264f)<0.02f,TEXT("diagonal_pitch_and_bank_share_rate_equally_at_seventy_percent_each"));
        AdvanceFor(DiagonalLimitTime-0.8f-FrameDt,FVector2D(1,1));
        Check(B<59.99f && P>-64.99f,TEXT("diagonal_cannot_reach_both_full_limits_early"));
        AdvanceFor(FrameDt,FVector2D(1,1));
        Check(FMath::Abs(B-60.f)<0.02f && FMath::Abs(P+65.f)<0.02f,TEXT("full_dive_and_bank_remain_simultaneously_reachable"));
        AdvanceFor(0.8f,FVector2D::ZeroVector);
        Check(FMath::Abs(B-60.f)<0.02f && FMath::Abs(P+65.f)<0.02f,TEXT("combined_release_holds_full_pitch_and_bank"));
        AdvanceFor(DiagonalLimitTime-0.8f,FVector2D::ZeroVector);
        Check(FMath::Abs(B-60.f)<0.02f && FMath::Abs(P+65.f)<0.02f,TEXT("combined_release_remains_stable"));
        P=15.f;B=30.f;
        AdvanceFor(0.1f,FVector2D(1,0));
        Check(FMath::Abs(P-15.f)<0.01f && FMath::Abs(B-37.5f)<0.01f,TEXT("roll_input_preserves_released_pitch"));
        AdvanceFor(0.1f,FVector2D(0,1));
        Check(FMath::Abs(P-7.5f)<0.01f && FMath::Abs(B-37.5f)<0.01f,TEXT("pitch_input_preserves_released_roll"));
        AdvanceFor(0.1f,FVector2D(.04f,-.04f));
        Check(FMath::Abs(P-7.5f)<0.01f && FMath::Abs(B-37.5f)<0.01f,TEXT("dead_zone_input_holds_both_axes"));
        for(float BankInput : {-1.f,1.f})
            for(float PitchInput : {-1.f,1.f})
            {
                P=-5.f;B=0.f;
                AdvanceFor(3.f,FVector2D(BankInput,PitchInput));
                Check(FMath::Abs(B-BankInput*60.f)<0.01f && FMath::Abs(P-(PitchInput>0.f?-65.f:40.f))<0.01f,TEXT("all_four_diagonals_retain_independent_full_angle_limits"));
            }
        P=40.f;B=60.f;
        AdvanceFor(0.4f,FVector2D(1,1));
        Check(FMath::Abs(P-10.f)<0.01f && FMath::Abs(B-60.f)<0.01f,TEXT("axis_at_its_limit_leaves_full_rate_available_for_other_axis"));
        P=-5.f;B=0.f;
        AdvanceFor(0.1f,FVector2D(0.3f,0.4f));
        Check(FMath::Abs(B-2.25f)<0.01f && FMath::Abs(P+8.f)<0.01f,TEXT("sub_unit_analog_input_preserves_proportional_strength"));
    }
    // Verify both wing axes and the actual integrated lift impulse in the same frame.
    for(float Heading : {0.f,90.f,180.f,-90.f})
    {
        const FVector Initial=FRotator(-5.f,Heading,0.f).Vector()*1400.f;
        for(float Roll : {-60.f,0.f,60.f})
        {
            auto R=Step(Initial,40.f,Heading,Roll,1.f/120.f,0.f,0.f);
            Check(R.Attitude.AngularDistance(FRotator(40.f,Heading,Roll).Quaternion())<0.0001f,TEXT("shared_attitude_reaches_forty_degrees_without_hidden_render_clamp"));
            const FVector ExpectedLift=FVector::VectorPlaneProject(R.Attitude.GetUpVector(),Initial.GetSafeNormal()).GetSafeNormal();
            const FVector Deflection=FVector::VectorPlaneProject(R.Velocity.GetSafeNormal(),Initial.GetSafeNormal()).GetSafeNormal();
            Check(FVector::DotProduct(ExpectedLift,Deflection)>0.999,TEXT("lift_follows_rendered_wing_up"));
        }
    }
    const FVector TrimVelocity=FRotator(-5.f,0.f,0.f).Vector()*1400.f;
    for (bool UnlimitedPitch : {false,true})
        for (bool UnlimitedRoll : {false,true})
        {
            float P=0.f,Y=0.f,B=0.f;
            FQuat PreviousAttitude=FQuat::Identity;
            for (int32 Frame=0;Frame<600;++Frame)
            {
                constexpr float Dt=1.f/120.f;
                AdvanceControls(FVector2D(1,-1),0.f,Dt,P,Y,B,UnlimitedPitch,UnlimitedRoll);
                const auto Result=Step(TrimVelocity,P,Y,B,Dt,980.f,1.f,1400.f,BankedLiftGain,
                    0.f,5500.f,0.f,false,UnlimitedPitch,UnlimitedRoll);
                Check(!Result.Velocity.ContainsNaN()
                    && Result.Attitude.AngularDistance(FRotator(P,Y,B).Quaternion())<0.0001
                    && Result.Attitude.AngularDistance(PreviousAttitude)<0.02,
                    TEXT("experimental_attitude_and_forces_stay_continuous_through_full_rotation"));
                PreviousAttitude=Result.Attitude;
            }
            Check(UnlimitedPitch ? P<0.f : FMath::IsNearlyEqual(P,40.f),
                TEXT("pitch_wraps_past_inverted_only_when_unlimited"));
            Check(UnlimitedRoll ? B<0.f : FMath::IsNearlyEqual(B,60.f),
                TEXT("roll_wraps_past_inverted_only_when_unlimited"));
        }
    const auto BaseTurn=Step(TrimVelocity,-5.f,0.f,60.f,1.f/120.f,980.f,1.f,1400.f,0.f);
    const auto TunedTurn=Step(TrimVelocity,-5.f,0.f,60.f,1.f/120.f);
    const float TurnRatio=TunedTurn.Velocity.Rotation().Yaw/BaseTurn.Velocity.Rotation().Yaw;
    Check(TurnRatio>1.10f && TurnRatio<1.14f,TEXT("modest_turn_response_increase_at_full_bank"));
    // Strength zero runs the previous aerodynamics for direct regression comparisons.
    for(float UnchangedPitch : {-5.f,0.f,10.f,25.f})
        for(float UnchangedBank : {-45.f,0.f,45.f})
        {
            const FVector Initial(1800.f,100.f,-200.f);
            const auto Previous=Step(Initial,UnchangedPitch,0.f,UnchangedBank,1.f/120.f,980.f,1.f,1400.f,BankedLiftGain,0.f);
            const auto Current=Step(Initial,UnchangedPitch,0.f,UnchangedBank,1.f/120.f);
            Check(Current.Velocity.Equals(Previous.Velocity,0.0001f),TEXT("normal_glide_pull_up_and_turn_aerodynamics_unchanged"));
        }
    const FVector DiveEntryVelocity(1800.f,0.f,0.f);
    const auto PreviousDown=Step(DiveEntryVelocity,-45.f,0.f,0.f,1.f/120.f,0.f,0.f,1400.f,BankedLiftGain,0.f);
    const auto CurrentDown=Step(DiveEntryVelocity,-45.f,0.f,0.f,1.f/120.f,0.f,0.f);
    const FVector BoostImpulse=CurrentDown.Velocity-PreviousDown.Velocity;
    Check(BoostImpulse.Equals(MakeAttitude(-45.f,0.f,0.f).GetForwardVector()*25.f,0.001f),TEXT("full_dive_adds_thirty_meters_per_second_squared_along_nose"));
    Check(CurrentDown.Velocity.Size()>PreviousDown.Velocity.Size()+15.f && BoostImpulse.Z<-17.f,TEXT("dive_drive_immediately_adds_large_speed_and_downward_acceleration"));
    Check(GetDiveBlend(-8.f)==0.f && GetDiveBlend(-35.f)==1.f,TEXT("dive_drive_thresholds"));
    const auto PullingOut=Step(DiveEntryVelocity,-45.f,0.f,0.f,1.f/120.f,0.f,0.f,1400.f,BankedLiftGain,GetDiveBoostScale(-1.f));
    Check(PullingOut.Velocity.Equals(PreviousDown.Velocity,0.0001f),TEXT("pull_up_input_immediately_removes_dive_drive_while_nose_is_still_down"));
    auto SimulateDive=[](float Tuning,float FrameDt)
    {
        FVector Velocity(1800.f,0.f,-200.f),Location=FVector::ZeroVector;
        float DivePitch=-5.f,DiveYaw=0.f,DiveBank=0.f;
        for(int Frame=0;Frame<FMath::RoundToInt(3.f/FrameDt);++Frame)
        {
            float Remaining=FrameDt;
            while(Remaining>SMALL_NUMBER)
            {
                const float Dt=FMath::Min(Remaining,1.f/120.f);Remaining-=Dt;
                AdvanceControls(FVector2D(0.f,1.f),Velocity.Rotation().Yaw,Dt,DivePitch,DiveYaw,DiveBank);
                const auto R=Step(Velocity,DivePitch,DiveYaw,DiveBank,Dt,980.f,1.f,1400.f,BankedLiftGain,Tuning*GetDiveBoostScale(1.f));
                Velocity=R.Velocity;Location+=R.Displacement;
            }
        }
        return TPair<FVector,FVector>(Velocity,Location);
    };
    const auto PreviousDive=SimulateDive(0.f,1.f/120.f);
    const auto CurrentDive=SimulateDive(1.f,1.f/120.f);
    Check(CurrentDive.Key.Size()>PreviousDive.Key.Size()+1200.f,TEXT("held_dive_gains_at_least_twelve_meters_per_second_over_original_model"));
    Check(CurrentDive.Value.Z<PreviousDive.Value.Z-500.f,TEXT("held_dive_descends_at_least_five_meters_more_in_three_seconds"));
    Check(CurrentDive.Key.Size()<=5500.01f,TEXT("arcade_dive_retains_fifty_five_meters_per_second_cap"));
    const auto OriginalCoast=Step(FVector(2400,0,0),0.f,0.f,0.f,1.f/120.f,0.f,1.1f,1400.f,BankedLiftGain,0.f,5500.f);
    const auto UpgradeCoast=Step(FVector(2400,0,0),0.f,0.f,0.f,1.f/120.f,0.f,1.f,1400.f,BankedLiftGain,0.f,10000.f);
    const float OriginalLoss=2400.f-OriginalCoast.Velocity.Size();
    const float UpgradeLoss=2400.f-UpgradeCoast.Velocity.Size();
    Check(OriginalLoss>UpgradeLoss && FMath::IsNearlyEqual(OriginalLoss/UpgradeLoss,1.1f,.001f),TEXT("prototype_has_ten_percent_more_drag_than_upgrade"));
    for(float Limit : {5500.f,10000.f})
    {
        const auto CoastCap=Step(FVector(11000.f,0,0),0.f,0.f,0.f,1.f/120.f,0.f,0.f,1400.f,BankedLiftGain,0.f,Limit);
        Check(FMath::IsNearlyEqual(float(CoastCap.Velocity.Size()),Limit,.01f),TEXT("per_item_speed_limit_applies_without_dive_drive"));
        const FVector Nose=MakeAttitude(-45.f,0.f,0.f).GetForwardVector();
        const auto BoostCap=Step(Nose*(Limit-1.f),-45.f,0.f,0.f,1.f/120.f,0.f,0.f,1400.f,BankedLiftGain,1.f,Limit);
        Check(FMath::IsNearlyEqual(float(BoostCap.Velocity.Size()),Limit,.01f),TEXT("per_item_speed_limit_applies_after_dive_drive"));
    }
    Check(FVector::Dist(SimulateDive(1.f,1.f/30.f).Value,CurrentDive.Value)<15.f,TEXT("dive_tuning_frame_rate_consistency"));
    UE_LOG(LogWingDevelopment,Verbose,TEXT("Flight diagnostic: dive comparison after 3s W: old %.2f m/s, %.2f m height; new %.2f m/s, %.2f m height"),
        PreviousDive.Key.Size()/100.0,PreviousDive.Value.Z/100.0,CurrentDive.Key.Size()/100.0,CurrentDive.Value.Z/100.0);
    const FRotator Look(12.f,50.f,0.f);
    for(float Heading : {0.f,90.f,179.f,-179.f,270.f,360.f,720.f})
    {
        const FQuat Attitude=MakeAttitude(40.f,Heading,60.f);
        const FQuat CameraFrame=FRotator(40.f,Heading,30.f).Quaternion();
        const FQuat ForwardView=UDakotaGliderCameraModifier::ComposeFlightView(CameraFrame,FRotator::ZeroRotator);
        Check(ForwardView.AngularDistance(CameraFrame)<0.0001,TEXT("forward_camera_follows_pitch_heading_and_half_roll"));
        const FQuat ActualView=UDakotaGliderCameraModifier::ComposeFlightView(CameraFrame,Look);
        Check((CameraFrame.Inverse()*ActualView).AngularDistance(Look.Quaternion())<0.0001,TEXT("look_offset_follows_reduced_bank_heading_changes_and_wraparound"));
        for(float Roll : {-60.f,-30.f,0.f,30.f,60.f})
        {
            const FQuat View=UDakotaGliderCameraModifier::ComposeFlightView(MakeAttitude(40.f,Heading,Roll*.5f),FRotator::ZeroRotator);
            Check(View.AngularDistance(FRotator(40.f,Heading,Roll*.5f).Quaternion())<0.0001,TEXT("camera_bank_tracks_half_wing_bank_in_both_directions"));
        }
        const FQuat BaseView=FRotator(10.f,Heading+25.f,0.f).Quaternion();
        const FQuat Correction=ActualView*BaseView.Inverse();
        Check(UDakotaGliderCameraModifier::BlendCorrection(Correction,BaseView,1.f).AngularDistance(ActualView)<0.0001,TEXT("render_correction_reaches_flight_relative_view"));
        Check(UDakotaGliderCameraModifier::BlendCorrection(Correction,BaseView,0.f).AngularDistance(BaseView)<0.0001,TEXT("camera_returns_to_native_view_at_zero_blend"));
        const FRotator ExitControl=UDakotaGliderCameraModifier::MakeExitControlRotation(ActualView.Rotator());
        Check(FVector::DotProduct(ExitControl.Vector(),ActualView.GetForwardVector())>0.99999,TEXT("exit_preserves_visible_camera_forward_direction"));
        Check(FMath::IsNearlyZero(ExitControl.Roll),TEXT("exit_normal_control_has_no_roll"));
        const FQuat ExitCorrection=ActualView*ExitControl.Quaternion().Inverse();
        for(float Fade : {0.f,0.25f,0.5f,0.75f,1.f})
        {
            const auto ExitView=UDakotaGliderCameraModifier::BlendCorrection(ExitCorrection,ExitControl.Quaternion(),Fade);
            Check(FVector::DotProduct(ExitView.GetForwardVector(),ActualView.GetForwardVector())>0.99999,TEXT("exit_roll_blend_does_not_change_compass_direction"));
        }
        for(float LookPitch : {-500.f,-90.f,0.f,90.f,500.f})
            for(float LookYaw : {-500.f,-90.f,0.f,90.f,500.f})
            {
                const FRotator Offset=UDakotaGliderCameraModifier::AdvanceLookOffset(FRotator::ZeroRotator,FRotator(LookPitch,LookYaw,0));
                Check(FMath::Abs(Offset.Pitch)<=90.f && FMath::Abs(Offset.Yaw)<=90.f,TEXT("look_limits_are_ninety_degrees_each_axis"));
                const FQuat View=UDakotaGliderCameraModifier::ComposeFlightView(CameraFrame,Offset);
                Check(FVector::DotProduct(Attitude.GetForwardVector(),View.GetForwardVector())>=-0.00001,TEXT("bounded_look_never_faces_backward_even_diagonally"));
            }
    }
    auto AtLimit=UDakotaGliderCameraModifier::AdvanceLookOffset(FRotator::ZeroRotator,FRotator(720.f,720.f,0));
    AtLimit=UDakotaGliderCameraModifier::AdvanceLookOffset(AtLimit,FRotator(720.f,720.f,0));
    const auto Reversed=UDakotaGliderCameraModifier::AdvanceLookOffset(AtLimit,FRotator(-1.f,-1.f,0));
    Check(FMath::IsNearlyEqual(Reversed.Pitch,89.0) && FMath::IsNearlyEqual(Reversed.Yaw,89.0),TEXT("look_stops_have_no_hidden_input_windup"));
    auto IntegratedLook=FRotator::ZeroRotator;
    for(int I=0;I<60;++I) IntegratedLook=UDakotaGliderCameraModifier::AdvanceLookOffset(IntegratedLook,FRotator(0.5f,1.f,0));
    Check(IntegratedLook.Equals(FRotator(30.f,60.f,0.f),0.001f),TEXT("mouse_deltas_integrate_as_relative_offset"));
    const auto IdleLook=UDakotaGliderCameraModifier::AdvanceLookOffset(IntegratedLook,FRotator::ZeroRotator);
    Check(IdleLook.Equals(IntegratedLook,0.001f),TEXT("look_offset_is_stable_without_mouse_input"));
    for(const FRotator PoseRotation : {FRotator::ZeroRotator,FRotator(90.f,0.f,0.f),FRotator(-35.f,27.f,12.f)})
    {
        const FVector Headward=PoseRotation.Quaternion().RotateVector(FVector(0,0,35));
        const FVector Rightward=PoseRotation.Quaternion().RotateVector(FVector(0,40,0));
        const FQuat BodyFrame=UDakotaGliderVisualComponent::MakeBodyFrame(Headward,Rightward);
        for(float TestPitch : {-65.f,-5.f,40.f})
            for(float TestBank : {-60.f,0.f,60.f})
            {
                const FQuat Flight=MakeAttitude(TestPitch,179.f,TestBank);
                const FQuat MeshRotation=Flight*BodyFrame.Inverse();
                Check(FVector::DotProduct(MeshRotation.RotateVector(Headward.GetSafeNormal()),Flight.GetForwardVector())>0.99999,TEXT("body_headward_axis_follows_flight_for_upright_and_prone_animation"));
                Check(FVector::DotProduct(MeshRotation.RotateVector(Rightward.GetSafeNormal()),Flight.GetRightVector())>0.99999,TEXT("body_shoulders_and_wings_follow_flight_bank_without_double_rotation"));
            }
    }
    const FString Result = Failures.IsEmpty() ? FString::Printf(TEXT("PASS: shared pitch/roll vector rate <=75deg/s; proportional analog input; single-axis input timings unchanged; all combined angle limits reachable; released pitch/roll hold including dead zone and independent axes; frame-rate consistency; +40/-65 pitch and 60-degree bank; arcade dive and S cutoff; half-bank camera with local look/exit handoff; prone/upright body alignment; 3s W dive original %.1f m/s, new %.1f m/s (height change %.1f m vs %.1f m)"),
        PreviousDive.Key.Size()/100.0,CurrentDive.Key.Size()/100.0,PreviousDive.Value.Z/100.0,CurrentDive.Value.Z/100.0) : FString::Join(Failures,TEXT(", "));
    UE_LOG(LogWingDevelopment,Verbose,TEXT("Flight diagnostic: %s"),*Result);
    return Result;
#else
    return TEXT("Development checks are disabled in Shipping builds");
#endif
}
