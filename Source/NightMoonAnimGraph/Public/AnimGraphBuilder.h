// Copyright 2026 NightMoon Games. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AnimGraphBuilder.generated.h"


class UAnimBlueprint;
class UAnimStateNode;

UCLASS()
class NIGHTMOONANIMGRAPH_API UAnimGraphBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public: // DİKKAT: Blueprint fonksiyonları kesinlikle public olmalıdır!

	UFUNCTION(BlueprintCallable, Category = "NightMoon|AnimGraph")
	static void BuildStateMachine(UObject* TargetObj,bool bIncludeInteraction ,bool bIncludeJump, bool bIncludeCrouch,bool bIncludeFly ,bool bIncludeCombat);

	static void AddTransition(UEdGraph* Graph, UAnimStateNode* From, UAnimStateNode* To, FName ConditionVarName = NAME_None, bool bInvert = false);

};