#include "DakotaGliderEquipment.h"
#include "WingDevelopmentLog.h"
#include "DakotaGliderMovement.h"
#include "DakotaGliderPhysics.h"
#include "DakotaGliderTelemetryWidget.h"
#include "WingHUDInput.h"
#include "DakotaGliderSettings.h"
#include "DakotaGliderCameraModifier.h"
#include "DakotaGliderVisualComponent.h"
#include "DakotaGliderJetpackVisualComponent.h"
#include "DakotaGliderAudioComponent.h"
#include "DakotaGliderCollisionComponent.h"
#include "WingAdaComponent.h"
#include "VectorWingComponent.h"
#include "DakotaGliderWingLayout.h"
#include "Camera/PlayerCameraManager.h"
#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Animation/AnimSequence.h"
#include "DakotaGliderWingAnimInstance.h"
#include "Engine/Engine.h"
#include "EnhancedPlayerInput.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ADakotaGliderEquipment::ADakotaGliderEquipment()
{
    mEquipmentSlot = EEquipmentSlot::ES_BACK;
    mAttachSocket = TEXT("Root");
    mNeedsDefaultEquipmentMappingContext = false;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    bReplicates = true;
    auto* VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("GliderRoot"));
    SetRootComponent(VisualRoot);
    FlightAudio=CreateDefaultSubobject<UDakotaGliderAudioComponent>(TEXT("FlightAudio"));
    WingMount = CreateDefaultSubobject<USceneComponent>(TEXT("WingMount"));
    WingMount->SetupAttachment(VisualRoot);
    ExpandableWings = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ExpandableWings"));
    ExpandableWings->SetupAttachment(WingMount);
    ExpandableWings->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ExpandableWings->SetGenerateOverlapEvents(false);
    ExpandableWings->SetCanEverAffectNavigation(false);
    ExpandableWings->SetAnimInstanceClass(UDakotaGliderWingAnimInstance::StaticClass());
    ExpandableWings->PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    ExpandableWings->SetComponentTickEnabled(false);
    ExpandableWings->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    ExpandableWings->bEnableUpdateRateOptimizations = false;
    ExpandableWings->bComponentUseFixedSkelBounds = true;
    LeftWingHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LeftWingHinge"));
    RightWingHinge = CreateDefaultSubobject<USceneComponent>(TEXT("RightWingHinge"));
    LeftWingHinge->SetupAttachment(WingMount);
    RightWingHinge->SetupAttachment(WingMount);
    LeftWingHinge->SetRelativeLocation(FVector(0,-DakotaGliderWingLayout::HingeOffset,0));
    RightWingHinge->SetRelativeLocation(FVector(0,DakotaGliderWingLayout::HingeOffset,0));
    FoldedPack = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FoldedPack"));
    LeftMountBracket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftMountBracket"));
    RightMountBracket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightMountBracket"));
    LeftWing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftWing"));
    RightWing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightWing"));
    FoldedPack->SetupAttachment(WingMount);
    LeftMountBracket->SetupAttachment(WingMount);
    RightMountBracket->SetupAttachment(WingMount);
    LeftWing->SetupAttachment(LeftWingHinge);
    RightWing->SetupAttachment(RightWingHinge);
    FlightVisuals = CreateDefaultSubobject<UDakotaGliderVisualComponent>(TEXT("FlightVisuals"));
    JetpackVisuals = CreateDefaultSubobject<UDakotaGliderJetpackVisualComponent>(TEXT("JetpackVisuals"));
    VectorFlight = CreateDefaultSubobject<UVectorWingComponent>(TEXT("VectorFlight"));
    JetpackVisuals->AddTickPrerequisiteComponent(FlightVisuals);
    JetpackVisuals->AddTickPrerequisiteActor(this);
    ExpandableWings->AddTickPrerequisiteComponent(FlightVisuals);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    for (auto* Mesh : {FoldedPack.Get(),LeftMountBracket.Get(),RightMountBracket.Get(),LeftWing.Get(),RightWing.Get()})
    {
        Mesh->SetStaticMesh(Cube.Object);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        // Retain the serialized native components for Blueprint compatibility.
        // The skeletal assembly replaces all of the old placeholder geometry.
        Mesh->SetHiddenInGame(true);
        Mesh->SetCastShadow(false);
    }
    FoldedPack->SetRelativeScale3D(FVector(0.35,0.45,0.15));
    FoldedPack->SetRelativeLocation(FVector(-10,0,0));
    LeftMountBracket->SetRelativeLocation(FVector(-10,-22,-4));
    RightMountBracket->SetRelativeLocation(FVector(-10,22,-4));
    for(auto* Bracket : {LeftMountBracket.Get(),RightMountBracket.Get()})
        Bracket->SetRelativeScale3D(FVector(0.16,0.12,0.1));
    LeftWing->SetRelativeScale3D(FVector(1,-1,1));
    SetWingOpenAmount(0.f);
    WingMount->SetVisibility(false,true);
    static ConstructorHelpers::FObjectFinder<UAnimSequence> TubePose(TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/HypertubeIdle_02.HypertubeIdle_02"));
    FlightPose = TubePose.Object;
    static ConstructorHelpers::FObjectFinder<UInputAction> Jump(TEXT("/Game/FactoryGame/Inputs/Player/Movement/IA_Jump.IA_Jump"));
    static ConstructorHelpers::FObjectFinder<UInputAction> Crouch(TEXT("/Game/FactoryGame/Inputs/Player/Movement/IA_Crouch.IA_Crouch"));
    static ConstructorHelpers::FObjectFinder<UInputAction> Movement(TEXT("/Game/FactoryGame/Inputs/Player/Movement/IA_MovementAxis.IA_MovementAxis"));
    JumpAction=Jump.Object; CrouchAction=Crouch.Object;
    MovementAction=Movement.Object;
    static ConstructorHelpers::FObjectFinder<UInputAction> Sprint(TEXT("/Game/FactoryGame/Inputs/Player/Movement/IA_Sprint.IA_Sprint"));
    BoostAction=Sprint.Object;
}

void ADakotaGliderEquipment::BeginPlay()
{
    Super::BeginPlay();
    for(auto* Mesh : {FoldedPack.Get(),LeftMountBracket.Get(),RightMountBracket.Get(),LeftWing.Get(),RightWing.Get()})
    {
        Mesh->SetHiddenInGame(true);
        Mesh->SetStaticMesh(nullptr);
    }
    FlightAudio->SetAudioMount(WingMount);
    ExpandableWings->SetSkeletalMeshAsset(ExpandableWingMesh);
    ExpandableWings->SetAnimInstanceClass(UDakotaGliderWingAnimInstance::StaticClass());
    ExpandableWings->PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    ExpandableWings->AddTickPrerequisiteComponent(FlightVisuals);
    ExpandableWings->SetComponentTickEnabled(IsEquipped());
    SetWingOpenAmount(0.f);
    UpdateVisuals(GetInstigatorCharacter());
}

void ADakotaGliderEquipment::Equip(AFGCharacterPlayer* Character)
{
    Super::Equip(Character);
    InputPrimed=false;
    if(Character)
    {
        if(auto* Move=Cast<UFGCharacterMovementComponent>(Character->GetCharacterMovement()))
        {
            GlideMode=Cast<UDakotaGliderMovement>(Move->RegisterModularMovementMode(UDakotaGliderMovement::StaticClass()));
            Move->AddTickPrerequisiteActor(this);
        }
        SetActorTickEnabled(true);
        ResumeFlightPresentation();
        SetWingOpenAmount(0.f);
        UE_LOG(LogWingDevelopment,Verbose,TEXT("equipped; modular mode %s"),GlideMode?TEXT("registered"):TEXT("unavailable"));
    }
    UpdateVisuals(Character);
}

void ADakotaGliderEquipment::UnEquip()
{
    VectorFlight->ReleasePower();
    FlightMovementAuthority.Restore();
    if(HasAuthority() && PoweredWings) FlushItemState();
    FlightAudio->StopAll();
    RequestGliding(false);
    FlightVisuals->FinishPresentation(true);
    FlightVisuals->SetComponentTickEnabled(false);
    JetpackVisuals->SetComponentTickEnabled(false);
    JetpackVisuals->ReleaseVisuals();
    ExpandableWings->SetComponentTickEnabled(false);
    WingMount->AttachToComponent(GetRootComponent(),FAttachmentTransformRules::KeepRelativeTransform);
    WingMount->SetVisibility(false,true);
    ReleaseFlightCamera();
    RemoveTelemetry();
    if(auto* Character=GetInstigatorCharacter()) if(auto* Move=Character->GetCharacterMovement()) Move->RemoveTickPrerequisiteActor(this);
    SetActorTickEnabled(false);
    VisualsSuppressedByVehicle=false;
    GlideMode=nullptr;
    Super::UnEquip();
}

void ADakotaGliderEquipment::DisableEquipment()
{
    VectorFlight->ReleasePower();
    FlightMovementAuthority.Restore();
    if(HasAuthority() && PoweredWings) FlushItemState();
    FlightAudio->StopAll();
    RequestGliding(false);
    FlightVisuals->FinishPresentation(true);
    FlightVisuals->SetComponentTickEnabled(false);
    JetpackVisuals->SetComponentTickEnabled(false);
    JetpackVisuals->ReleaseVisuals();
    ExpandableWings->SetComponentTickEnabled(false);
    WingMount->SetVisibility(false,true);
    ReleaseFlightCamera();
    RemoveTelemetry();
    Super::DisableEquipment();
}

void ADakotaGliderEquipment::EndPlay(const EEndPlayReason::Type Reason)
{
    VectorFlight->ReleasePower();
    FlightMovementAuthority.Restore();
    FlightAudio->StopAll();
    ApplyGliding(false,FRotator::ZeroRotator);
    FlightVisuals->FinishPresentation(true);
    ReleaseFlightCamera();
    RemoveTelemetry();
    if(auto* Character=GetInstigatorCharacter()) if(auto* Move=Character->GetCharacterMovement()) Move->RemoveTickPrerequisiteActor(this);
    JetpackVisuals->ReleaseVisuals();
    Super::EndPlay(Reason);
}

bool ADakotaGliderEquipment::CanDeploy() const
{
    const auto* Character=GetInstigatorCharacter();
    const auto* Move=Character?Character->GetCharacterMovement():nullptr;
    return Character && Character->IsAliveAndWell() && !Character->IsRagdolled() && !Character->IsDrivingVehicle()
        && Character->GetEquipmentInSlot(EEquipmentSlot::ES_BACK)==this
        && Move && ((IsHovering() && !Move->IsSwimming()
            && (Move->IsFalling() || Move->IsMovingOnGround()))
            || (Move->IsFalling() && Move->Velocity.Z < -20.f));
}

bool ADakotaGliderEquipment::ApplyGliding(bool Desired,const FRotator& Aim)
{
    auto* Character=GetInstigatorCharacter();
    auto* Move=Character?Cast<UFGCharacterMovementComponent>(Character->GetCharacterMovement()):nullptr;
    const bool WasGliding=bGliding;
    if(Desired)
    {
        if(!Move || !GlideMode || (!WasGliding && !CanDeploy())) return false;
        const bool AlreadyFlying=GlideMode->IsActiveMovementMode();
        if(!AlreadyFlying)
        {
            AirbrakeArmed=false;
            Airbraking=false;
            const float Heading=Move->Velocity.SizeSquared2D()>100.f ? Move->Velocity.Rotation().Yaw : Character->GetActorRotation().Yaw;
            GlideMode->BeginFlight(Heading);
            GlideMode->SetHoverRequested(IsHovering());
        }
        if(!IsHovering()) CaptureFlightRotation(Character);
        if(Move->GetCurrentModularMovementMode()!=GlideMode || !GlideMode->IsActiveMovementMode())
            if(!Move->SetModularMovementMode(GlideMode)) {RestoreFlightRotation();return false;}
        bGliding=true;
        if(IsHovering()) OnVectorModeChanged();
        FlightMovementAuthority.Enable(Move,HasAuthority());
        RefreshSharedResearch();
        // Vehicles may DisableEquipment without a later Equip call. Deployment
        // must resume the components that own third-person entry and animation.
        ResumeFlightPresentation();
    }
    else
    {
        if((WasGliding || RotationCaptured) && FlightCameraModifier) FlightCameraModifier->FinishFlightView();
        UWingAdaComponent::ResetFlight(Character);
        bGliding=false;
        if(GlideMode) GlideMode->SetHoverRequested(false);
        VectorFlight->Stop();
        WantsBoost=false;FuelBoostActive=false;Airbraking=false;AirbrakeArmed=false;
        if(HasAuthority() && PoweredWings) FlushItemState();
        FlightVisuals->FinishPresentation();
        if(Move && GlideMode && GlideMode->IsActiveMovementMode()) Move->SetMovementMode(MOVE_Falling);
        RestoreFlightRotation();
    }
    UpdateVisuals(Character);
    if(bGliding && GlideMode) ApplyFlightAttitude(GlideMode->GetFlightAttitude());
    UpdateFlightEquipmentRestrictions();
    if(bGliding) EnsureFlightCamera();
    if(WasGliding!=bGliding)
    {
        ForceNetUpdate();
        UE_LOG(LogWingDevelopment,Verbose,TEXT("%s"),bGliding?TEXT("deployed"):TEXT("retracted"));
    }
    return true;
}

void ADakotaGliderEquipment::RequestGliding(bool Desired)
{
    auto* Character=GetInstigatorCharacter();
    if(!Character || (!Character->IsLocallyControlled() && !HasAuthority())) return;
    const FRotator Aim=Character->GetControlRotation();
    if(ApplyGliding(Desired,Aim) && !HasAuthority()) Server_SetGliding(Desired,Aim,IsHovering());
}

void ADakotaGliderEquipment::Server_SetGliding_Implementation(bool Desired,FRotator Aim,bool Hover)
{
    if(Aim.ContainsNaN()) {Client_DeploymentRejected();return;}
    if(!bGliding && VectorWings) VectorFlight->SetHovering(Desired && Hover);
    if(!ApplyGliding(Desired,Aim))
    {
        if(!bGliding) VectorFlight->Stop();
        Client_DeploymentRejected();
    }
}

void ADakotaGliderEquipment::Client_DeploymentRejected_Implementation()
{
    ApplyGliding(false,FRotator::ZeroRotator);
}

void ADakotaGliderEquipment::StopFromMovement()
{
    RequestGliding(false);
}

void ADakotaGliderEquipment::OnRep_Gliding()
{
    if(bGliding) ResumeFlightPresentation();
    auto* Character=GetInstigatorCharacter();
    UpdateVisuals(Character);
    UpdateFlightEquipmentRestrictions();
    if(Character && Character->IsLocallyControlled()) ApplyGliding(bGliding,Character->GetControlRotation());
}

void ADakotaGliderEquipment::OnCharacterMovementModeChanged(ACharacter* Character,EMovementMode PreviousMode,uint8 PreviousCustom)
{
    Super::OnCharacterMovementModeChanged(Character,PreviousMode,PreviousCustom);
    if(bGliding && GlideMode && !GlideMode->IsActiveMovementMode())
    {
        if(FlightCameraModifier) FlightCameraModifier->FinishFlightView();
        bGliding=false;
        VectorFlight->Stop();
        FlightVisuals->FinishPresentation();
        RestoreFlightRotation();
        UpdateVisuals(GetInstigatorCharacter());
        if(HasAuthority()) ForceNetUpdate();
    }
}

void ADakotaGliderEquipment::UpdateVisuals(const AFGCharacterPlayer* Character)
{
    const bool InVehicle=Character && Character->IsDrivingVehicle();
    const bool Visible=IsEquipped() && !InVehicle;
    if(VisualsSuppressedByVehicle && Visible)
    {
        // Native vehicle entry can suspend presentation without unequipping.
        // Restart the mount and animation ticks when the player leaves the seat.
        ResumeFlightPresentation();
    }
    VisualsSuppressedByVehicle=InVehicle;
    WingMount->SetVisibility(Visible,true);
}

void ADakotaGliderEquipment::ResumeFlightPresentation()
{
    FlightVisuals->ResumePresentation();
    FlightVisuals->SetComponentTickEnabled(true);
    JetpackVisuals->SetComponentTickEnabled(PoweredWings);
    ExpandableWings->SetComponentTickEnabled(true);
}

bool ADakotaGliderEquipment::IsHovering() const
{
    return VectorWings && VectorFlight && VectorFlight->IsHovering();
}

bool ADakotaGliderEquipment::HasHoverSupport() const
{
    return IsHovering() && VectorFlight->HasSupport();
}

float ADakotaGliderEquipment::GetCharacterUseDistanceOverride() const
{
    return bGliding && IsHovering() ? 2000.f : Super::GetCharacterUseDistanceOverride();
}

void ADakotaGliderEquipment::OnVectorModeChanged()
{
    if(!bGliding) return;
    auto* Character=GetInstigatorCharacter();
    if(!Character || !Character->IsAliveAndWell() || Character->IsDrivingVehicle() || Character->IsRagdolled()) return;
    if(IsHovering()) UWingAdaComponent::ResetFlight(Character);
    WantsBoost=false;
    Airbraking=false;
    AirbrakeArmed=false;
    if(IsHovering())
    {
        if(FlightCameraModifier) FlightCameraModifier->FinishFlightView();
        FlightVisuals->FinishPresentation();
        RestoreFlightRotation();
        if(Character->IsLocallyControlled())
            Character->TransitionToCameraMode(ECameraMode::ECM_FirstPerson);
    }
    else
    {
        CaptureFlightRotation(Character);
        ResumeFlightPresentation();
    }
    FlightMovementAuthority.Enable(Character->GetCharacterMovement(),HasAuthority());
    UpdateFlightEquipmentRestrictions();
}

void ADakotaGliderEquipment::SetWingOpenAmount(float Amount)
{
    const float Open = FMath::Clamp(Amount,0.f,1.f);
    if(GetNetMode()==NM_DedicatedServer || !WingDeployment || !ExpandableWings->GetSkeletalMeshAsset()) return;
    auto* Pose=Cast<UDakotaGliderWingAnimInstance>(ExpandableWings->GetAnimInstance());
    if(!Pose)
    {
        ExpandableWings->SetAnimInstanceClass(UDakotaGliderWingAnimInstance::StaticClass());
        Pose=Cast<UDakotaGliderWingAnimInstance>(ExpandableWings->GetAnimInstance());
    }
    if(Pose)
    {
        Pose->Deployment=WingDeployment;
        Pose->OpenAmount=Open;
    }
    // The normal skeletal-component tick evaluates and uploads this pose after
    // FlightVisuals updates the blend and back mount. No manual zero-time ticks.

}

void ADakotaGliderEquipment::RemoveTelemetry()
{
    if(TelemetryWidget) TelemetryWidget->RemoveFromParent();
    TelemetryWidget=nullptr;
}

void ADakotaGliderEquipment::ApplyFlightAttitude(const FQuat& Attitude)
{
    if(!bGliding) return;
    if(HasAuthority()) ReplicatedFlightAttitude = Attitude.Rotator();
}

FQuat ADakotaGliderEquipment::GetPresentationAttitude() const
{
    const auto* Character = GetInstigatorCharacter();
    if(GlideMode && Character && (HasAuthority() || Character->IsLocallyControlled())) return GlideMode->GetFlightAttitude();
    return ReplicatedFlightAttitude.Quaternion();
}

bool ADakotaGliderEquipment::GetLocalFlightCameraFrame(FQuat& OutFrame) const
{
    const auto* Character=GetInstigatorCharacter();
    if(!IsGliding() || !GlideMode || !Character || !Character->IsLocallyControlled()
        || !Character->IsAliveAndWell() || Character->IsRagdolled() || Character->IsDrivingVehicle()) return false;
    OutFrame=GlideMode->GetFlightCameraFrame();
    return true;
}

void ADakotaGliderEquipment::EnsureFlightCamera()
{
    auto* Character=GetInstigatorCharacter();
    auto* PC=Character?Cast<APlayerController>(Character->GetController()):nullptr;
    auto* Camera=PC?PC->PlayerCameraManager.Get():nullptr;
    if(!Character || !Character->IsLocallyControlled() || !Camera) return;
    if(FlightCameraModifier && FlightCameraModifier->GetOuter()!=Camera) ReleaseFlightCamera();
    if(!FlightCameraModifier)
    {
        auto* Existing=Camera->FindCameraModifierByClass(UDakotaGliderCameraModifier::StaticClass());
        FlightCameraModifier=Cast<UDakotaGliderCameraModifier>(Existing?Existing:Camera->AddNewCameraModifier(UDakotaGliderCameraModifier::StaticClass()));
        if(FlightCameraModifier) FlightCameraModifier->SetEquipment(this);
    }
    if(IsGliding() && FlightCameraModifier && Camera->GetViewTarget()==Character)
        FlightCameraModifier->EnableModifier();
}

void ADakotaGliderEquipment::ReleaseFlightCamera()
{
    if(FlightCameraModifier) FlightCameraModifier->ReleaseEquipment(this);
    FlightCameraModifier=nullptr;
}

void ADakotaGliderEquipment::CaptureFlightRotation(AFGCharacterPlayer* Character)
{
    auto* Move=Character?Character->GetCharacterMovement():nullptr;
    if(!Character || !Move || RotationCaptured) return;
    RotationCharacter=Character;
    SavedUseControllerYaw=Character->bUseControllerRotationYaw;
    SavedOrientToMovement=Move->bOrientRotationToMovement;
    SavedUseControllerDesiredRotation=Move->bUseControllerDesiredRotation;
    RotationCaptured=true;
    // The player owns this helper so a blocked restoration can finish after
    // unequipping/destroying the glider beneath a low ceiling.
    auto* Collision=Character->FindComponentByClass<UDakotaGliderCollisionComponent>();
    if(!Collision)
    {
        Collision=NewObject<UDakotaGliderCollisionComponent>(Character);
        Character->AddInstanceComponent(Collision);
        Collision->RegisterComponent();
    }
    FlightCollision=Collision;
    Collision->BeginFlight(this);
    Character->bUseControllerRotationYaw=false;
    Move->bOrientRotationToMovement=false;
    Move->bUseControllerDesiredRotation=false;
}

void ADakotaGliderEquipment::RestoreFlightRotation()
{
    FlightMovementAuthority.Restore();
    ReleaseFlightEquipmentRestrictions();
    if(auto* Collision=FlightCollision.Get()) Collision->EndFlight(this);
    FlightCollision.Reset();
    if(RotationCaptured)
    {
        if(auto* Character=RotationCharacter.Get())
        {
            Character->bUseControllerRotationYaw=SavedUseControllerYaw;
            if(auto* Move=Character->GetCharacterMovement())
            {
                Move->bOrientRotationToMovement=SavedOrientToMovement;
                Move->bUseControllerDesiredRotation=SavedUseControllerDesiredRotation;
            }
        }
    }
    RotationCaptured=false;
    RotationCharacter.Reset();
}

void ADakotaGliderEquipment::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateFlightEquipmentRestrictions();
    auto* Character=GetInstigatorCharacter();
    if(!Character) {FlightMovementAuthority.Restore();FlightAudio->StopAll();return;}
    if(HasAuthority()) UWingAdaComponent::Ensure(Character);
    VectorFlight->Update(DeltaSeconds);
    // The driven vehicle replicates independently of wing equip and flight state.
    if(VisualsSuppressedByVehicle || Character->IsDrivingVehicle()) UpdateVisuals(Character);
    if(!Character->IsAliveAndWell() || Character->IsRagdolled()) {RequestGliding(false);FlightAudio->StopAll();RemoveTelemetry();return;}
    if(Character->IsLocallyControlled())
    {
        EnsureFlightCamera();
        auto* PC=Cast<APlayerController>(Character->GetController());
        auto* Input=PC?Cast<UEnhancedPlayerInput>(PC->PlayerInput):nullptr;
        if(PC && Input)
        {
            const bool JumpHeld=VectorWings ? UVectorWingComponent::ReadJumpHeld(PC,JumpAction)
                : JumpAction && Input->GetActionValue(JumpAction).Get<bool>();
            const bool CrouchHeld=CrouchAction && Input->GetActionValue(CrouchAction).Get<bool>();
            const bool CanInput=!PC->IsMoveInputIgnored() && !PC->IsLookInputIgnored() && !PC->bShowMouseCursor
                && !Character->IsDrivingVehicle() && !UGameplayStatics::IsGamePaused(this);
            const FVector2D Movement=CanInput && MovementAction ? Input->GetActionValue(MovementAction).Get<FVector2D>() : FVector2D::ZeroVector;
            const auto* CharacterMove=Cast<UFGCharacterMovementComponent>(Character->GetCharacterMovement());
            const bool SprintHeld=CanInput && ((IsHovering() && CharacterMove && CharacterMove->GetWantsToSprint())
                || (BoostAction && Input->GetActionValue(BoostAction).Get<bool>()));
            const bool ConsumedJump=VectorWings && VectorFlight->HandleInput(DeltaSeconds,JumpHeld,CrouchHeld,CanInput,
                Movement,SprintHeld,Character->GetControlRotation().Yaw);
            if(InputPrimed && CanInput && !ConsumedJump && !IsHovering())
            {
                if(CrouchHeld && !WasCrouchHeld && bGliding) RequestGliding(false);
                else if(JumpHeld && !WasJumpHeld && !bGliding) RequestGliding(true);
            }
            if(IsGliding() && GlideMode)
            {
                // Require a release after the deployment press. The raw Space
                // fallback remains readable even when the native tube input
                // gate blocks the ordinary jump action during flight.
                const bool BrakeHeld=JumpHeld || (!VectorWings && PC->IsInputKeyDown(EKeys::SpaceBar));
                if(!BrakeHeld) AirbrakeArmed=true;
                const bool Brake=CanInput && !ConsumedJump && AirbrakeArmed && BrakeHeld;
                SetAirbraking(Brake);
                GlideMode->SetAirbrakeRequested(Brake);
                GlideMode->SetSteeringInput(DakotaGliderPhysics::FromMovementAction(Movement));
                const bool BoostHeld=!ConsumedJump && !Brake && PoweredWings && SprintHeld;
                GlideMode->SetBoostRequested(BoostHeld);
                SetBoostRequested(BoostHeld);
            }
            WasJumpHeld=JumpHeld;WasCrouchHeld=CrouchHeld;InputPrimed=true;
        }
        UpdateFuelAndResearch(DeltaSeconds);
        TelemetryElapsed+=DeltaSeconds;
        const bool DisplayText=ShowFlightTelemetry && UDakotaGliderSettings::IsWingTextVisible(
            UDakotaGliderSettings::GetWingTextMode(this),IsEquipped(),bGliding);
        if(!DisplayText && TelemetryWidget) RemoveTelemetry();
        if(DisplayText && PC && TelemetryElapsed>=0.1f)
        {
            TelemetryElapsed=0.f;
            const FVector Velocity=Character->GetVelocity();
            FWingTelemetryReadout Readout;
            Readout.Title=WingDisplayName.ToString();
            Readout.Speed=Velocity.Size()/100.f;
            Readout.VerticalSpeed=Velocity.Z/100.f;
            Readout.Flying=bGliding;
            Readout.Hovering=bGliding && IsHovering();
            Readout.Powered=PoweredWings || VectorWings;
            Readout.Vector=VectorWings;
            Readout.Grid=Readout.Hovering && VectorFlight && VectorFlight->HasGridPower();
            Readout.GridDistance=VectorFlight?VectorFlight->GetConnectionFraction():0.f;
            Readout.HasFuel=HasFlightFuel();
            Readout.Boosting=FuelBoostActive;
            Readout.Airbraking=Airbraking;
            if(const auto* PlayerInput=Cast<UEnhancedPlayerInput>(PC->PlayerInput))
            {
                WingHUDInput::Read(PlayerInput->GetEnhancedActionMappings(),PC,
                    MovementAction,JumpAction,CrouchAction,BoostAction,Readout);
            }
            if(!TelemetryWidget)
            {
                TelemetryWidget=CreateWidget<UDakotaGliderTelemetryWidget>(PC,UDakotaGliderTelemetryWidget::StaticClass());
                if(TelemetryWidget)
                {
                    TelemetryWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
                    TelemetryWidget->AddToPlayerScreen(20);
                    TelemetryWidget->SetPositionInViewport(FVector2D(24,160),false);
                    // A zero viewport size selects Slate autosizing. The root supplies width;
                    // wrapped controls and the mode-switch footer determine the height.
                    TelemetryWidget->SetDesiredSizeInViewport(FVector2D::ZeroVector);
                }
            }
            if(TelemetryWidget)
            {
                const float Scale=FMath::Max(.1f,UWidgetLayoutLibrary::GetViewportScale(this));
                const FVector2D Viewport=UWidgetLayoutLibrary::GetViewportSize(this)/Scale;
                TelemetryWidget->UpdateReadout(Readout,FMath::Min(480.f,Viewport.X-48.f));
            }
        }
        FlightAudio->UpdateFlightAudio(IsGliding(),Character->GetVelocity().Size(),DeltaSeconds);
    }
    else
    {
        UpdateFuelAndResearch(DeltaSeconds);
        FlightAudio->UpdateFlightAudio(IsGliding(),Character->GetVelocity().Size(),DeltaSeconds,false);
    }
}

void ADakotaGliderEquipment::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ADakotaGliderEquipment,bGliding);
    DOREPLIFETIME_CONDITION(ADakotaGliderEquipment,ReplicatedFlightAttitude,COND_SimulatedOnly);
    DOREPLIFETIME(ADakotaGliderEquipment,DragResearchLevel);
    DOREPLIFETIME(ADakotaGliderEquipment,SpeedResearchLevel);
    DOREPLIFETIME(ADakotaGliderEquipment,RemainingFuelSeconds);
    DOREPLIFETIME(ADakotaGliderEquipment,CurrentFuelIndex);
    DOREPLIFETIME(ADakotaGliderEquipment,SelectedFuelIndex);
    DOREPLIFETIME(ADakotaGliderEquipment,FuelBoostActive);
    DOREPLIFETIME(ADakotaGliderEquipment,Airbraking);
}
