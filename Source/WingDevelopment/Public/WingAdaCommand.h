#pragma once
#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "WingAdaCommand.generated.h"

/** Explicit, player-local audio diagnostics available in packaged test builds. */
UCLASS()
class WINGDEVELOPMENT_API AWingAdaCommand : public AChatCommandInstance
{
    GENERATED_BODY()
public:
    AWingAdaCommand();
    virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender,const TArray<FString>& Arguments,const FString& Label) override;
};
