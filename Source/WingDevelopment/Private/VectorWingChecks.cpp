#include "DakotaGliderMovement.h"
#include "DakotaGliderPhysics.h"
#include "VectorWingFlight.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

FString UDakotaGliderDiagnostics::RunVectorWingChecks()
{
#if !UE_BUILD_SHIPPING
    TArray<FString> Failures;
    auto Check=[&](bool Pass,const TCHAR* Name) { if(!Pass) Failures.Add(Name); };
    VectorWingFlight::FTripleJump Gesture;
    Check(!Gesture.Press(1.0) && !Gesture.Press(1.2) && Gesture.Press(1.4),
        TEXT("three_distinct_presses_switch_once"));
    Check(!Gesture.Press(1.5),TEXT("fourth_press_starts_new_sequence"));
    Gesture.Reset();
    Check(!Gesture.Press(2.0) && !Gesture.Press(2.4) && !Gesture.Press(2.5)
        && Gesture.Press(2.6),TEXT("expired_sequence_cannot_switch_early"));
    Gesture.Reset();
    Check(!Gesture.Press(4.0) && !Gesture.Press(3.0),TEXT("time_reset_discards_sequence"));

    const FVector FastWingVelocity(20000,0,-3000);
    const auto HoverStep=VectorWingFlight::StepHover(FastWingVelocity,FVector2D::ZeroVector,
        0.f,0.f,false,true,false,1.f/120.f,980.f);
    Check(HoverStep.Size()>19000.f && HoverStep.Size()<FastWingVelocity.Size(),
        TEXT("hover_brakes_incoming_wing_momentum_without_speed_snap"));
    const auto Unsupported=VectorWingFlight::StepHover(FVector(0,0,-1200),FVector2D::ZeroVector,
        0.f,0.f,false,false,true,1.f/60.f,980.f);
    Check(Unsupported.Z<-1200.f,TEXT("power_loss_falls_without_upward_input"));
    const auto SlowFall=VectorWingFlight::StepHover(FVector(0,0,-1200),FVector2D::ZeroVector,
        1.f,0.f,false,false,true,1.f/60.f,980.f);
    Check(SlowFall.Z==-600.f,TEXT("jump_slowfall_limits_descent_after_support"));
    const auto NoFreeHover=VectorWingFlight::StepHover(FVector::ZeroVector,FVector2D::ZeroVector,
        1.f,0.f,false,false,false,1.f/60.f,980.f);
    Check(NoFreeHover.Z<0.f,TEXT("unsupported_first_activation_does_not_grant_thrust"));
    struct FDirectionCheck
    {
        FVector2D Input;
        FVector ExpectedLocal;
        const TCHAR* Name;
    };
    for(float Heading : {0.f,90.f,180.f,-90.f})
        for(const auto& Direction : {
            FDirectionCheck{FVector2D(1,0),FVector::ForwardVector,TEXT("W_moves_forward_relative_to_view")},
            FDirectionCheck{FVector2D(0,-1),-FVector::RightVector,TEXT("A_strafes_left_relative_to_view")},
            FDirectionCheck{FVector2D(-1,0),-FVector::ForwardVector,TEXT("S_moves_backward_relative_to_view")},
            FDirectionCheck{FVector2D(0,1),FVector::RightVector,TEXT("D_strafes_right_relative_to_view")}})
        {
            const FVector Velocity=VectorWingFlight::StepHover(FVector::ZeroVector,Direction.Input,
                0.f,Heading,false,true,false,1.f/60.f,980.f);
            const FVector Expected=FRotator(0.f,Heading,0.f).RotateVector(Direction.ExpectedLocal);
            Check(Velocity.GetSafeNormal().Equals(Expected,.0001f),Direction.Name);
        }
    for(int32 Fps : {30,60,120})
    {
        FVector Velocity=FastWingVelocity;
        for(int32 Frame=0;Frame<Fps*15;++Frame)
            Velocity=VectorWingFlight::StepHover(Velocity,FVector2D(1,0),0.f,90.f,true,true,false,1.f/Fps,980.f);
        Check(Velocity.Equals(FVector(0,820.f*1.9f,0),0.01f),
            TEXT("hover_reaches_sprint_speed_in_view_relative_direction_across_frame_rates"));
    }
    auto RoundTrip=[](const FDakotaGliderSavedMove& Source)
    {
        auto Copy=Source;
        TArray<uint8> Bytes;
        FMemoryWriter Writer(Bytes);
        Copy.SerializeSavedMoveData(Writer);
        FDakotaGliderSavedMove Result;
        FMemoryReader Reader(Bytes);
        Result.SerializeSavedMoveData(Reader);
        return Result;
    };
    FDakotaGliderSavedMove Client,Server;
    Server.PreviousHover=true;
    Client.HoverRequested=true;
    Client.HoverSprint=true;
    Client.HoverInput=FVector2D(.3,.4);
    Client.HoverVertical=.5f;
    Client.HoverViewYaw=150.f;
    const auto Packet=RoundTrip(Client);
    Server.CopyPilotCommandsFrom(Packet);
    Check(Server.HoverRequested && Server.HoverSprint && Server.HoverInput.Equals(Client.HoverInput)
        && Server.HoverVertical==.5f && Server.HoverViewYaw==150.f && Server.PreviousHover,
        TEXT("hover_commands_roundtrip_without_overwriting_server_transition_history"));
    FVector ClientVelocity=FastWingVelocity,ServerVelocity=FastWingVelocity;
    for(int32 Frame=0;Frame<600;++Frame)
    {
        Client.HoverRequested=Frame<240 || Frame>=360;
        Client.HoverVertical=Frame<120?1.f:Frame<240?-1.f:0.f;
        Client.HoverInput=FVector2D(Frame<200?.5f:-.3f,.4f);
        Server.CopyPilotCommandsFrom(RoundTrip(Client));
        auto Step=[](FDakotaGliderSavedMove& State,FVector& Velocity)
        {
            if(State.PreviousHover && !State.HoverRequested)
            {
                State.Pitch=DakotaGliderPhysics::TrimPitchDegrees;
                State.BankCommand=0.f;
            }
            State.PreviousHover=State.HoverRequested;
            if(State.HoverRequested)
                Velocity=VectorWingFlight::StepHover(Velocity,State.HoverInput,State.HoverVertical,
                    State.HoverViewYaw,State.HoverSprint,true,false,1.f/60.f,980.f);
            else
                Velocity=DakotaGliderPhysics::Step(Velocity,State.Pitch,State.Yaw,State.BankCommand,1.f/60.f).Velocity;
        };
        Step(Client,ClientVelocity);
        Step(Server,ServerVelocity);
    }
    Check(ClientVelocity.Equals(ServerVelocity,.001f),
        TEXT("replicated_hover_wing_hover_commands_produce_matching_simulation"));
    return Failures.IsEmpty()
        ? TEXT("PASS: triple-Jump timing/reset; full-momentum hover braking; view-relative hover and sprint; unsupported fall and conditional slow fall; command serialization and matching hover/wing transitions")
        : TEXT("FAIL: ")+FString::Join(Failures,TEXT(", "));
#else
    return TEXT("Development checks are disabled in Shipping builds");
#endif
}
