#pragma once

#include "CoreMinimal.h"

namespace DakotaGliderWingLayout
{
    inline constexpr float BackOffset = 22.f;
    // On the first-person rig, increasing this depth moves toward the camera.
    inline constexpr float FirstPersonBackOffset = BackOffset-40.f;
    inline constexpr float HingeOffset = 26.f;
    inline constexpr float OpenTiltDegrees = 10.f;
    inline constexpr float FoldDegrees = 75.f;

    inline FRotator HingeRotation(bool Left,float OpenAmount)
    {
        const float Open = FMath::Clamp(OpenAmount,0.f,1.f);
        const float Side = Left ? -1.f : 1.f;
        // Unreal's positive roll lowers +Y. Opposite signs lift both wing tips
        // toward the back side of the body instead of dropping into the arms.
        return FRotator(0.f,Side*FoldDegrees*(1.f-Open),-Side*OpenTiltDegrees*Open);
    }
}
