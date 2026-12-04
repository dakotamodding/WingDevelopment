#include "DakotaGliderMovement.h"
#if !UE_BUILD_SHIPPING
#include "DakotaGliderPhysics.h"
#include "DakotaGliderMovementAuthority.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#endif

FString UDakotaGliderDiagnostics::RunNetworkMovementChecks()
{
#if !UE_BUILD_SHIPPING
    using namespace DakotaGliderPhysics;
    TArray<FString> Failures;
    auto Check=[&](bool Passed,const TCHAR* Name) {if(!Passed) Failures.Add(Name);};
    auto* AuthorityMovement=NewObject<UCharacterMovementComponent>();
    for(bool AcceptBefore:{false,true})
        for(bool IgnoreBefore:{false,true})
        {
            AuthorityMovement->bServerAcceptClientAuthoritativePosition=AcceptBefore;
            AuthorityMovement->bIgnoreClientMovementErrorChecksAndCorrection=IgnoreBefore;
            FDakotaGliderMovementAuthority Scope;
            Scope.Enable(AuthorityMovement,false);
            Check(AuthorityMovement->bServerAcceptClientAuthoritativePosition==AcceptBefore
                && AuthorityMovement->bIgnoreClientMovementErrorChecksAndCorrection==IgnoreBefore,
                TEXT("client_cannot_enable_authority_override"));
            Scope.Enable(AuthorityMovement,true);
            Check(AuthorityMovement->bServerAcceptClientAuthoritativePosition
                && !AuthorityMovement->bIgnoreClientMovementErrorChecksAndCorrection,
                TEXT("limited_authority_accepts_only_moves_passing_server_checks"));
            Scope.Enable(AuthorityMovement,true);
            Scope.Restore();
            Scope.Restore();
            Check(AuthorityMovement->bServerAcceptClientAuthoritativePosition==AcceptBefore
                && AuthorityMovement->bIgnoreClientMovementErrorChecksAndCorrection==IgnoreBefore,
                TEXT("repeated_flight_entry_exit_restores_original_authority_flags"));
        }
    auto RoundTrip=[](FDakotaGliderSavedMove Source)
    {
        TArray<uint8> Bytes;
        FMemoryWriter Writer(Bytes);
        Source.SerializeSavedMoveData(Writer);
        FDakotaGliderSavedMove Result;
        FMemoryReader Reader(Bytes);
        Result.SerializeSavedMoveData(Reader);
        return Result;
    };
    auto Advance=[](FDakotaGliderSavedMove& State,FVector& Velocity,FVector& Position,float Seconds)
    {
        while(Seconds>SMALL_NUMBER)
        {
            const float Dt=FMath::Min(Seconds,1.f/120.f);
            Seconds-=Dt;
            AdvanceControls(FVector2D(State.RightInput,State.ForwardInput),Velocity.Rotation().Yaw,Dt,
                State.Pitch,State.Yaw,State.BankCommand,State.UnlimitedPitch,State.UnlimitedRoll);
            const auto StepResult=Step(Velocity,State.Pitch,State.Yaw,State.BankCommand,Dt,980.f,.95f,1400.f,
                BankedLiftGain,GetDiveBoostScale(State.ForwardInput),7500.f,0.f,State.AirbrakeRequested,
                State.UnlimitedPitch,State.UnlimitedRoll);
            Velocity=StepResult.Velocity;
            Position+=StepResult.Displacement;
        }
    };

    FDakotaGliderSavedMove Packet,Live;
    Packet.Pitch=39.f;Packet.Yaw=170.f;Packet.BankCommand=-60.f;
    Packet.ForwardInput=-.7f;Packet.RightInput=.45f;
    Packet.BoostRequested=true;Packet.AirbrakeRequested=true;
    Packet.UnlimitedPitch=true;
    Live.UnlimitedRoll=true;
    Packet.BoostLimit=2.f;Packet.BoostBlendRemaining=1.5f;
    Live.Pitch=12.f;Live.Yaw=-15.f;Live.BankCommand=27.f;
    Live.BoostLimit=1.35f;Live.BoostBlendRemaining=.8f;
    const auto Received=RoundTrip(Packet);
    Check(!Packet.CanCombineMove(&Packet),TEXT("flight_moves_cannot_merge_without_rolling_back_custom_state"));
    Live.CopyPilotCommandsFrom(Received);
    Check(Live.ForwardInput==Packet.ForwardInput && Live.RightInput==Packet.RightInput
        && Live.BoostRequested && Live.AirbrakeRequested && Live.UnlimitedPitch && !Live.UnlimitedRoll,
        TEXT("received_packet_supplies_all_pilot_commands_and_independent_limit_flags"));
    Check(Live.Pitch==12.f && Live.Yaw==-15.f && Live.BankCommand==27.f
        && Live.BoostLimit==1.35f && Live.BoostBlendRemaining==.8f,
        TEXT("received_client_end_state_does_not_replace_live_simulation_state"));

    FDakotaGliderSavedMove Client,Server;
    Client.UnlimitedPitch=true;
    Client.UnlimitedRoll=true;
    FVector ClientVelocity(1800,0,-200),ServerVelocity=ClientVelocity;
    FVector ClientPosition=FVector::ZeroVector,ServerPosition=ClientPosition;
    TArray<FDakotaGliderSavedMove> Packets,ServerStates;
    TArray<float> Deltas;
    TArray<FVector> ServerVelocities,ServerPositions;
    float Time=0.f;
    // Deliver serialized client END snapshots seven moves late. Authority must
    // use their commands while advancing its own state exactly once per move.
    for(int32 Frame=0;Frame<360;++Frame)
    {
        const float Dt=Frame%3==0?1.f/30.f:Frame%3==1?1.f/60.f:1.f/144.f;
        Time+=Dt;
        Client.RightInput=Time<4.f?1.f:Time<5.f?-.65f:0.f;
        Client.ForwardInput=Time<4.f?-1.f:Time<5.f?.3f:0.f;
        Client.AirbrakeRequested=Time>2.5f && Time<2.9f;
        Advance(Client,ClientVelocity,ClientPosition,Dt);
        Packets.Add(RoundTrip(Client));Deltas.Add(Dt);
        const int32 Delivered=Frame-7;
        if(Delivered>=0)
        {
            Server.CopyPilotCommandsFrom(Packets[Delivered]);
            Advance(Server,ServerVelocity,ServerPosition,Deltas[Delivered]);
            ServerStates.Add(Server);ServerVelocities.Add(ServerVelocity);ServerPositions.Add(ServerPosition);
        }
    }
    for(int32 Index=Packets.Num()-7;Index<Packets.Num();++Index)
    {
        Server.CopyPilotCommandsFrom(Packets[Index]);
        Advance(Server,ServerVelocity,ServerPosition,Deltas[Index]);
        ServerStates.Add(Server);ServerVelocities.Add(ServerVelocity);ServerPositions.Add(ServerPosition);
    }
    Check(ClientPosition.Equals(ServerPosition,.001) && ClientVelocity.Equals(ServerVelocity,.001)
        && FMath::IsNearlyEqual(Client.Pitch,Server.Pitch,.0001f)
        && FMath::IsNearlyEqual(Client.BankCommand,Server.BankCommand,.0001f),
        TEXT("delayed_mixed_rate_server_moves_match_client_pitch_bank_velocity_and_position"));

    const int32 CorrectedMove=172;
    auto Replay=RoundTrip(ServerStates[CorrectedMove]);
    FVector ReplayVelocity=ServerVelocities[CorrectedMove],ReplayPosition=ServerPositions[CorrectedMove];
    for(int32 Index=CorrectedMove+1;Index<Packets.Num();++Index)
    {
        Replay.CopyPilotCommandsFrom(Packets[Index]);
        Advance(Replay,ReplayVelocity,ReplayPosition,Deltas[Index]);
    }
    Check(ReplayPosition.Equals(ClientPosition,.001) && ReplayVelocity.Equals(ClientVelocity,.001)
        && FMath::IsNearlyEqual(Replay.Pitch,Client.Pitch,.0001f)
        && FMath::IsNearlyEqual(Replay.BankCommand,Client.BankCommand,.0001f),
        TEXT("authoritative_correction_then_replay_reaches_the_predicted_flight_state"));
    // A correction can differ from the original client prediction. Recorded
    // commands must retain that correction, not reinstate old predicted angles.
    auto Corrected=RoundTrip(ServerStates[CorrectedMove]);
    Corrected.Pitch+=3.f;Corrected.BankCommand-=4.f;
    const float CorrectedPitch=Corrected.Pitch,CorrectedBank=Corrected.BankCommand;
    Corrected.CopyPilotCommandsFrom(Packets[CorrectedMove+1]);
    Check(Corrected.Pitch==CorrectedPitch && Corrected.BankCommand==CorrectedBank,
        TEXT("replay_preserves_authoritative_attitude_instead_of_client_end_snapshot"));

    return Failures.IsEmpty()?TEXT("PASS: scoped limited client authority with server error checks and exact restoration; saved-command serialization; authoritative attitude retained; 360 delayed mixed-rate moves match; correction and replay match")
        :TEXT("FAIL: ")+FString::Join(Failures,TEXT(", "));
#else
    return TEXT("Development checks are disabled in Shipping builds");
#endif
}
