#include "WingItemsCommand.h"
#include "WingResearchKitCatalog.h"
#include "WingDevelopmentLog.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGSchematic.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/UnrealType.h"

namespace
{
    TArray<FItemAmount> VectorSpawnItems()
    {
        return {
            FItemAmount(LoadClass<UFGItemDescriptor>(nullptr,TEXT("/WingDevelopment/Items/Desc_VectorWings.Desc_VectorWings_C")),1),
            FItemAmount(LoadClass<UFGItemDescriptor>(nullptr,TEXT("/Game/FactoryGame/Resource/Parts/Fuel/Desc_Fuel.Desc_Fuel_C")),50)
        };
    }
    const WingResearchKits::FTarget* FindTarget(const FString& Key)
    {
        for(const auto& Target:WingResearchKits::Targets)
            if(Key==Target.Key) return &Target;
        return nullptr;
    }
    bool PlanMissing(const TArray<FItemAmount>& Cost,TFunctionRef<int32(TSubclassOf<UFGItemDescriptor>)> Count,TArray<FItemAmount>& Missing)
    {
        Missing.Empty();
        if(Cost.IsEmpty()) return false;
        TMap<TSubclassOf<UFGItemDescriptor>,int64> Required;
        for(const auto& Item:Cost)
        {
            if(!Item.ItemClass || Item.Amount<=0) return false;
            int64& Total=Required.FindOrAdd(Item.ItemClass);
            Total+=Item.Amount;
            if(Total>MAX_int32) return false;
        }
        for(const auto& Item:Required)
        {
            const int64 Deficit=Item.Value-FMath::Max(Count(Item.Key),0);
            if(Deficit>0) Missing.Emplace(Item.Key,int32(Deficit));
        }
        return true;
    }
}

AWingItemsCommand::AWingItemsCommand()
{
    CommandName=TEXT("wingitems");
    bOnlyUsableByPlayer=true;
    MinNumberOfArguments=0;
    Usage=NSLOCTEXT("WingDevelopment","WingItemsUsage","/wingitems spawnvector | list | hub | theory1 | flight | theory2 | drag1 | drag2 | drag3 | speed1 | speed2 | speed3 | mechanical | theory3 | powered | vector");
}

EExecutionStatus AWingItemsCommand::ExecuteCommand_Implementation(UCommandSender* Sender,const TArray<FString>& Arguments,const FString&)
{
    if(!Sender || !Sender->GetPlayer()) return EExecutionStatus::UNCOMPLETED;
    auto* Controller=Sender->GetPlayer();
    if(!HasAuthority() || !Controller->HasAuthority()) return EExecutionStatus::UNCOMPLETED;
    const FString Key=Arguments.IsEmpty()?TEXT("list"):Arguments[0].ToLower();
    if((Key==TEXT("list") || Key==TEXT("help")) && Arguments.Num()<=1)
    {
        Sender->SendChatMessage(TEXT("/wingitems spawnvector - gives you 1 Vector Wings and 50 Packaged Fuel directly. No console cheats required."));
        Sender->SendChatMessage(TEXT("Wing items: /wingitems <key> tops up your inventory to that research cost. No research is purchased or reset. HUB: hub (Field Research). MAM keys follow:"));
        for(const auto& Target:WingResearchKits::Targets)
            Sender->SendChatMessage(FString::Printf(TEXT("/wingitems %s - %s"),Target.Key,Target.Title));
        return EExecutionStatus::COMPLETED;
    }
    const bool SpawnVector=Arguments.Num()==1 && Key==TEXT("spawnvector");
    const auto* Target=Arguments.Num()==1?FindTarget(Key):nullptr;
    if(!Target && !SpawnVector) {PrintCommandUsage(Sender);return EExecutionStatus::BAD_ARGUMENTS;}
    auto* Player=Cast<AFGCharacterPlayer>(Controller->GetControlledCharacter());
    auto* Inventory=Player && Player->IsAliveAndWell()?Player->GetInventory():nullptr;
    if(!Inventory) {Sender->SendChatMessage(TEXT("Wing items: a living player with an inventory is required."));return EExecutionStatus::UNCOMPLETED;}
    if(SpawnVector)
    {
        const auto Items=VectorSpawnItems();
        TArray<FInventoryStack> Stacks;
        for(const auto& Item:Items)
        {
            if(!Item.ItemClass) {Sender->SendChatMessage(TEXT("Wing items: Vector Wings or fuel descriptor could not be loaded; nothing granted."));return EExecutionStatus::UNCOMPLETED;}
            Stacks.Emplace(Item.Amount,Item.ItemClass);
        }
        if(!Inventory->HasEnoughSpaceForStacks(Stacks))
        {
            Sender->SendChatMessage(TEXT("Wing items: make inventory space for Vector Wings and 50 Packaged Fuel, then retry. Nothing granted."));
            return EExecutionStatus::UNCOMPLETED;
        }
        const int32 WingsAdded=Inventory->AddStack(Stacks[0],true);
        const int32 FuelAdded=Inventory->AddStack(Stacks[1],true);
        Sender->SendChatMessage(FString::Printf(TEXT("Wing items: added %d Vector Wings and %d Packaged Fuel. Equip the wings in your Back slot."),WingsAdded,FuelAdded));
        UE_LOG(LogWingDevelopment,Verbose,TEXT("Vector spawn granted on server to %s: %d wings, %d fuel"),*GetNameSafe(Controller),WingsAdded,FuelAdded);
        return WingsAdded==1 && FuelAdded==50?EExecutionStatus::COMPLETED:EExecutionStatus::UNCOMPLETED;
    }
    const auto Schematic=LoadClass<UFGSchematic>(nullptr,Target->Schematic);
    if(!Schematic) {Sender->SendChatMessage(TEXT("Wing items: research schematic could not be loaded; no items granted."));return EExecutionStatus::UNCOMPLETED;}
    TArray<FItemAmount> Missing;
    if(!PlanMissing(UFGSchematic::GetCost(Schematic),[Inventory](TSubclassOf<UFGItemDescriptor> Item){return Inventory->GetNumItems(Item);},Missing))
    {
        Sender->SendChatMessage(TEXT("Wing items: research cost is empty or invalid; no items granted."));
        return EExecutionStatus::UNCOMPLETED;
    }
    if(Missing.IsEmpty())
    {
        Sender->SendChatMessage(FString::Printf(TEXT("Wing items: you already have the materials for %s. Complete it normally at the HUB/MAM."),Target->Title));
        return EExecutionStatus::COMPLETED;
    }
    TArray<FInventoryStack> Stacks;
    for(const auto& Item:Missing) Stacks.Emplace(Item.Amount,Item.ItemClass);
    if(!Inventory->HasEnoughSpaceForStacks(Stacks))
    {
        Sender->SendChatMessage(TEXT("Wing items: not enough inventory space for this kit. Free space and retry; nothing was granted."));
        return EExecutionStatus::UNCOMPLETED;
    }
    int32 Added=0;
    bool Complete=true;
    for(const auto& Stack:Stacks)
    {
        const int32 Count=Inventory->AddStack(Stack,true);
        Added+=Count;
        Complete&=Count==Stack.NumItems;
    }
    Sender->SendChatMessage(FString::Printf(TEXT("Wing items: added %d items for %s. %s"),Added,Target->Title,
        Complete?TEXT("Complete the research normally; prerequisites and timers still apply."):TEXT("Only part of the kit fit. Free space and retry to receive the remaining items.")));
    UE_LOG(LogWingDevelopment,Verbose,TEXT("Research item kit %s granted on server to %s: %d items, complete=%d"),Target->Key,*GetNameSafe(Controller),Added,Complete);
    return Complete?EExecutionStatus::COMPLETED:EExecutionStatus::UNCOMPLETED;
}

FString AWingItemsCommand::RunResearchKitChecks()
{
#if WITH_EDITOR
    const auto SpawnItems=VectorSpawnItems();
    if(SpawnItems.Num()!=2 || !SpawnItems[0].ItemClass || !SpawnItems[1].ItemClass || SpawnItems[0].ItemClass==SpawnItems[1].ItemClass)
        return TEXT("FAIL: Vector spawn item descriptors missing or identical");
    if(FindTarget(TEXT("spawnvector"))) return TEXT("FAIL: direct Vector spawn conflicts with a research kit");
    if(UE_ARRAY_COUNT(WingResearchKits::Targets)!=14 || FindTarget(TEXT("unknown"))) return TEXT("FAIL: research kit catalog");
    TSet<FString> Keys;
    for(const auto& Target:WingResearchKits::Targets)
    {
        if(Keys.Contains(Target.Key)) return TEXT("FAIL: duplicate research kit key");
        Keys.Add(Target.Key);
        auto* Class=LoadClass<UFGSchematic>(nullptr,Target.Schematic);
        auto* Defaults=Class?Class->GetDefaultObject():nullptr;
        auto* Property=Defaults?FindFProperty<FArrayProperty>(Defaults->GetClass(),TEXT("mCost")):nullptr;
        if(!Property) return FString::Printf(TEXT("FAIL: research kit cost missing: %s"),Target.Key);
        // The SDK's native GetCost is a stub. Inspect the reflected persisted
        // array here; the shipped command uses the real native accessor.
        const auto* Cost=Property->ContainerPtrToValuePtr<TArray<FItemAmount>>(Defaults);
        TArray<FItemAmount> Missing;
        if(!PlanMissing(*Cost,[](TSubclassOf<UFGItemDescriptor>){return 0;},Missing) || Missing.IsEmpty())
            return FString::Printf(TEXT("FAIL: invalid persisted research kit: %s"),Target.Key);
    }
    auto* Item=LoadClass<UFGItemDescriptor>(nullptr,TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C"));
    TArray<FItemAmount> Missing;
    TArray<FItemAmount> Cost={FItemAmount(Item,10),FItemAmount(Item,5)};
    if(!PlanMissing(Cost,[](TSubclassOf<UFGItemDescriptor>){return 4;},Missing) || Missing.Num()!=1 || Missing[0].Amount!=11)
        return TEXT("FAIL: duplicate cost aggregation or deficit calculation");
    if(!PlanMissing(Cost,[](TSubclassOf<UFGItemDescriptor>){return 15;},Missing) || !Missing.IsEmpty())
        return TEXT("FAIL: kit top-up is not idempotent");
    if(!PlanMissing(Cost,[](TSubclassOf<UFGItemDescriptor>){return 20;},Missing) || !Missing.IsEmpty()
        || PlanMissing({},[](TSubclassOf<UFGItemDescriptor>){return 0;},Missing)
        || PlanMissing({FItemAmount(Item,-1)},[](TSubclassOf<UFGItemDescriptor>){return 0;},Missing))
        return TEXT("FAIL: overstock or invalid cost handling");
    return TEXT("PASS: Vector equipment/fuel descriptors, fourteen persisted kit targets, duplicate aggregation, missing-item top-up, idempotence and invalid cost handling; runtime server inventory/replication requires gameplay testing");
#else
    return TEXT("Research kit checks are editor-only");
#endif
}
