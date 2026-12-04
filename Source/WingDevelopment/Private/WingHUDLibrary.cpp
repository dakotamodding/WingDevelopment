#include "WingHUDLibrary.h"
#include "DakotaGliderEquipment.h"
#include "Blueprint/UserWidget.h"
#include "Components/WidgetSwitcher.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
    UObject* HUDObject(UObject* Object,FName Name)
    {
        auto* Property=Object?FindFProperty<FObjectPropertyBase>(Object->GetClass(),Name):nullptr;
        return Property?Property->GetObjectPropertyValue_InContainer(Object):nullptr;
    }
    void HUDCall(UObject* Target,FName Name,AFGEquipment* Equipment=nullptr,bool Warning=false)
    {
        auto* Function=Target?Target->FindFunction(Name):nullptr;
        if(!Function) return;
        FStructOnScope Args(Function);
        if(auto* Property=FindFProperty<FObjectPropertyBase>(Function,TEXT("mEquipmentObject")))
            Property->SetObjectPropertyValue_InContainer(Args.GetStructMemory(),Equipment);
        if(auto* Property=FindFProperty<FBoolProperty>(Function,TEXT("mIsVisible")))
            Property->SetPropertyValue_InContainer(Args.GetStructMemory(),Warning);
        Target->ProcessEvent(Function,Args.GetStructMemory());
    }
    void ForwardHUDEvents(UUserWidget* Child,UUserWidget* Host,bool Bind)
    {
        const TPair<FName,FName> Events[]={
            {TEXT("OnShowContent"),TEXT("SetOnShowContentBuffer")},
            {TEXT("OnSetWarningVisibility"),TEXT("SetOnSetWarningVisibilityBuffer")}};
        for(const auto& Event:Events)
            if(auto* Property=FindFProperty<FMulticastDelegateProperty>(Child->GetClass(),Event.Key))
            {
                FScriptDelegate Delegate;Delegate.BindUFunction(Host,Event.Value);
                if(Bind) Property->AddDelegate(Delegate,Child);
                else Property->RemoveDelegate(Delegate,Child);
            }
    }
}

void UWingHUDLibrary::UpdateVectorWidget(UUserWidget* Host)
{
    if(!Host) return;
    auto* Switcher=Cast<UWidgetSwitcher>(Host->GetWidgetFromName(TEXT("WingHUDSwitcher")));
    auto* Equipment=Cast<ADakotaGliderEquipment>(HUDObject(Host,TEXT("mEquipmentObject")));
    if(!Switcher || Switcher->GetNumWidgets()!=2) return;
    Switcher->SetVisibility(Equipment?ESlateVisibility::SelfHitTestInvisible:ESlateVisibility::Collapsed);
    if(!Equipment) return;
    const int32 Index=Equipment->ShouldShowHoverPowerHUD()?1:0;
    auto* Active=Cast<UUserWidget>(Switcher->GetWidgetAtIndex(Index));
    auto* Inactive=Cast<UUserWidget>(Switcher->GetWidgetAtIndex(1-Index));
    if(!Active || !Inactive) return;
    // Only the currently visible stock widget may drive the enclosing slot's
    // visibility/warning delegates. Hidden polling must not override it.
    ForwardHUDEvents(Inactive,Host,false);
    ForwardHUDEvents(Active,Host,true);
    if(Switcher->GetActiveWidgetIndex()!=Index)
    {
        HUDCall(Host,TEXT("SetOnSetWarningVisibilityBuffer"));
        Switcher->SetActiveWidgetIndex(Index);
    }
    if(HUDObject(Active,TEXT("mEquipmentObject"))!=Equipment)
        HUDCall(Active,TEXT("SetEquipmentObject"),Equipment);
    HUDCall(Active,TEXT("UpdateESlotData"));
}
