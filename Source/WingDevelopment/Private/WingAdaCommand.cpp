#include "WingAdaCommand.h"
#include "WingAdaComponent.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"

AWingAdaCommand::AWingAdaCommand()
{
    CommandName=TEXT("wingada");
    bOnlyUsableByPlayer=true;
    MinNumberOfArguments=0;
    Usage=NSLOCTEXT("WingDevelopment","WingAdaUsage","/wingada list | play <boost|hover|1..5|theory1|flight|theory2|mechanical|theory3|powered|vector|altitude|ceiling|speed> | stop | status");
}

EExecutionStatus AWingAdaCommand::ExecuteCommand_Implementation(UCommandSender* Sender,const TArray<FString>& Arguments,const FString& Label)
{
    if(!Sender || !Sender->GetPlayer()) return EExecutionStatus::UNCOMPLETED;
    const FString Verb=Arguments.IsEmpty()?TEXT("list"):Arguments[0].ToLower();
    if((Verb==TEXT("list") || Verb==TEXT("help")) && Arguments.Num()<=1)
    {
        Sender->SendChatMessage(TEXT("Wing ADA: /wingada play boost | hover | 1 | 2 | 3 | 4 | 5 | theory1 | flight | theory2 | mechanical | theory3 | powered | vector | altitude | ceiling | speed. Replays on your client without purchasing research. /wingada stop stops your test line; /wingada status shows playback/caption diagnostics. No wings or fuel are required."));
        return EExecutionStatus::COMPLETED;
    }
    uint8 Action=255;
    if(Verb==TEXT("play") && Arguments.Num()==2)
    {
        const FString Key=Arguments[1].ToLower();
        if(Key==TEXT("boost")) Action=0;
        else if(Key==TEXT("hover")) Action=1;
        else if(Key.Len()==1 && Key[0]>=TEXT('1') && Key[0]<=TEXT('5')) Action=uint8(Key[0]-TEXT('1')+2);
        else
        {
            for(uint8 I=0;I<UE_ARRAY_COUNT(WingAda::ResearchChatKeys);++I)
                if(Key==WingAda::ResearchChatKeys[I]) {Action=I+9;break;}
            for(uint8 I=0;I<UE_ARRAY_COUNT(WingAda::FlightChatKeys);++I)
                if(Key==WingAda::FlightChatKeys[I]) {Action=I+16;break;}
        }
    }
    else if(Verb==TEXT("stop") && Arguments.Num()==1) Action=7;
    else if(Verb==TEXT("status") && Arguments.Num()==1) Action=8;
    if(Action==255) {PrintCommandUsage(Sender);return EExecutionStatus::BAD_ARGUMENTS;}
    auto* Component=UWingAdaComponent::EnsureForController(Sender->GetPlayer());
    if(!Component) return EExecutionStatus::UNCOMPLETED;
    if(Action==8) Sender->SendChatMessage(Component->DebugServerStatus());
    Component->DebugAction(Action);
    return EExecutionStatus::COMPLETED;
}
