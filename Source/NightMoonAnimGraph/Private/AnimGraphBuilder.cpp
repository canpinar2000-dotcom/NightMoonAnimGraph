// Copyright 2026 NightMoon Games. All Rights Reserved.

#include "AnimGraphBuilder.h"
#include "Animation/AnimBlueprint.h"
#include "AnimGraphNode_StateMachine.h"
#include "AnimGraphNode_Root.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "EdGraph/EdGraph.h"
#include "AnimStateNode.h"
#include "AnimStateEntryNode.h"
#include "AnimStateTransitionNode.h"
#include "AnimationStateMachineGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Engine.h" 
#include "K2Node_VariableGet.h"
#include "AnimGraphNode_TransitionResult.h"
#include "EdGraph/EdGraphPin.h"
#include "Kismet/KismetMathLibrary.h"
#include "K2Node_CallFunction.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_Slot.h"

/**   Programmatically constructs a basic animation state machine and connects it
 *   into the AnimGraph of the provided AnimBlueprint. The function also adds
 *   commonly used animation variables to the AnimBlueprint's member variable list.*/
void UAnimGraphBuilder::BuildStateMachine(UObject* TargetObj, bool bIncludeInteraction, bool bIncludeJump, bool bIncludeCrouch, bool bIncludeFly, bool bIncludeCombat)
{
	UAnimBlueprint* TargetAnimBP = Cast<UAnimBlueprint>(TargetObj);

	// Eğer seçilen dosya AnimBlueprint değilse işlemi durdur
	if (!TargetAnimBP)
	{
		UE_LOG(LogTemp, Error, TEXT("NightMoon AnimGraph: Gecerli bir AnimBlueprint secilmedi!"));
		
		return;
	}

	FEdGraphPinType FloatPinType;
	FloatPinType.PinCategory = UEdGraphSchema_K2::PC_Real;
	FloatPinType.PinSubCategory = UEdGraphSchema_K2::PC_Double;

	FEdGraphPinType BoolPinType;
	BoolPinType.PinCategory = UEdGraphSchema_K2::PC_Boolean;

	FBlueprintEditorUtils::AddMemberVariable(TargetAnimBP, TEXT("Speed"), FloatPinType);
	FBlueprintEditorUtils::AddMemberVariable(TargetAnimBP, TEXT("bIsInAir"), BoolPinType);

	if (bIncludeInteraction) FBlueprintEditorUtils::AddMemberVariable(TargetAnimBP, FName("bIsInteracting"), BoolPinType);
	if (bIncludeFly)FBlueprintEditorUtils::AddMemberVariable(TargetAnimBP, FName("bIsFlying"), BoolPinType);
	if (bIncludeJump) FBlueprintEditorUtils::AddMemberVariable(TargetAnimBP, FName("bIsJumping"), BoolPinType);
	if (bIncludeCrouch) FBlueprintEditorUtils::AddMemberVariable(TargetAnimBP, FName("bIsCrouching"), BoolPinType);
	if (bIncludeCombat)
	{
		FBlueprintEditorUtils::AddMemberVariable(TargetAnimBP, FName("bIsHit"), BoolPinType);
		FBlueprintEditorUtils::AddMemberVariable(TargetAnimBP, FName("bIsDead"), BoolPinType);
		FBlueprintEditorUtils::AddMemberVariable(TargetAnimBP, FName("bIsAttacking"), BoolPinType);
		FBlueprintEditorUtils::AddMemberVariable(TargetAnimBP, FName("bIsBlocking"), BoolPinType);

	}




	// 1. Değişkenleri dışarıda tanımla
	UEdGraph* MainGraph = nullptr;
	UAnimStateEntryNode* EntryNode = nullptr;
	UAnimStateNode* IdleState = nullptr;
	UAnimStateNode* WalkRunState = nullptr;

	TArray<UEdGraph*> AllGraphs;
	AllGraphs.Append(TargetAnimBP->UbergraphPages);
	AllGraphs.Append(TargetAnimBP->FunctionGraphs);

	// AnimGraph'ı bulma döngüsü (Esnek Arama)
	for (UEdGraph* Graph : AllGraphs)
	{
		// Motorun içindeki grafik isimlerini loga yazdır (Ne bulduğunu görelim)
		UE_LOG(LogTemp, Warning, TEXT("NightMoon AnimGraph: Incelenen Graf -> %s"), *Graph->GetName());

		// İçinde AnimGraph kelimesi geçen grafiği yakala
		if (Graph->GetName().Contains(TEXT("AnimGraph")))
		{
			MainGraph = Graph;
			break;
		}
	}

	// Sessiz iptal engellendi, artık bulamazsa kırmızı hata verecek
	if (!MainGraph)
	{
		UE_LOG(LogTemp, Error, TEXT("NightMoon AnimGraph: Hedef dosya icinde 'AnimGraph' bulunamadi!"));
		
		return;
	}

	MainGraph->Modify();

	// 2. State Machine Düğümünü Oluştur ve Ana Grafiğe Ekle
	UAnimGraphNode_StateMachine* StateMachineNode = NewObject<UAnimGraphNode_StateMachine>(MainGraph);
	MainGraph->AddNode(StateMachineNode, true, true);
	StateMachineNode->CreateNewGuid();
	StateMachineNode->PostPlacedNewNode();
	StateMachineNode->AllocateDefaultPins();
	UAnimGraphNode_Root* RootNode = nullptr;
	for (UEdGraphNode* Node : MainGraph->Nodes)
	{
		RootNode = Cast<UAnimGraphNode_Root>(Node);
		if (RootNode) break;
	}

	if (RootNode)
	{
		// 1. Layered Blend Düğümünü Oluştur
		UAnimGraphNode_LayeredBoneBlend* LayeredBlendNode = NewObject<UAnimGraphNode_LayeredBoneBlend>(MainGraph);
		MainGraph->AddNode(LayeredBlendNode, true, true);
		LayeredBlendNode->NodePosX = 150;
		LayeredBlendNode->NodePosY = 0;
		LayeredBlendNode->CreateNewGuid();
		LayeredBlendNode->PostPlacedNewNode();
       
		FBranchFilter BranchFilter;
		BranchFilter.BoneName = FName("spine_01"); // Çoğu iskelette alt omurganın adıdır
		BranchFilter.BlendDepth = 1;
	   
		if (LayeredBlendNode->Node.LayerSetup.Num() > 0)
		{

			LayeredBlendNode->Node.LayerSetup[0].BranchFilters.Add(BranchFilter);

		}
		else
		{
			FInputBlendPose BlendSetup;
			BlendSetup.BranchFilters.Add(BranchFilter);
			LayeredBlendNode->Node.LayerSetup.Add(BlendSetup);
		}

		LayeredBlendNode->ReconstructNode();

		UEdGraphPin* WeightPin = LayeredBlendNode->FindPin(TEXT("BlendWeights_0"));
		if (WeightPin)
		{

			WeightPin->DefaultValue = TEXT("1.0");

		}
		// 2. Üst Gövde Slot Düğümünü Oluştur
		UAnimGraphNode_Slot* SlotNode = NewObject<UAnimGraphNode_Slot>(MainGraph);
		MainGraph->AddNode(SlotNode, true, true);
		SlotNode->NodePosX = -50;
		SlotNode->NodePosY = 150;
		SlotNode->Node.SlotName = FName("UpperBody"); // Slot adını UpperBody yapıyoruz
		SlotNode->AllocateDefaultPins();

		// 3. Omurga Ayrımını (Spine_01) Ayarla
		

		// 4. Pinleri Bul
		UEdGraphPin* SMOutputPin = nullptr;
		for (UEdGraphPin* Pin : StateMachineNode->Pins) if (Pin->Direction == EGPD_Output) SMOutputPin = Pin;

		UEdGraphPin* RootInputPin = nullptr;
		for (UEdGraphPin* Pin : RootNode->Pins) if (Pin->Direction == EGPD_Input) RootInputPin = Pin;

		UEdGraphPin* LayeredBasePosePin = LayeredBlendNode->FindPin(TEXT("BasePose"));
		UEdGraphPin* LayeredBlendPose0Pin = LayeredBlendNode->FindPin(TEXT("BlendPoses_0"));
		UEdGraphPin* LayeredOutPin = nullptr;
		for (UEdGraphPin* Pin : LayeredBlendNode->Pins) if (Pin->Direction == EGPD_Output) LayeredOutPin = Pin;

		UEdGraphPin* SlotInPin = nullptr;
		for (UEdGraphPin* Pin : SlotNode->Pins) if (Pin->Direction == EGPD_Input) SlotInPin = Pin;
		UEdGraphPin* SlotOutPin = nullptr;
		for (UEdGraphPin* Pin : SlotNode->Pins) if (Pin->Direction == EGPD_Output) SlotOutPin = Pin;

		// 5. Kabloları Bağla
		if (SMOutputPin && RootInputPin && LayeredBasePosePin && LayeredBlendPose0Pin && SlotInPin && SlotOutPin && LayeredOutPin)
		{
			RootInputPin->BreakAllPinLinks();

			// State Machine'i Hem Alt Gövdeye Hem Slot'a (Üst Gövdenin temeli olarak) bağla
			SMOutputPin->MakeLinkTo(LayeredBasePosePin);
			SMOutputPin->MakeLinkTo(SlotInPin);

			// Slot Çıkışını Layered Blend'in 0. pinine bağla
			SlotOutPin->MakeLinkTo(LayeredBlendPose0Pin);

			// Layered Blend Çıkışını Root'a bağla
			LayeredOutPin->MakeLinkTo(RootInputPin);
		}

		// Düğüm Konumlarını Hizala
		StateMachineNode->NodePosX = -300;
		StateMachineNode->NodePosY = 0;
		RootNode->NodePosX = 400;
		RootNode->NodePosY = 0;
	}
	UEdGraph* StateMachineGraph = StateMachineNode->EditorStateMachineGraph;

	if (StateMachineGraph)
	{
		// Entry (Giriş) düğümünü bul
		EntryNode = nullptr;
		for (UEdGraphNode* Node : StateMachineGraph->Nodes)
		{
			EntryNode = Cast<UAnimStateEntryNode>(Node);
			if (EntryNode) break;
		}

		// IDLE State
		IdleState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(IdleState, true, false);
		IdleState->NodePosX = 200;
		IdleState->NodePosY = 0;
		IdleState->AllocateDefaultPins();
		IdleState->PostPlacedNewNode();
		IdleState->OnRenameNode(TEXT("Idle"));
		if (IdleState->BoundGraph) IdleState->BoundGraph->Rename(*FString(TEXT("Idle")));

		// WALK/RUN State
		WalkRunState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(WalkRunState, true, false);
		WalkRunState->NodePosX = 400;
		WalkRunState->NodePosY = 0;
		WalkRunState->AllocateDefaultPins();
		WalkRunState->PostPlacedNewNode();
		WalkRunState->OnRenameNode(TEXT("Walk / Run"));
		if (WalkRunState->BoundGraph) WalkRunState->BoundGraph->Rename(*FString(TEXT("Walk / Run")));

		// Entry -> Idle Bağlantısı
		if (EntryNode && IdleState)
		{
			UEdGraphPin* EntryOutPin = EntryNode->Pins.Num() ? EntryNode->Pins[0] : nullptr;
			UEdGraphPin* IdleInPin = IdleState->GetPinAt(0);

			if (EntryOutPin && IdleInPin)
			{
				EntryOutPin->MakeLinkTo(IdleInPin);
			}
		}
	}

	// Pinleri Topla
	UEdGraphPin* IdleOutPin = nullptr;
	UEdGraphPin* IdleInPin = nullptr;
	for (UEdGraphPin* Pin : IdleState->Pins)
	{
		if (Pin->Direction == EGPD_Output) IdleOutPin = Pin;
		else if (Pin->Direction == EGPD_Input) IdleInPin = Pin;
	}

	UEdGraphPin* WalkOutPin = nullptr;
	UEdGraphPin* WalkInPin = nullptr;
	for (UEdGraphPin* Pin : WalkRunState->Pins)
	{
		if (Pin->Direction == EGPD_Output) WalkOutPin = Pin;
		else if (Pin->Direction == EGPD_Input) WalkInPin = Pin;
	}

	// Idle -> Walk
	if (IdleOutPin && WalkInPin)
	{
		UAnimStateTransitionNode* IdleToWalk = NewObject<UAnimStateTransitionNode>(StateMachineGraph);
		StateMachineGraph->AddNode(IdleToWalk, true, false);
		IdleToWalk->PostPlacedNewNode();
		IdleToWalk->AllocateDefaultPins();
		IdleOutPin->MakeLinkTo(IdleToWalk->GetPinAt(0));
		IdleToWalk->GetPinAt(1)->MakeLinkTo(WalkInPin);
	}

	// Walk -> Idle
	if (WalkOutPin && IdleInPin)
	{
		UAnimStateTransitionNode* WalkToIdle = NewObject<UAnimStateTransitionNode>(StateMachineGraph);
		StateMachineGraph->AddNode(WalkToIdle, true, false);
		WalkToIdle->PostPlacedNewNode();
		WalkToIdle->AllocateDefaultPins();
		WalkOutPin->MakeLinkTo(WalkToIdle->GetPinAt(0));
		WalkToIdle->GetPinAt(1)->MakeLinkTo(IdleInPin);
	}


	if (bIncludeInteraction)
	{

		UAnimStateNode* InteractState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(InteractState, true, false);
		InteractState->NodePosX = 200;
		InteractState->NodePosY = -150;
		InteractState->PostPlacedNewNode();
		InteractState->AllocateDefaultPins();
		InteractState->OnRenameNode(TEXT("Interaction"));
		if (InteractState->BoundGraph) InteractState->BoundGraph->Rename(*FString(TEXT("Interaction")));

		AddTransition(StateMachineGraph, IdleState, InteractState, FName("bIsInteracting"), false);
		AddTransition(StateMachineGraph, InteractState, IdleState, FName("bIsInteracting"), true);

	}

	// Opsiyonel: JUMP
	if (bIncludeJump)
	{
		UAnimStateNode* JumpStartState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(JumpStartState, true, false);
		JumpStartState->NodePosX = 200;
		JumpStartState->NodePosY = -150;
		JumpStartState->PostPlacedNewNode();
		JumpStartState->AllocateDefaultPins();
		JumpStartState->OnRenameNode(TEXT("Jump Start"));
		if (JumpStartState->BoundGraph) JumpStartState->BoundGraph->Rename(*FString(TEXT("Jump Start")));

		UAnimStateNode* InAirState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(InAirState, true, false);
		InAirState->NodePosX = 400;
		InAirState->NodePosY = -150;
		InAirState->PostPlacedNewNode();
		InAirState->AllocateDefaultPins();
		InAirState->OnRenameNode(TEXT("In Air"));
		if (InAirState->BoundGraph) InAirState->BoundGraph->Rename(*FString(TEXT("In Air")));

		UAnimStateNode* LandState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(LandState, true, false);
		LandState->NodePosX = 600;
		LandState->NodePosY = -150;
		LandState->PostPlacedNewNode();
		LandState->AllocateDefaultPins();
		LandState->OnRenameNode(TEXT("Land"));
		if (LandState->BoundGraph) LandState->BoundGraph->Rename(*FString(TEXT("Land")));

		AddTransition(StateMachineGraph, IdleState, JumpStartState, FName("bIsJumping"), false);
		AddTransition(StateMachineGraph, JumpStartState, InAirState, FName("bIsInAir"), false);
		AddTransition(StateMachineGraph, InAirState, LandState);
		AddTransition(StateMachineGraph, LandState, IdleState);
	}

	// Opsiyonel: CROUCH
	if (bIncludeCrouch)
	{
		UAnimStateNode* CrouchIdleState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(CrouchIdleState, true, false);
		CrouchIdleState->NodePosX = 200;
		CrouchIdleState->NodePosY = 150;
		CrouchIdleState->PostPlacedNewNode();
		CrouchIdleState->AllocateDefaultPins();
		CrouchIdleState->OnRenameNode(TEXT("Crouch"));
		if (CrouchIdleState->BoundGraph) CrouchIdleState->BoundGraph->Rename(*FString(TEXT("Crouch")));

		UAnimStateNode* CrouchWalkState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(CrouchWalkState, true, false);
		CrouchWalkState->NodePosX = 400;
		CrouchWalkState->NodePosY = 150;
		CrouchWalkState->PostPlacedNewNode();
		CrouchWalkState->AllocateDefaultPins();
		CrouchWalkState->OnRenameNode(TEXT("Crouch Walk"));
		if (CrouchWalkState->BoundGraph) CrouchWalkState->BoundGraph->Rename(*FString(TEXT("Crouch Walk")));

		AddTransition(StateMachineGraph, IdleState, CrouchIdleState, FName("bIsCrouching"), false);
		AddTransition(StateMachineGraph, CrouchIdleState, IdleState, FName("bIsCrouching"), true);
		AddTransition(StateMachineGraph, CrouchIdleState, CrouchWalkState);
		AddTransition(StateMachineGraph, CrouchWalkState, CrouchIdleState);
	}

	if (bIncludeFly)
	{
		UAnimStateNode* FlyState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(FlyState, true, false);
		FlyState->NodePosX = 400;
		FlyState->NodePosY = -300;
		FlyState->PostPlacedNewNode();
		FlyState->AllocateDefaultPins();
		FlyState->OnRenameNode(TEXT("Fly"));
		if (FlyState->BoundGraph) FlyState->BoundGraph->Rename(*FString(TEXT("Fly")));

		AddTransition(StateMachineGraph, IdleState, FlyState, FName("bIsFlying"), false);
		
		AddTransition(StateMachineGraph, FlyState,IdleState, FName("bIsFlying"), true);
	}


	// Opsiyonel: COMBAT
	if (bIncludeCombat)
	{
		UAnimStateNode* HitState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(HitState, true, false);
		HitState->NodePosX = 200;
		HitState->NodePosY = 300;
		HitState->PostPlacedNewNode();
		HitState->AllocateDefaultPins();
		HitState->OnRenameNode(TEXT("Hit"));
		if (HitState->BoundGraph) HitState->BoundGraph->Rename(*FString(TEXT("Hit")));

		UAnimStateNode* DeathState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(DeathState, true, false);
		DeathState->NodePosX = 400;
		DeathState->NodePosY = 300;
		DeathState->PostPlacedNewNode();
		DeathState->AllocateDefaultPins();
		DeathState->OnRenameNode(TEXT("Death"));
		if (DeathState->BoundGraph) DeathState->BoundGraph->Rename(*FString(TEXT("Death")));

		UAnimStateNode* AttackState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(AttackState, true, false);
		AttackState->NodePosY = 450;
		AttackState->NodePosX = 200;
		AttackState->PostPlacedNewNode();
		AttackState->AllocateDefaultPins();
		AttackState->OnRenameNode(TEXT("Attack"));
		if (AttackState->BoundGraph) AttackState->BoundGraph->Rename(*FString(TEXT("Attack")));

		UAnimStateNode* BlockState = NewObject<UAnimStateNode>(StateMachineGraph);
		StateMachineGraph->AddNode(BlockState, true, false);
		BlockState->NodePosX = 400;
		BlockState->NodePosY = 450;
		BlockState->PostPlacedNewNode();
		BlockState->AllocateDefaultPins();
		BlockState->OnRenameNode(TEXT("Block"));
		if (BlockState->BoundGraph) BlockState->BoundGraph->Rename(*FString(TEXT("Block")));

		AddTransition(StateMachineGraph, IdleState, AttackState, FName("bIsAttacking"), false);
		AddTransition(StateMachineGraph, AttackState, IdleState, FName("bIsAttacking"), true);
		AddTransition(StateMachineGraph, IdleState, BlockState, FName("bISBlocking"), false);
		AddTransition(StateMachineGraph, BlockState, IdleState, FName("bIsBlocking"), true);
		AddTransition(StateMachineGraph, IdleState, HitState, FName("bIsHit"), false);
		AddTransition(StateMachineGraph, HitState, IdleState, FName("bIsHit"), true);
		AddTransition(StateMachineGraph, IdleState, DeathState, FName("bIsDead"), false);
		AddTransition(StateMachineGraph, HitState, DeathState, FName("bIsDead"),false);
		AddTransition(StateMachineGraph, BlockState, HitState, FName("bIsHit"), false);
		AddTransition(StateMachineGraph, BlockState, DeathState, FName("bIsDead"), false);

	}

	

	UE_LOG(LogTemp, Warning, TEXT("NightMoon AnimGraph : State machine setup completed."));
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Green, TEXT("C++ Islem Basarili: State Machine ve Degiskenler Eklendi!"));
}



void UAnimGraphBuilder::AddTransition(UEdGraph* Graph, UAnimStateNode* From, UAnimStateNode* To, FName ConditionVarName, bool bInvert)
{

	if (!Graph || !From || !To)return;
	UAnimStateTransitionNode* Transition = NewObject<UAnimStateTransitionNode>(Graph);
	Graph->AddNode(Transition, true, false);
	Transition->PostPlacedNewNode();
	Transition->AllocateDefaultPins();

	UEdGraphPin* FromPin = nullptr;
	for (UEdGraphPin* P : From->Pins) if (P->Direction == EGPD_Output)FromPin = P;

	UEdGraphPin* ToPin = nullptr;
	for (UEdGraphPin* P : To->Pins) if (P->Direction == EGPD_Input)ToPin = P;

	if (FromPin && ToPin)
	{
		FromPin->MakeLinkTo(Transition->GetPinAt(0));
		Transition->GetPinAt(1)->MakeLinkTo(ToPin);
	}

	if (ConditionVarName != NAME_None && Transition->BoundGraph)
	{
		UAnimGraphNode_TransitionResult* ResultNode = nullptr;
		for (UEdGraphNode* Node : Transition->BoundGraph->Nodes)
		{
			ResultNode = Cast<UAnimGraphNode_TransitionResult>(Node);
			if (ResultNode) break;
		}

		if (ResultNode)
		{
			UK2Node_VariableGet* VarGetNode = NewObject<UK2Node_VariableGet>(Transition->BoundGraph);
			Transition->BoundGraph->AddNode(VarGetNode, true, false);

			VarGetNode->VariableReference.SetSelfMember(ConditionVarName);
			VarGetNode->AllocateDefaultPins();


			VarGetNode->ReconstructNode();

			VarGetNode->NodePosX = ResultNode->NodePosX - 200;
			VarGetNode->NodePosY = ResultNode->NodePosY;


			UEdGraphPin* ResultInPin = ResultNode->FindPin(TEXT("bCanEnterTransition"));
			if (!ResultInPin)
			{
				for (UEdGraphPin* Pin : ResultNode->Pins)if (Pin->Direction == EGPD_Input) { ResultInPin = Pin; break; }

			}

			UEdGraphPin* VarOutPin = nullptr;
			for (UEdGraphPin* Pin : VarGetNode->Pins)if (Pin->Direction == EGPD_Output) { VarOutPin = Pin; break; }


			if (ConditionVarName != NAME_None && Transition->BoundGraph)
			{
				// ... (ResultNode ve VarGetNode oluşturma kısımları aynı) ...

				// BURADAN İTİBAREN DEĞİŞTİR (İç içe if'leri temizledim)
				if (VarOutPin && ResultInPin)
				{
					// Motorun arayüzde manuel bağlamana izin vermesi için zorunlu tip ataması
					VarOutPin->PinType.PinCategory = UEdGraphSchema_K2::PC_Boolean;

					if (bInvert) // TERSİNE ÇEVİRME (NOT Kapısı)
					{
						UK2Node_CallFunction* NotNode = NewObject<UK2Node_CallFunction>(Transition->BoundGraph);
						NotNode->FunctionReference.SetExternalMember(FName("Not_PreBool"), UKismetMathLibrary::StaticClass());
						Transition->BoundGraph->AddNode(NotNode, true, false);
						NotNode->AllocateDefaultPins();

						// NOT düğümünün giriş pini "A"dır.
						UEdGraphPin* NotInputPin = NotNode->FindPin(TEXT("A"));

						// Güvenlik: İsmen bulamazsa ilk input pinini zorla al
						if (!NotInputPin)
						{
							for (UEdGraphPin* Pin : NotNode->Pins)
							{
								if (Pin->Direction == EGPD_Input) { NotInputPin = Pin; break; }
							}
						}

						if (NotInputPin)
						{
							VarOutPin->MakeLinkTo(NotInputPin);
						}

						NotNode->GetReturnValuePin()->MakeLinkTo(ResultInPin);
					}
					else // NORMAL BAĞLANTI
					{
						VarOutPin->MakeLinkTo(ResultInPin);
					}
				}
			}



		}
	}

}





