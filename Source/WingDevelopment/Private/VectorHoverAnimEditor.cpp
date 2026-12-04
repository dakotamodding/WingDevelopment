#include "VectorHoverAnimInstance.h"

#if WITH_EDITOR
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimClassInterface.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_LinkedInputPose.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#endif

bool UVectorHoverAnimInstance::BuildInputGraph(UAnimBlueprint* Blueprint)
{
#if WITH_EDITOR
    if(!Blueprint || !Blueprint->ParentClass->IsChildOf(StaticClass())) return false;
    UEdGraph* Graph=nullptr;
    for(UEdGraph* Candidate : Blueprint->FunctionGraphs)
        if(Candidate->GetFName()==TEXT("AnimGraph")) Graph=Candidate;
    if(!Graph) return false;
    TArray<UAnimGraphNode_Root*> Roots;
    Graph->GetNodesOfClass(Roots);
    if(Roots.Num()!=1) return false;
    TArray<UAnimGraphNode_LinkedInputPose*> Inputs;
    Graph->GetNodesOfClass(Inputs);
    UAnimGraphNode_LinkedInputPose* Input=nullptr;
    if(Inputs.IsEmpty())
    {
        FGraphNodeCreator<UAnimGraphNode_LinkedInputPose> Creator(*Graph);
        Input=Creator.CreateNode();
        Input->Node.Name=FAnimNode_LinkedInputPose::DefaultInputPoseName;
        Input->Node.Graph=TEXT("AnimGraph");
        Creator.Finalize();
    }
    else if(Inputs.Num()==1) Input=Inputs[0];
    if(!Input) return false;
    UEdGraphPin* Source=nullptr;
    UEdGraphPin* Destination=nullptr;
    for(auto* Pin : Input->Pins)
        if(Pin->Direction==EGPD_Output && Pin->PinType.PinSubCategoryObject==FPoseLink::StaticStruct()) Source=Pin;
    for(auto* Pin : Roots[0]->Pins)
        if(Pin->Direction==EGPD_Input && Pin->PinType.PinSubCategoryObject==FPoseLink::StaticStruct()) Destination=Pin;
    if(!Source || !Destination) return false;
    if(!Source->LinkedTo.Contains(Destination) && !Graph->GetSchema()->TryCreateConnection(Source,Destination)) return false;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    const auto* Interface=IAnimClassInterface::GetFromClass(Blueprint->GeneratedClass);
    if(!Interface || Blueprint->Status==BS_Error) return false;
    for(const auto& Function : Interface->GetAnimBlueprintFunctions())
        if(Function.Name==TEXT("AnimGraph") && Function.InputPoseNames.Num()==1
            && Function.InputPoseNodeProperties.Num()==1) return true;
#endif
    return false;
}
