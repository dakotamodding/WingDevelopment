#include "WingHUDInput.h"
#include "DakotaGliderTelemetryWidget.h"
#include "FGInputLibrary.h"
#include "InputAction.h"
#include "InputModifiers.h"

namespace
{
    FString KeyName(const FKey& Key)
    {
        if(!Key.IsValid()) return TEXT("UNBOUND");
        if(Key==EKeys::SpaceBar) return TEXT("SPACE");
        if(Key==EKeys::LeftControl) return TEXT("L CTRL");
        if(Key==EKeys::RightControl) return TEXT("R CTRL");
        if(Key==EKeys::LeftShift) return TEXT("L SHIFT");
        if(Key==EKeys::RightShift) return TEXT("R SHIFT");
        if(Key==EKeys::LeftAlt) return TEXT("L ALT");
        if(Key==EKeys::RightAlt) return TEXT("R ALT");
        if(Key==EKeys::LeftMouseButton) return TEXT("LMB");
        if(Key==EKeys::RightMouseButton) return TEXT("RMB");
        if(Key==EKeys::MiddleMouseButton) return TEXT("MMB");
        if(Key==EKeys::ThumbMouseButton) return TEXT("MOUSE 4");
        if(Key==EKeys::ThumbMouseButton2) return TEXT("MOUSE 5");
        if(Key==EKeys::MouseScrollUp) return TEXT("WHEEL UP");
        if(Key==EKeys::MouseScrollDown) return TEXT("WHEEL DOWN");
        if(Key==EKeys::Up) return TEXT("UP");
        if(Key==EKeys::Down) return TEXT("DOWN");
        if(Key==EKeys::Left) return TEXT("LEFT");
        if(Key==EKeys::Right) return TEXT("RIGHT");
        return Key.GetDisplayName().ToString().ToUpper();
    }

    FString Chord(const FKey& Key,const TArray<FKey>& Modifiers)
    {
        TArray<FString> Parts;
        for(const FKey& Modifier:Modifiers) if(Modifier.IsValid()) Parts.AddUnique(KeyName(Modifier));
        Parts.AddUnique(KeyName(Key));
        return FString::Join(Parts,TEXT(" + "));
    }

    bool IsKeyboardOrMouseButton(const FKey& Key)
    {
        return Key.IsValid() && !Key.IsGamepadKey() && !Key.IsAxis1D() && !Key.IsAxis2D() && !Key.IsAxis3D();
    }

    FString Join(const TArray<FString>& Keys)
    {
        return Keys.IsEmpty()?FString(TEXT("UNBOUND")):FString::Join(Keys,TEXT(" / "));
    }

    // Classify the static axis transforms without invoking ModifyRaw on live
    // modifiers: smoothers and other stateful modifiers must never tick for HUD work.
    FVector TransformDirection(FVector Direction,const TArray<TObjectPtr<UInputModifier>>& Modifiers)
    {
        for(const UInputModifier* Modifier:Modifiers)
        {
            if(const auto* Negate=Cast<UInputModifierNegate>(Modifier))
            {
                if(Negate->bX) Direction.X=-Direction.X;
                if(Negate->bY) Direction.Y=-Direction.Y;
                if(Negate->bZ) Direction.Z=-Direction.Z;
            }
            else if(const auto* Scalar=Cast<UInputModifierScalar>(Modifier)) Direction*=Scalar->Scalar;
            else if(const auto* Swizzle=Cast<UInputModifierSwizzleAxis>(Modifier))
            {
                switch(Swizzle->Order)
                {
                case EInputAxisSwizzle::YXZ:Swap(Direction.X,Direction.Y);break;
                case EInputAxisSwizzle::ZYX:Swap(Direction.X,Direction.Z);break;
                case EInputAxisSwizzle::XZY:Swap(Direction.Y,Direction.Z);break;
                case EInputAxisSwizzle::YZX:Direction=FVector(Direction.Y,Direction.Z,Direction.X);break;
                case EInputAxisSwizzle::ZXY:Direction=FVector(Direction.Z,Direction.X,Direction.Y);break;
                }
            }
        }
        return Direction;
    }
}

void WingHUDInput::Read(const TArray<FEnhancedActionKeyMapping>& Mappings,APlayerController* Controller,
    const UInputAction* Movement,const UInputAction* Jump,const UInputAction* Crouch,
    const UInputAction* Sprint,FWingTelemetryReadout& Out)
{
    TArray<FString> Forward,Backward,Left,Right,JumpKeys,CrouchKeys,SprintKeys;
    for(const FEnhancedActionKeyMapping& Mapping:Mappings)
    {
        if(!Mapping.Action || (Mapping.Action!=Movement && Mapping.Action!=Jump && Mapping.Action!=Crouch && Mapping.Action!=Sprint)) continue;
        FKey Key=Mapping.Key;
        TArray<FKey> Modifiers;
        const FName Name=Mapping.GetMappingName();
        if(Controller && !Name.IsNone())
        {
            FKey CurrentKey;TArray<FKey> CurrentModifiers;
            if(UFGInputLibrary::GetCurrentMappingForAction(Controller,Name,CurrentKey,CurrentModifiers)
                && (!CurrentKey.IsValid() || IsKeyboardOrMouseButton(CurrentKey)))
            {
                Key=CurrentKey;Modifiers=MoveTemp(CurrentModifiers);
            }
        }
        if(!IsKeyboardOrMouseButton(Key)) continue;
        const FString Label=Chord(Key,Modifiers);
        if(Mapping.Action==Jump) JumpKeys.AddUnique(Label);
        if(Mapping.Action==Crouch) CrouchKeys.AddUnique(Label);
        if(Mapping.Action==Sprint) SprintKeys.AddUnique(Label);
        if(Mapping.Action==Movement)
        {
            // Satisfactory's action uses X for forward, Y for right.
            FVector Direction=TransformDirection(FVector(1,0,0),Mapping.Modifiers);
            Direction=TransformDirection(Direction,Movement->Modifiers);
            if(Direction.X>.001) Forward.AddUnique(Label);
            if(Direction.X<-.001) Backward.AddUnique(Label);
            if(Direction.Y>.001) Right.AddUnique(Label);
            if(Direction.Y<-.001) Left.AddUnique(Label);
        }
    }
    Out.JumpKey=Join(JumpKeys);Out.CrouchKey=Join(CrouchKeys);Out.BoostKey=Join(SprintKeys);
    Out.PitchKeys=Join(Forward)+TEXT(" / ")+Join(Backward);
    Out.TurnKeys=Join(Left)+TEXT(" / ")+Join(Right);
    Out.MoveKeys=Join(Forward)+TEXT(" / ")+Join(Left)+TEXT(" / ")+Join(Backward)+TEXT(" / ")+Join(Right);
}

#if WITH_EDITOR
FString WingHUDInput::RunChecks()
{
    auto* Move=NewObject<UInputAction>();Move->ValueType=EInputActionValueType::Axis2D;
    auto* Jump=NewObject<UInputAction>();auto* Crouch=NewObject<UInputAction>();auto* Sprint=NewObject<UInputAction>();
    auto* Negate=NewObject<UInputModifierNegate>();
    auto* Swizzle=NewObject<UInputModifierSwizzleAxis>();
    TArray<FEnhancedActionKeyMapping> Mappings;
    auto Add=[&](const UInputAction* Action,FKey Key,TArray<TObjectPtr<UInputModifier>> Mods={})
    {
        auto& Mapping=Mappings.AddDefaulted_GetRef();Mapping.Action=Action;Mapping.Key=Key;Mapping.Modifiers=MoveTemp(Mods);
    };
    Add(Move,EKeys::W);Add(Move,EKeys::S,{Negate});Add(Move,EKeys::D,{Swizzle});Add(Move,EKeys::A,{Swizzle,Negate});
    Add(Jump,EKeys::SpaceBar);Add(Crouch,EKeys::C);Add(Sprint,EKeys::LeftShift);
    bool Passed=true;int32 Checks=0;FString Report;
    const auto Check=[&](bool Value,const TCHAR* Name){++Checks;if(!Value){Passed=false;Report+=FString(TEXT("FAIL: "))+Name+TEXT("\n");}};
    FWingTelemetryReadout Data;
    Read(Mappings,nullptr,Move,Jump,Crouch,Sprint,Data);
    Check(Data.PitchKeys==TEXT("W / S") && Data.TurnKeys==TEXT("A / D"),TEXT("default direction mapping"));
    Check(Data.MoveKeys==TEXT("W / A / S / D"),TEXT("hover movement directions"));
    Check(Data.JumpKey==TEXT("SPACE") && Data.CrouchKey==TEXT("C") && Data.BoostKey==TEXT("L SHIFT"),TEXT("default action keys"));
    Mappings[0].Key=EKeys::I;Mappings[1].Key=EKeys::K;Mappings[2].Key=EKeys::L;Mappings[3].Key=EKeys::J;
    Mappings[4].Key=EKeys::ThumbMouseButton2;Mappings[5].Key=EKeys::RightControl;Mappings[6].Key=EKeys::RightShift;
    Read(Mappings,nullptr,Move,Jump,Crouch,Sprint,Data);
    Check(Data.PitchKeys==TEXT("I / K") && Data.TurnKeys==TEXT("J / L") && Data.MoveKeys==TEXT("I / J / K / L"),TEXT("rebound movement snapshot"));
    Check(Data.JumpKey==TEXT("MOUSE 5") && Data.CrouchKey==TEXT("R CTRL") && Data.BoostKey==TEXT("R SHIFT"),TEXT("mouse and side-specific keys"));
    Add(Jump,EKeys::SpaceBar);Add(Jump,EKeys::SpaceBar);Add(Jump,EKeys::Gamepad_FaceButton_Bottom);
    Read(Mappings,nullptr,Move,Jump,Crouch,Sprint,Data);
    Check(Data.JumpKey==TEXT("MOUSE 5 / SPACE"),TEXT("alternate bindings and deduplication"));
    Check(Chord(EKeys::E,{EKeys::LeftControl})==TEXT("L CTRL + E"),TEXT("modifier chord formatting"));
    Mappings[4].Key=EKeys::Invalid;Mappings.SetNum(7);
    Read(Mappings,nullptr,Move,Jump,Crouch,Sprint,Data);
    Check(Data.JumpKey==TEXT("UNBOUND"),TEXT("unbound action does not invent a key"));
    Read({},nullptr,Move,Jump,Crouch,Sprint,Data);
    Check(Data.PitchKeys==TEXT("UNBOUND / UNBOUND") && Data.JumpKey==TEXT("UNBOUND"),TEXT("empty mappings do not invent WASD"));
    return FString(Passed?TEXT("PASS"):TEXT("FAIL"))+FString::Printf(TEXT(": %d key-binding checks\n"),Checks)+Report;
}
#endif
