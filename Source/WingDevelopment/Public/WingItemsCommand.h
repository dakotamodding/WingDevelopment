#pragma once
#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "WingItemsCommand.generated.h"

/** Explicit test grants on the server; never purchases or resets research. */
UCLASS()
class WINGDEVELOPMENT_API AWingItemsCommand : public AChatCommandInstance
{
    GENERATED_BODY()
public:
    AWingItemsCommand();
    virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender,const TArray<FString>& Arguments,const FString& Label) override;
    UFUNCTION(BlueprintCallable,Category="Wing Development|Testing",meta=(DevelopmentOnly))
    static FString RunResearchKitChecks();
};
