#pragma once

#include "CoreMinimal.h"

/** Pure flight integrator shared by gameplay and headless physics checks.
 * Units are cm and seconds. Lift changes direction only. Arcade dive acceleration
 * deliberately adds speed for responsive play; normal flight uses the original airframe.
 */
namespace DakotaGliderPhysics
{
    inline constexpr float MaxBankDegrees = 60.f;
    inline constexpr float SecondsToFullBank = 0.8f;
    inline constexpr float BankRollRate = MaxBankDegrees / SecondsToFullBank;
    inline constexpr float SecondsToFullPitch = 0.8f;
    inline constexpr float TrimPitchDegrees = -5.f;
    inline constexpr float MinPilotPitchDegrees = -65.f;
    inline constexpr float MaxPilotPitchDegrees = 40.f;
    // Derive one constant angular rate from trim-to-full-dive travel and time.
    inline constexpr float PitchRateDegreesPerSecond = (TrimPitchDegrees-MinPilotPitchDegrees)/SecondsToFullPitch;
    inline constexpr float CombinedAngularRateDegreesPerSecond = PitchRateDegreesPerSecond;
    inline constexpr float BankedLiftGain = 0.12f;
    inline constexpr float DiveAcceleration = 3000.f;
    inline float ResearchDragFactor(int32 Level) { return 1.f-.05f*FMath::Clamp(Level,0,3); }
    inline float ResearchSpeedFactor(int32 Level) { return 1.f+.10f*FMath::Clamp(Level,0,3); }

    /** Boost replaces the active cap; downward cap changes ease over two seconds. */
    inline void AdvanceBoostLimit(float Desired,float Dt,float& Current,float& Start,float& Target,float& Remaining)
    {
        if(!FMath::IsNearlyEqual(Desired,Target))
        {
            Target=Desired;Start=Current;Remaining=Desired<Current?2.f:0.f;
            if(Remaining==0.f) Current=Desired;
        }
        if(Remaining>0.f)
        {
            Remaining=FMath::Max(0.f,Remaining-FMath::Max(Dt,0.f));
            const float T=1.f-Remaining/2.f;
            Current=FMath::Lerp(Start,Target,T*T*(3.f-2.f*T));
        }
    }

    /** Arcade dive drive ramps in below eight degrees, reaching full force at 35. */
    inline float GetDiveBlend(float NosePitch)
    {
        const float T = FMath::Clamp((-NosePitch-8.f)/27.f,0.f,1.f);
        return T*T*(3.f-2.f*T);
    }

    /** S cancels dive drive immediately, even before the nose has risen above level. */
    inline float GetDiveBoostScale(float ForwardInput) { return ForwardInput < -0.05f ? 0.f : 1.f; }

    /** The sole wing attitude used by both aerodynamics and rendering. */
    inline FQuat MakeAttitude(float Pitch, float Heading, float Bank,
        bool UnlimitedPitch = false, bool UnlimitedRoll = false)
    {
        return FRotator(UnlimitedPitch ? Pitch : FMath::Clamp(Pitch,MinPilotPitchDegrees,MaxPilotPitchDegrees),
            FRotator::NormalizeAxis(Heading), UnlimitedRoll ? Bank : FMath::Clamp(Bank,-MaxBankDegrees,MaxBankDegrees)).Quaternion();
    }

    /** Satisfactory movement action: X = forward, Y = right. Pilot axes use X = bank, Y = pitch. */
    inline FVector2D FromMovementAction(const FVector2D& Action) { return FVector2D(Action.Y, Action.X); }

    /** Pilot axes: X = right, Y = forward. Camera rotation is deliberately absent. */
    inline void AdvanceControls(const FVector2D& Input, float VelocityHeading, float Dt,
        float& NosePitch, float& NoseYaw, float& BankCommand,
        bool UnlimitedPitch = false, bool UnlimitedRoll = false)
    {
        const float Forward = FMath::Abs(Input.Y) > 0.05f ? FMath::Clamp(float(Input.Y), -1.f, 1.f) : 0.f;
        const float Right = FMath::Abs(Input.X) > 0.05f ? FMath::Clamp(float(Input.X), -1.f, 1.f) : 0.f;
        // Angular rate is identical above/below trim and for both input directions.
        const float PitchTarget = NosePitch - Forward * PitchRateDegreesPerSecond * Dt;
        const float DesiredPitch = UnlimitedPitch ? PitchTarget
            : FMath::Clamp(PitchTarget,MinPilotPitchDegrees,MaxPilotPitchDegrees);
        float DesiredBank = BankCommand;
        if (UnlimitedRoll)
            DesiredBank += Right * BankRollRate * Dt;
        else if (Right != 0.f)
            DesiredBank = FMath::FInterpConstantTo(BankCommand,Right*MaxBankDegrees,Dt,BankRollRate*FMath::Abs(Right));
        else
            DesiredBank = FMath::Clamp(BankCommand,-MaxBankDegrees,MaxBankDegrees);
        // Scale the requested pitch/roll changes as one 2D control vector. This
        // accounts for an axis already at its limit, so the remaining axis can
        // use the available rate budget. Released axes hold their last angle.
        // Angle targets stay independent: both full limits remain reachable.
        const FVector2D AngularStep = FVector2D(DesiredBank-BankCommand,DesiredPitch-NosePitch)
            .GetClampedToMaxSize(CombinedAngularRateDegreesPerSecond*FMath::Max(Dt,0.f));
        BankCommand += float(AngularStep.X);
        NosePitch += float(AngularStep.Y);
        if (UnlimitedRoll) BankCommand = FRotator::NormalizeAxis(BankCommand);
        if (UnlimitedPitch) NosePitch = FRotator::NormalizeAxis(NosePitch);
        NoseYaw = FRotator::NormalizeAxis(VelocityHeading);
    }

    struct FStepResult
    {
        FVector Velocity;
        FVector Displacement;
        float BankDegrees = 0.f;
        FQuat Attitude = FQuat::Identity;
    };

    inline FStepResult Step(const FVector& InitialVelocity, float NosePitch, float NoseYaw, float BankDegrees,
        float Dt, float Gravity = 980.f, float DragScale = 1.f, float TrimSpeed = 1400.f,
        float TurningLiftGain = BankedLiftGain, float DiveBoostScale = 1.f, float MaxSpeed = 5500.f,
        float PoweredAcceleration = 0.f, bool Airbraking = false,
        bool UnlimitedPitch = false, bool UnlimitedRoll = false)
    {
        const float Bank = UnlimitedRoll ? FRotator::NormalizeAxis(BankDegrees)
            : FMath::Clamp(BankDegrees,-MaxBankDegrees,MaxBankDegrees);
        const FQuat Attitude = MakeAttitude(NosePitch,NoseYaw,Bank,UnlimitedPitch,UnlimitedRoll);
        const FVector GravityVelocity = InitialVelocity + FVector(0, 0, -Gravity * Dt);
        const float Speed = GravityVelocity.Size();
        const FVector Nose = Attitude.GetForwardVector();
        FVector Direction = GravityVelocity.GetSafeNormal();
        if (Speed < 1.f) Direction = Nose;

        const float PathPitch = FMath::RadiansToDegrees(FMath::Atan2(Direction.Z, Direction.Size2D()));
        const float AngleOfAttack = Nose.Rotation().Pitch - PathPitch + 7.5f;
        float LiftCoefficient = FMath::Clamp(AngleOfAttack * 0.065f, -0.7f, 1.3f);
        // Smooth loss of lift at excessive angle of attack; gravity permits recovery.
        const float Stall = FMath::Clamp((FMath::Abs(AngleOfAttack) - 18.f) / 24.f, 0.f, 1.f);
        LiftCoefficient *= FMath::Lerp(1.f, 0.3f, Stall);

        // Aerodynamic lift is the rendered wing's up vector projected normal to airflow.
        // There is no heading-error bank reconstruction or independent visual roll.
        const FVector WingUp = Attitude.GetUpVector();
        FVector LiftDirection = WingUp - Direction * FVector::DotProduct(WingUp,Direction);
        if (!LiftDirection.Normalize())
            LiftDirection = FVector::VectorPlaneProject(Nose,Direction).GetSafeNormal();

        const float SpeedRatioSquared = FMath::Square(Speed / FMath::Max(TrimSpeed, 100.f));
        // A modest extra load response in a turn increases steering authority without
        // changing bank angle or adding kinetic energy. Straight-flight trim is unchanged.
        const float TurnResponse = 1.f + TurningLiftGain * FMath::Min(FMath::Abs(Bank) / MaxBankDegrees,1.f);
        const float Lift = 980.f * SpeedRatioSquared * LiftCoefficient / 0.5f * TurnResponse;
        const float DragCoefficient = 0.035f + 0.075f * FMath::Square(LiftCoefficient) + Stall * 0.12f;
        const float Drag = DragScale * 980.f * SpeedRatioSquared * DragCoefficient / 0.5f;
        FVector NewDirection = (Direction + LiftDirection * (Lift * Dt / FMath::Max(Speed, 1.f))).GetSafeNormal();
        if (NewDirection.IsNearlyZero()) NewDirection = Direction;
        const float SpeedLimit = FMath::Max(MaxSpeed,1.f);
        const float NewSpeed = FMath::Clamp(Speed - Drag * Dt, 0.f, SpeedLimit);
        FStepResult Result;
        Result.Velocity = NewDirection * NewSpeed;
        // Intentional arcade acceleration: the wing's forward vector points both
        // forward and downward in a dive, giving immediate speed and descent.
        // Use the lift/drag above and the equipped item's speed ceiling.
        const float DiveDrive = GetDiveBlend(Nose.Rotation().Pitch) * FMath::Clamp(DiveBoostScale,0.f,1.f);
        if(DiveDrive > 0.f && !Airbraking)
            Result.Velocity = (Result.Velocity + Nose*(DiveAcceleration*DiveDrive*Dt)).GetClampedToMaxSize(SpeedLimit);
        if(PoweredAcceleration>0.f && !Airbraking)
            Result.Velocity=(Result.Velocity+Nose*(PoweredAcceleration*Dt)).GetClampedToMaxSize(SpeedLimit);
        // Extra aerodynamic resistance dissipates speed smoothly without
        // changing pitch/roll commands or instantly clamping to a brake speed.
        if(Airbraking) Result.Velocity*=FMath::Exp(-1.5f*FMath::Max(Dt,0.f));
        Result.Displacement = (InitialVelocity + Result.Velocity) * (0.5f * Dt);
        Result.BankDegrees = Bank;
        Result.Attitude = Attitude;
        return Result;
    }
}
