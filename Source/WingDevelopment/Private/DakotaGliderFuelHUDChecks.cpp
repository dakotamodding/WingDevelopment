#include "DakotaGliderMovement.h"
#include "DakotaGliderEquipment.h"
#include "Engine/Blueprint.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include "FGInventorySettingsWidget.h"
#if WITH_EDITOR
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_FunctionResult.h"
#include "UObject/UObjectIterator.h"
#endif
namespace
{
    constexpr const TCHAR* InterfacePath=TEXT("/Game/FactoryGame/Interface/UI/InGame/HudBox/HudEquipmentSlot/BPI_HUD_ESlot_Helpers.BPI_HUD_ESlot_Helpers_C");
    constexpr const TCHAR* FuelPath=TEXT("/Game/FactoryGame/Interface/UI/InGame/HudBox/HudEquipmentSlot/BPW_HUD_ESlot_Fuel.BPW_HUD_ESlot_Fuel_C");
}
FString UDakotaGliderDiagnostics::ConfigurePoweredWingHUD()
{
#if WITH_EDITOR
    auto* BP=LoadObject<UBlueprint>(nullptr,TEXT("/WingDevelopment/Equipment/Equip_PoweredFlightWings.Equip_PoweredFlightWings"));
    auto* Interface=LoadClass<UInterface>(nullptr,InterfacePath);
    auto* StockFuel=LoadClass<UUserWidget>(nullptr,FuelPath);
    if(!BP || !Interface || !StockFuel) return TEXT("Missing powered wings or stock equipment-slot assets");
    if(!BP->GeneratedClass->ImplementsInterface(Interface))
        if(!FBlueprintEditorUtils::ImplementNewInterface(BP,FTopLevelAssetPath(Interface))) return TEXT("Cannot implement equipment-slot interface");
    struct FBinding { const TCHAR* Function; const TCHAR* Output; const TCHAR* Getter; const TCHAR* Default; };
    const FBinding Bindings[]={
        {TEXT("GetHUD_ESlotClass"),TEXT("Class"),nullptr,nullptr},
        {TEXT("GetFuelDescriptor"),TEXT("Class"),TEXT("GetWingHUDFuelClass"),nullptr},
        {TEXT("GetFuelPercent"),TEXT("Value"),TEXT("GetWingHUDFuelPercent"),nullptr},
        {TEXT("GetIsBurningFuel"),TEXT("ReturnValue"),TEXT("GetWingHUDIsBurningFuel"),nullptr},
        {TEXT("GetUpdateOnTick"),TEXT("ReturnValue"),nullptr,TEXT("true")},
        {TEXT("GetAlwaysShowContent"),TEXT("ReturnValue"),nullptr,TEXT("true")},
        {TEXT("GetShowLowFuelWarning"),TEXT("ReturnValue"),nullptr,TEXT("false")},
        {TEXT("GetShowInfoUntilFuelPercentIsFull"),TEXT("ReturnVaule"),nullptr,TEXT("false")},
        {TEXT("GetOverwriteTickRate"),TEXT("TickRate"),nullptr,TEXT("0.05")},
    };
    for(const auto& Binding:Bindings)
    {
        UEdGraph* Graph=nullptr;
        for(const auto& Description:BP->ImplementedInterfaces)
            for(UEdGraph* Candidate:Description.Graphs)
                if(Candidate && Candidate->GetFName()==Binding.Function) Graph=Candidate;
        if(!Graph) return FString::Printf(TEXT("Missing interface graph %s"),Binding.Function);
        const auto* Schema=GetDefault<UEdGraphSchema_K2>();
        UK2Node_FunctionResult* Result=nullptr;
        for(UEdGraphNode* Node:Graph->Nodes) if(auto* R=Cast<UK2Node_FunctionResult>(Node)) Result=R;
        if(!Result) return FString::Printf(TEXT("Missing result node %s"),Binding.Function);
        auto* Output=Result->FindPin(Binding.Output);
        if(!Output) return FString::Printf(TEXT("Missing output %s.%s"),Binding.Function,Binding.Output);
        // Re-running authoring replaces its getter rather than accumulating nodes.
        TArray<UEdGraphNode*> OldCalls;
        for(UEdGraphNode* Node:Graph->Nodes) if(Cast<UK2Node_CallFunction>(Node)) OldCalls.Add(Node);
        for(auto* Node:OldCalls) FBlueprintEditorUtils::RemoveNode(BP,Node,true);
        Output->BreakAllPinLinks();
        if(Binding.Getter)
        {
            auto* Call=NewObject<UK2Node_CallFunction>(Graph);
            Graph->AddNode(Call,false,false);Call->CreateNewGuid();
            Call->SetFromFunction(ADakotaGliderEquipment::StaticClass()->FindFunctionByName(Binding.Getter));
            Call->AllocateDefaultPins();
            if(!Schema->TryCreateConnection(Call->GetReturnValuePin(),Output))
                return FString::Printf(TEXT("Cannot bind %s"),Binding.Function);
        }
        else if(Binding.Default) Schema->TrySetDefaultValue(*Output,Binding.Default);
        else Schema->TrySetDefaultObject(*Output,StockFuel);
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FKismetEditorUtilities::CompileBlueprint(BP);
    if(BP->Status==BS_Error) return TEXT("Powered-wing HUD interface compilation failed");
    BP->MarkPackageDirty();
    return TEXT("PASS: powered wings implement the equipment-slot interface and return the stock fuel widget");
#else
    return TEXT("Editor authoring only");
#endif
}
FString UDakotaGliderDiagnostics::RunFuelHUDChecks()
{
#if !UE_BUILD_SHIPPING
    auto* Wing=LoadClass<ADakotaGliderEquipment>(nullptr,TEXT("/WingDevelopment/Equipment/Equip_PoweredFlightWings.Equip_PoweredFlightWings_C"));
    auto* Interface=LoadClass<UInterface>(nullptr,InterfacePath);
    auto* StockFuel=LoadClass<UUserWidget>(nullptr,FuelPath);
    if(!Wing || !Interface || !StockFuel || !Wing->ImplementsInterface(Interface)) return TEXT("Powered wings do not implement the actual equipment-slot interface");
    auto* CDO=Wing->GetDefaultObject();
    auto* Function=CDO->FindFunction(TEXT("GetHUD_ESlotClass"));
    auto* Output=Function?FindFProperty<FClassProperty>(Function,TEXT("Class")):nullptr;
    if(!Output) return TEXT("Missing native HUD slot class interface output");
    FStructOnScope Args(Function);
    CDO->ProcessEvent(Function,Args.GetStructMemory());
    if(Output->GetObjectPropertyValue_InContainer(Args.GetStructMemory())!=StockFuel) return TEXT("Interface does not return stock fuel content");
    for(const TCHAR* Name:{TEXT("GetAlwaysShowContent"),TEXT("GetUpdateOnTick")})
    {
        Function=CDO->FindFunction(Name);
        auto* Bool=Function?FindFProperty<FBoolProperty>(Function,TEXT("ReturnValue")):nullptr;
        if(!Bool) return TEXT("Missing slot polling/visibility interface output");
        FStructOnScope Values(Function);CDO->ProcessEvent(Function,Values.GetStructMemory());
        if(!Bool->GetPropertyValue_InContainer(Values.GetStructMemory())) return TEXT("Stock fuel content polling or visibility disabled");
    }
    return TEXT("PASS: persisted powered-wing Blueprint returns stock fuel content through the game's equipment-slot interface; native slot owns placement and bounds");
#else
    return TEXT("Development checks are disabled in Shipping builds");
#endif
}

FString UDakotaGliderDiagnostics::AuditReleaseBlueprintCalls()
{
#if WITH_EDITOR
    int32 Blueprints=0,GraphCount=0,CallCount=0;
    TArray<FString> Violations;
    for(TObjectIterator<UBlueprint> It;It;++It)
    {
        if(!It->GetPathName().StartsWith(TEXT("/WingDevelopment/"))) continue;
        ++Blueprints;
        TArray<UEdGraph*> Graphs;
        It->GetAllGraphs(Graphs);
        GraphCount+=Graphs.Num();
        for(UEdGraph* Graph:Graphs)
            for(UEdGraphNode* Node:Graph->Nodes)
                if(auto* Call=Cast<UK2Node_CallFunction>(Node))
                {
                    ++CallCount;
                    const UFunction* Function=Call->GetTargetFunction();
                    if(Function && Function->GetOwnerClass()->IsChildOf(StaticClass()))
                        Violations.Add(Call->GetPathName());
                }
    }
    if(!Violations.IsEmpty()) return FString::Join(Violations,TEXT("\n"));
    return FString::Printf(TEXT("PASS: %d loaded mod Blueprints, %d graphs, %d function calls; no development diagnostic calls"),Blueprints,GraphCount,CallCount);
#else
    return TEXT("Release Blueprint audit runs in the editor");
#endif
}

FString UDakotaGliderDiagnostics::ConfigurePoweredWingFuelMenu()
{
#if WITH_EDITOR
    auto* BP=LoadObject<UBlueprint>(nullptr,TEXT("/WingDevelopment/Equipment/Equip_PoweredFlightWings.Equip_PoweredFlightWings"));
    auto* Interface=LoadClass<UInterface>(nullptr,TEXT("/Game/FactoryGame/Interface/UI/InGame/InventorySlots/InventorySlotSettings/BPI_InventorySlotSettings.BPI_InventorySlotSettings_C"));
    auto* Widget=LoadClass<UFGInventorySettingsWidget>(nullptr,TEXT("/Game/FactoryGame/Interface/UI/InGame/InventorySlots/InventorySlotSettings/BPW_InventorySettings_Jetpack.BPW_InventorySettings_Jetpack_C"));
    if(!BP || !Interface || !Widget) return TEXT("Missing stock fuel selection assets");
    if(!BP->GeneratedClass->ImplementsInterface(Interface))
        if(!FBlueprintEditorUtils::ImplementNewInterface(BP,FTopLevelAssetPath(Interface))) return TEXT("Cannot implement fuel menu interface");
    struct FBinding {const TCHAR* Function;const TCHAR* Output;const TCHAR* Getter;};
    for(const FBinding Binding:{
        FBinding{TEXT("GetFuelTypes"),TEXT("FuelTypes"),TEXT("GetWingMenuFuelTypes")},
        FBinding{TEXT("GetCurrentFuelIndex"),TEXT("Index"),TEXT("GetWingMenuCurrentFuelIndex")},
        FBinding{TEXT("GetPreferredFuelIndex"),TEXT("Index"),TEXT("GetWingMenuPreferredFuelIndex")},
        FBinding{TEXT("GetInventorySettingsClass"),TEXT("Class"),nullptr}})
    {
        UEdGraph* Graph=nullptr;
        for(const auto& Description:BP->ImplementedInterfaces)
            for(UEdGraph* Candidate:Description.Graphs)
                if(Candidate && Candidate->GetFName()==Binding.Function) Graph=Candidate;
        if(!Graph) return FString::Printf(TEXT("Missing fuel menu graph %s"),Binding.Function);
        UK2Node_FunctionResult* Result=nullptr;
        TArray<UEdGraphNode*> Calls;
        for(UEdGraphNode* Node:Graph->Nodes)
        {
            if(auto* R=Cast<UK2Node_FunctionResult>(Node)) Result=R;
            if(Cast<UK2Node_CallFunction>(Node)) Calls.Add(Node);
        }
        if(!Result) return TEXT("Missing fuel menu result");
        auto* Output=Result->FindPin(Binding.Output);
        if(!Output) return FString::Printf(TEXT("Missing fuel menu output %s"),Binding.Output);
        for(auto* Node:Calls) FBlueprintEditorUtils::RemoveNode(BP,Node,true);
        Output->BreakAllPinLinks();
        const auto* Schema=GetDefault<UEdGraphSchema_K2>();
        if(Binding.Getter)
        {
            auto* Call=NewObject<UK2Node_CallFunction>(Graph);
            Graph->AddNode(Call,false,false);Call->CreateNewGuid();
            Call->SetFromFunction(ADakotaGliderEquipment::StaticClass()->FindFunctionByName(Binding.Getter));
            Call->AllocateDefaultPins();
            if(!Schema->TryCreateConnection(Call->GetReturnValuePin(),Output)) return TEXT("Cannot connect fuel menu getter");
        }
        else Schema->TrySetDefaultObject(*Output,Widget);
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FKismetEditorUtilities::CompileBlueprint(BP);
    if(BP->Status==BS_Error) return TEXT("Fuel menu compilation failed");
    BP->MarkPackageDirty();
    return TEXT("PASS: stock jetpack inventory fuel menu bound to all six wing fuels and preferred/current indices");
#else
    return TEXT("Editor authoring only");
#endif
}
