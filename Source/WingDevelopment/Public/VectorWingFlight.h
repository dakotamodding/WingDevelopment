#pragma once

#include "CoreMinimal.h"

namespace VectorWingFlight
{
    inline constexpr float HoverSpeed = 820.f;
    inline constexpr float SprintMultiplier = 1.9f;
    inline constexpr float Acceleration = 2000.f;
    inline constexpr float Friction = 0.8f;
    inline constexpr float SlowFallSpeed = 600.f;
    inline constexpr float PowerRadius = 6200.f;
    inline constexpr float PowerConsumption = 100.f;

    struct FTripleJump
    {
        double LastPress = -1.0;
        uint8 Presses = 0;

        void Reset() { LastPress = -1.0; Presses = 0; }

        bool Press(double Time)
        {
            if (LastPress < 0.0 || Time < LastPress || Time - LastPress > 0.3)
                Presses = 0;
            LastPress = Time;
            if (++Presses < 3) return false;
            Reset();
            return true;
        }
    };

    inline FVector StepHover(const FVector& Velocity, const FVector2D& Input, float Vertical,
        float ViewYaw, bool Sprint, bool Supported, bool CanSlowFall, float Dt, float Gravity)
    {
        if (!Supported)
        {
            FVector Result = Velocity + FVector(0,0,-Gravity * Dt);
            if (CanSlowFall && Vertical > 0.f)
            {
                Result.Z = FMath::Max(Result.Z,-SlowFallSpeed);
                const float Drag = FMath::Exp(-Friction * Dt);
                Result.X *= Drag;
                Result.Y *= Drag;
            }
            return Result;
        }
        // IA_MovementAxis supplies X = forward and Y = right.
        const FVector Local(Input.X,Input.Y,FMath::Clamp(Vertical,-1.f,1.f));
        const FVector Target = FRotator(0,ViewYaw,0).RotateVector(Local.GetClampedToMaxSize(1.f))
            * HoverSpeed * (Sprint ? SprintMultiplier : 1.f);
        // Approach the requested speed without clipping incoming wing momentum.
        const float Rate = Local.IsNearlyZero() ? Acceleration * Friction : Acceleration;
        return FMath::VInterpConstantTo(Velocity,Target,Dt,Rate);
    }
}
