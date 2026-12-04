#include "DakotaGliderMovement.h"
#include "DakotaGliderEquipment.h"
#include "WingHUDLibrary.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/Blueprint.h"
#include "UObject/UnrealType.h"
#if WITH_EDITOR
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_Self.h"
#include "K2Node_FunctionResult.h"
#include "EdGraphSchema_K2.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WidgetSwitcherSlot.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "UObject/StructOnScope.h"
#endif

FString UDakotaGliderDiagnostics::InspectEquipmentSlotHUD()
{
#if WITH_EDITOR
    FString Report;
    const TCHAR* Root=TEXT("/Game/FactoryGame/Interface/UI/InGame/HudBox/HudEquipmentSlot/");
    for(const TCHAR* Name:{TEXT("BPI_HUD_ESlot_Helpers"),TEXT("BPW_HUD_ESlot_Content"),TEXT("BPW_HUD_ESlot_Container"),TEXT("BPW_HUD_ESlot_Fuel"),TEXT("BPW_HUD_ESlot_HoverPack")})
    {
        const FString Path=FString(Root)+Name+TEXT(".")+Name;
        auto* BP=LoadObject<UBlueprint>(nullptr,*Path);
        if(!BP || !BP->GeneratedClass) {Report+=TEXT("MISSING ")+Path+TEXT("\n");continue;}
        Report+=TEXT("ASSET ")+Path+TEXT(" parent=")+GetNameSafe(BP->GeneratedClass->GetSuperClass())+TEXT("\n");
        auto* CDO=BP->GeneratedClass->GetDefaultObject();
        for(TFieldIterator<FProperty> It(BP->GeneratedClass,EFieldIteratorFlags::ExcludeSuper);It;++It)
        {
            FString Value;It->ExportText_InContainer(0,Value,CDO,nullptr,CDO,PPF_None);
            Report+=FString::Printf(TEXT("PROPERTY %s %s = %s\n"),*It->GetCPPType(),*It->GetName(),*Value.Left(1500));
        }
        for(TFieldIterator<UFunction> It(BP->GeneratedClass,EFieldIteratorFlags::ExcludeSuper);It;++It)
        {
            Report+=TEXT("FUNCTION ")+It->GetName()+TEXT(" (");
            for(TFieldIterator<FProperty> P(*It);P;++P)
                if(P->HasAnyPropertyFlags(CPF_Parm)) Report+=P->GetCPPType()+TEXT(" ")+P->GetName()+TEXT(", ");
            Report+=TEXT(")\n");
        }
        if(auto* Tree=FindObject<UWidgetTree>(BP,TEXT("WidgetTree")))
        {
            TArray<UWidget*> Widgets;Tree->GetAllWidgets(Widgets);
            for(auto* Widget:Widgets) Report+=TEXT("WIDGET ")+Widget->GetName()+TEXT(" ")+Widget->GetClass()->GetPathName()+TEXT("\n");
        }
        TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);
        for(auto* Graph:Graphs)
        {
            Report+=FString::Printf(TEXT("GRAPH %s nodes=%d\n"),*Graph->GetName(),Graph->Nodes.Num());
            for(UEdGraphNode* Node:Graph->Nodes)
                if(auto* Call=Cast<UK2Node_CallFunction>(Node)) Report+=TEXT("CALL ")+GetNameSafe(Call->GetTargetFunction())+TEXT("\n");
        }
    }
    return Report;
#else
    return TEXT("Editor authoring only");
#endif
}

FString UWingHUDLibrary::ConfigureVectorHUD()
{
#if WITH_EDITOR
    const FString Root=TEXT("/Game/FactoryGame/Interface/UI/InGame/HudBox/HudEquipmentSlot/");
    auto Class=[&](const TCHAR* Name){return LoadClass<UUserWidget>(nullptr,*(Root+Name+TEXT(".")+Name+TEXT("_C")));};
    auto* Parent=Class(TEXT("BPW_HUD_ESlot_Content"));
    auto* Fuel=Class(TEXT("BPW_HUD_ESlot_Fuel"));
    auto* Hover=Class(TEXT("BPW_HUD_ESlot_HoverPack"));
    auto* Equipment=LoadObject<UBlueprint>(nullptr,TEXT("/WingDevelopment/Equipment/Equip_VectorWings.Equip_VectorWings"));
    if(!Parent || !Fuel || !Hover || !Equipment) return TEXT("FAIL: missing stock HUD assets or Vector Wings");
    const FString PackageName=TEXT("/WingDevelopment/UI/BPW_VectorWingHUD");
    UWidgetBlueprint* Wrapper=nullptr;
    if(FPackageName::DoesPackageExist(PackageName)) Wrapper=LoadObject<UWidgetBlueprint>(nullptr,*(PackageName+TEXT(".BPW_VectorWingHUD")));
    if(!Wrapper)
    {
        auto* Package=CreatePackage(*PackageName);
        Wrapper=Cast<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(Parent,Package,TEXT("BPW_VectorWingHUD"),BPTYPE_Normal,
            UWidgetBlueprint::StaticClass(),UWidgetBlueprintGeneratedClass::StaticClass(),TEXT("WingDevelopment")));
        if(!Wrapper) return TEXT("FAIL: cannot create Vector HUD widget");
        FAssetRegistryModule::AssetCreated(Wrapper);
    }
    if(Wrapper->ParentClass!=Parent) return TEXT("FAIL: unexpected Vector HUD parent");
    if(!Wrapper->WidgetTree) Wrapper->WidgetTree=NewObject<UWidgetTree>(Wrapper,TEXT("WidgetTree"),RF_Transactional);
    UWidgetTree* Tree=Wrapper->WidgetTree;
    if(!Tree->RootWidget)
    {
        auto* Switcher=Tree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(),TEXT("WingHUDSwitcher"));
        for(auto* Child:{Tree->ConstructWidget<UUserWidget>(Fuel,TEXT("WingFuelDisplay")),Tree->ConstructWidget<UUserWidget>(Hover,TEXT("WingPowerDisplay"))})
        {
            auto* Slot=Cast<UWidgetSwitcherSlot>(Switcher->AddChild(Child));
            Slot->SetHorizontalAlignment(HAlign_Fill);Slot->SetVerticalAlignment(VAlign_Fill);
        }
        Tree->RootWidget=Switcher;
    }
    auto* Switcher=Cast<UWidgetSwitcher>(Tree->RootWidget);
    if(!Switcher || Switcher->GetNumWidgets()!=2 || Switcher->GetWidgetAtIndex(0)->GetClass()!=Fuel || Switcher->GetWidgetAtIndex(1)->GetClass()!=Hover)
        return TEXT("FAIL: unexpected existing Vector HUD tree");
    UEdGraph* Graph=Wrapper->UbergraphPages.IsEmpty()?nullptr:Wrapper->UbergraphPages[0];
    if(!Graph)
    {
        Graph=FBlueprintEditorUtils::CreateNewGraph(Wrapper,TEXT("EventGraph"),UEdGraph::StaticClass(),UEdGraphSchema_K2::StaticClass());
        FBlueprintEditorUtils::AddUbergraphPage(Wrapper,Graph);
    }
    TArray<UEdGraphNode*> Old;
    for(UEdGraphNode* Node:Graph->Nodes)
    {
        auto* Event=Cast<UK2Node_Event>(Node);
        auto* Call=Cast<UK2Node_CallFunction>(Node);
        if((Event && Event->EventReference.GetMemberName()==TEXT("UpdateESlotData"))
            || (Call && Call->GetTargetFunction()==StaticClass()->FindFunctionByName(TEXT("UpdateVectorWidget")))
            || Cast<UK2Node_Self>(Node)) Old.Add(Node);
    }
    for(auto* Node:Old) FBlueprintEditorUtils::RemoveNode(Wrapper,Node,true);
    int32 Y=0;
    auto* Event=FKismetEditorUtilities::AddDefaultEventNode(Wrapper,Graph,TEXT("UpdateESlotData"),Parent,Y);
    if(!Event) return TEXT("FAIL: cannot override slot update event");
    auto* Call=NewObject<UK2Node_CallFunction>(Graph);
    Graph->AddNode(Call,false,false);Call->CreateNewGuid();
    Call->SetFromFunction(StaticClass()->FindFunctionByName(TEXT("UpdateVectorWidget")));Call->AllocateDefaultPins();
    auto* Self=NewObject<UK2Node_Self>(Graph);
    Graph->AddNode(Self,false,false);Self->CreateNewGuid();Self->AllocateDefaultPins();
    const auto* Schema=GetDefault<UEdGraphSchema_K2>();
    if(!Schema->TryCreateConnection(Event->FindPin(UEdGraphSchema_K2::PN_Then),Call->GetExecPin())
        || !Schema->TryCreateConnection(Self->FindPin(UEdGraphSchema_K2::PN_Self),Call->FindPin(TEXT("Host"))))
        return TEXT("FAIL: cannot bind slot update adapter");
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Wrapper);
    FKismetEditorUtilities::CompileBlueprint(Wrapper);
    if(Wrapper->Status==BS_Error) return TEXT("FAIL: Vector HUD compilation");
    Wrapper->MarkPackageDirty();

    struct FBinding{const TCHAR* Function;const TCHAR* Output;const TCHAR* Getter;};
    const FBinding Bindings[]={
        {TEXT("GetHUD_ESlotClass"),TEXT("Class"),nullptr},
        {TEXT("GetHoverPackDistance"),TEXT("Value"),TEXT("GetWingHUDHoverDistance")},
        {TEXT("GetHoverPackHasPower"),TEXT("ReturnValue"),TEXT("GetWingHUDHoverHasPower")},
        {TEXT("GetHoverPackMode"),TEXT("Mode"),TEXT("GetWingHUDHoverMode")}};
    for(const auto& Binding:Bindings)
    {
        UEdGraph* FunctionGraph=nullptr;
        for(const auto& Interface:Equipment->ImplementedInterfaces)
            for(UEdGraph* Candidate:Interface.Graphs)
                if(Candidate && Candidate->GetFName()==Binding.Function) FunctionGraph=Candidate;
        if(!FunctionGraph) return FString::Printf(TEXT("FAIL: missing interface graph %s"),Binding.Function);
        TArray<UEdGraphNode*> OldCalls;UK2Node_FunctionResult* Result=nullptr;
        for(UEdGraphNode* Node:FunctionGraph->Nodes)
        {
            if(auto* R=Cast<UK2Node_FunctionResult>(Node)) Result=R;
            if(Cast<UK2Node_CallFunction>(Node)) OldCalls.Add(Node);
        }
        auto* Output=Result?Result->FindPin(Binding.Output):nullptr;
        if(!Output) return TEXT("FAIL: missing HUD interface output");
        for(auto* Node:OldCalls) FBlueprintEditorUtils::RemoveNode(Equipment,Node,true);
        Output->BreakAllPinLinks();
        if(!Binding.Getter) Schema->TrySetDefaultObject(*Output,Wrapper->GeneratedClass);
        else
        {
            auto* Getter=NewObject<UK2Node_CallFunction>(FunctionGraph);
            FunctionGraph->AddNode(Getter,false,false);Getter->CreateNewGuid();
            Getter->SetFromFunction(ADakotaGliderEquipment::StaticClass()->FindFunctionByName(Binding.Getter));Getter->AllocateDefaultPins();
            if(!Schema->TryCreateConnection(Getter->GetReturnValuePin(),Output)) return TEXT("FAIL: cannot bind hover HUD getter");
        }
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Equipment);
    FKismetEditorUtilities::CompileBlueprint(Equipment);
    if(Equipment->Status==BS_Error) return TEXT("FAIL: Vector equipment HUD compilation");
    Equipment->MarkPackageDirty();
    return TEXT("PASS: Vector equipment-slot wrapper uses stock fuel/hover widgets and three hover data getters");
#else
    return TEXT("Editor authoring only");
#endif
}

FString UWingHUDLibrary::VerifyVectorHUD()
{
#if WITH_EDITOR
    auto* Wrapper=LoadObject<UWidgetBlueprint>(nullptr,TEXT("/WingDevelopment/UI/BPW_VectorWingHUD.BPW_VectorWingHUD"));
    auto* Switcher=Wrapper && Wrapper->WidgetTree?Cast<UWidgetSwitcher>(Wrapper->WidgetTree->RootWidget):nullptr;
    if(!Switcher || Switcher->GetNumWidgets()!=2) return TEXT("FAIL: missing persisted stock-widget switcher");
    if(Switcher->GetWidgetAtIndex(0)->GetClass()->GetName()!=TEXT("BPW_HUD_ESlot_Fuel_C")
        || Switcher->GetWidgetAtIndex(1)->GetClass()->GetName()!=TEXT("BPW_HUD_ESlot_HoverPack_C")) return TEXT("FAIL: unexpected content widget classes");
    auto* Vector=LoadClass<ADakotaGliderEquipment>(nullptr,TEXT("/WingDevelopment/Equipment/Equip_VectorWings.Equip_VectorWings_C"));
    auto* Function=Vector?Vector->FindFunctionByName(TEXT("GetHUD_ESlotClass")):nullptr;
    auto* Output=Function?FindFProperty<FClassProperty>(Function,TEXT("Class")):nullptr;
    if(!Output) return TEXT("FAIL: missing Vector slot interface");
    FStructOnScope Args(Function);Vector->GetDefaultObject()->ProcessEvent(Function,Args.GetStructMemory());
    if(Output->GetObjectPropertyValue_InContainer(Args.GetStructMemory())!=Wrapper->GeneratedClass) return TEXT("FAIL: equipment does not return hybrid HUD");
    int32 Calls=0;
    for(UEdGraph* Graph:Wrapper->UbergraphPages)
        for(UEdGraphNode* Node:Graph->Nodes)
            if(auto* Call=Cast<UK2Node_CallFunction>(Node))
                if(Call->GetTargetFunction()==StaticClass()->FindFunctionByName(TEXT("UpdateVectorWidget")) && !Call->GetExecPin()->LinkedTo.IsEmpty()) ++Calls;
    if(Calls!=1) return TEXT("FAIL: slot update bridge is not connected exactly once");
    for(const TCHAR* Name:{TEXT("GetAlwaysShowContent"),TEXT("GetUpdateOnTick")})
    {
        auto* Getter=Vector->FindFunctionByName(Name);
        auto* Value=Getter?FindFProperty<FBoolProperty>(Getter,TEXT("ReturnValue")):nullptr;
        if(!Value) return TEXT("FAIL: missing Vector visibility/poll getter");
        FStructOnScope Data(Getter);Vector->GetDefaultObject()->ProcessEvent(Getter,Data.GetStructMemory());
        if(!Value->GetPropertyValue_InContainer(Data.GetStructMemory())) return TEXT("FAIL: Vector slot polling/visibility disabled");
    }
    if(Vector->GetDefaultObject<ADakotaGliderEquipment>()->ShouldShowHoverPowerHUD()) return TEXT("FAIL: walking defaults to power HUD");
    return TEXT("PASS: persisted Vector slot class, stock child widgets, update event bridge and walking fuel default; runtime transitions require gameplay test");
#else
    return TEXT("Editor checks only");
#endif
}
