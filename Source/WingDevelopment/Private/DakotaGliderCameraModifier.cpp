#include "DakotaGliderCameraModifier.h"
#include "DakotaGliderEquipment.h"
#include "FGCharacterPlayer.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

UDakotaGliderCameraModifier::UDakotaGliderCameraModifier()
{
    Priority = 250;
    bExclusive = false;
    AlphaInTime = 0.2f;
    AlphaOutTime = 0.25f;
    Alpha = 0.f;
    bDisabled = true;
}

void UDakotaGliderCameraModifier::SetEquipment(ADakotaGliderEquipment* Equipment)
{
    if(SourceEquipment.Get() != Equipment) LookTracking = false;
    SourceEquipment = Equipment;
    TrackedPlayer = Equipment ? Equipment->GetInstigatorCharacter() : nullptr;
}

void UDakotaGliderCameraModifier::ReleaseEquipment(ADakotaGliderEquipment* Equipment)
{
    if(SourceEquipment.Get() == Equipment)
    {
        SourceEquipment.Reset();
        LookTracking = false;
    }
    // Keep the last correction and player during blend-out; the camera owns this object.
}

FRotator UDakotaGliderCameraModifier::AdvanceLookOffset(const FRotator& Offset,const FRotator& InputDelta)
{
    // Clamp before wrapping angles: overshoot must not turn into a backward view,
    // or accumulate hidden input that has to be unwound at the stops.
    return FRotator(FMath::Clamp(Offset.Pitch+InputDelta.Pitch,-90.0,90.0),
        FMath::Clamp(Offset.Yaw+InputDelta.Yaw,-90.0,90.0),0.f);
}

FQuat UDakotaGliderCameraModifier::ComposeFlightView(const FQuat& CameraFrame,const FRotator& Offset)
{
    return (CameraFrame * AdvanceLookOffset(Offset,FRotator::ZeroRotator).Quaternion()).GetNormalized();
}

FQuat UDakotaGliderCameraModifier::BlendCorrection(const FQuat& Correction,const FQuat& View,float Weight)
{
    return (FQuat::Slerp(FQuat::Identity,Correction,FMath::Clamp(Weight,0.f,1.f)) * View).GetNormalized();
}

FRotator UDakotaGliderCameraModifier::MakeExitControlRotation(const FRotator& CameraView)
{
    FRotator Result = CameraView.GetNormalized();
    Result.Roll = 0.f;
    return Result;
}

void UDakotaGliderCameraModifier::FinishFlightView()
{
    auto* Player = TrackedPlayer.Get();
    if((!LookTracking && !FlightActive) || !Player || !Player->IsLocallyControlled()
        || !Player->IsAliveAndWell() || Player->IsRagdolled() || Player->IsDrivingVehicle()
        || !CameraOwner || GetViewTarget() != Player) return;
    auto* Controller = Cast<APlayerController>(Player->GetController());
    if(!Controller) return;
    // Use the view actually on screen, including any deployment blend. Removing
    // roll keeps its forward vector and compass heading exactly the same.
    const FRotator CameraView = CameraOwner->GetCameraRotation();
    const FRotator NormalView = MakeExitControlRotation(CameraView);
    Controller->SetControlRotation(NormalView);
    Player->SetActorRotation(FRotator(0.f,NormalView.Yaw,0.f));
    LastCorrection = (CameraView.Quaternion() * NormalView.Quaternion().Inverse()).GetNormalized();
    Alpha = 1.f;
    FlightActive = false;
    LookTracking = false;
}

bool UDakotaGliderCameraModifier::ProcessViewRotation(AActor* ViewTarget,float DeltaTime,FRotator& OutViewRotation,FRotator& OutDeltaRot)
{
    FQuat CameraFrame;
    auto* Equipment = SourceEquipment.Get();
    if(!TrackedPlayer.IsValid() || ViewTarget != TrackedPlayer.Get()
        || !Equipment || !Equipment->GetLocalFlightCameraFrame(CameraFrame))
    {
        LookTracking = false;
        return false;
    }
    if(!LookTracking)
    {
        LookOffset = FRotator::ZeroRotator;
        LookTracking = true;
    }
    // Use the game's sensitivity/inversion/controller processing, but integrate
    // only input into local look. Changes in the glider's heading are not input.
    LookOffset = AdvanceLookOffset(LookOffset,OutDeltaRot);
    FRotator Target = ComposeFlightView(CameraFrame,LookOffset).Rotator();
    Target.Roll = 0.f;
    // Keep the native control direction near the rendered view for the camera
    // origin and interaction traces. Rendered roll is applied after native limits.
    const float Dt = FMath::Max(DeltaTime,0.f);
    const float RemainingBlend = AlphaInTime * (1.f-Alpha);
    const float Weight = RemainingBlend > Dt ? Dt/RemainingBlend : 1.f;
    OutViewRotation = FQuat::Slerp(OutViewRotation.Quaternion(),Target.Quaternion(),Weight).Rotator();
    OutViewRotation.Roll = 0.f;
    OutDeltaRot = FRotator::ZeroRotator;
    return false;
}

float UDakotaGliderCameraModifier::GetTargetAlpha()
{
    return FlightActive ? 1.f : 0.f;
}

bool UDakotaGliderCameraModifier::ModifyCamera(float DeltaTime,FMinimalViewInfo& InOutPOV)
{
    // Do not carry glider tilt into a vehicle, spectator, photo, or other view target.
    if(!TrackedPlayer.IsValid() || GetViewTarget() != TrackedPlayer.Get())
    {
        FlightActive = false;
        LookTracking = false;
        Alpha = 0.f;
        DisableModifier(true);
        return false;
    }
    FQuat CameraFrame;
    auto* Equipment = SourceEquipment.Get();
    FlightActive = Equipment && Equipment->GetLocalFlightCameraFrame(CameraFrame);
    if(FlightActive)
    {
        if(!LookTracking)
        {
            LookOffset = FRotator::ZeroRotator;
            LookTracking = true;
        }
        const FQuat Target = ComposeFlightView(CameraFrame,LookOffset);
        // Correct native pitch limits and apply bank after the game has built
        // its camera. Native camera effects remain relative to this view.
        const FQuat Control = TrackedPlayer->GetControlRotation().Quaternion();
        LastCorrection = (Target * Control.Inverse()).GetNormalized();
    }
    else LookTracking = false;
    UpdateAlpha(FMath::Max(DeltaTime,0.f));
    if(Alpha > 0.f)
        InOutPOV.Rotation = BlendCorrection(LastCorrection,InOutPOV.Rotation.Quaternion(),Alpha).Rotator();
    else
        DisableModifier(true);
    // Native camera location and FOV remain intact.
    return false;
}
