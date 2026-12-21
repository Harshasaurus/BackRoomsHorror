#include "BackroomsEditorUtils.h"
#include "MyProject2.h"

#if WITH_EDITOR
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Engine/Level.h"
#include "Engine/LevelScriptBlueprint.h"
#include "Engine/World.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/UObjectGlobals.h"

static bool DoesPinReferenceKeyword(const UEdGraphPin* Pin, const TArray<FString>& Keywords)
{
	if (!Pin)
	{
		return false;
	}
	auto Matches = [&](const FString& Str) -> bool
	{
		if (Str.IsEmpty())
		{
			return false;
		}
		for (const FString& Kw : Keywords)
		{
			if (!Kw.IsEmpty() && Str.Contains(Kw, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	};

	if (Pin->DefaultObject && Matches(Pin->DefaultObject->GetPathName()))
	{
		return true;
	}
	if (Pin->PinType.PinSubCategoryObject.IsValid() && Matches(Pin->PinType.PinSubCategoryObject->GetPathName()))
	{
		return true;
	}
	if (Matches(Pin->DefaultValue))
	{
		return true;
	}
	return false;
}

static int32 StripFromBPInternal(UBlueprint* Blueprint, const TArray<FString>& Keywords)
{
	if (!Blueprint)
	{
		return 0;
	}

	int32 RemovedCount = 0;

	// 1. Collect all graphs on the Blueprint
	TArray<UEdGraph*> AllGraphs;
	Blueprint->GetAllGraphs(AllGraphs);

	// Collect nodes referencing deleted UI classes or matching dead CreateWidget/AddToViewport chains.
	TSet<UEdGraphNode*> NodesToRemove;
	for (UEdGraph* Graph : AllGraphs)
	{
		if (!Graph)
		{
			continue;
		}
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (!Node)
			{
				continue;
			}
			bool bHit = false;
			for (const UEdGraphPin* Pin : Node->Pins)
			{
				if (DoesPinReferenceKeyword(Pin, Keywords))
				{
					bHit = true;
					break;
				}
			}
			if (bHit)
			{
				NodesToRemove.Add(Node);
				UE_LOG(LogBackrooms, Log, TEXT("[EditorCleanup] Removing node '%s' (%s) in BP '%s' graph '%s'"),
					*Node->GetName(), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(),
					*Blueprint->GetName(), *Graph->GetName());
			}
		}
	}

	// Expand to direct consumers of removed widget ReturnValue pins (e.g. AddToViewport / VariableSet) so no dangling Target pin errors remain.
	TSet<UEdGraphNode*> ExtraToRemove;
	for (UEdGraphNode* Node : NodesToRemove)
	{
		if (!Node) continue;
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->Direction == EGPD_Output && (Pin->PinName == TEXT("ReturnValue") || Pin->PinType.PinCategory == TEXT("object")))
			{
				for (UEdGraphPin* Linked : Pin->LinkedTo)
				{
					if (Linked && Linked->GetOwningNode() && Linked->PinName == TEXT("self"))
					{
						ExtraToRemove.Add(Linked->GetOwningNode());
					}
				}
			}
		}
	}
	NodesToRemove.Append(ExtraToRemove);

	for (UEdGraphNode* Node : NodesToRemove)
	{
		if (Node && Node->GetGraph())
		{
			Node->BreakAllNodeLinks();
			FBlueprintEditorUtils::RemoveNode(Blueprint, Node, true);
			++RemovedCount;
		}
	}

	// 2. Remove member variables whose type references deleted UI classes.
	TArray<FName> VarsToRemove;
	for (const FBPVariableDescription& Var : Blueprint->NewVariables)
	{
		if (Var.VarType.PinSubCategoryObject.IsValid())
		{
			const FString TypePath = Var.VarType.PinSubCategoryObject->GetPathName();
			for (const FString& Kw : Keywords)
			{
				if (!Kw.IsEmpty() && TypePath.Contains(Kw, ESearchCase::IgnoreCase))
				{
					VarsToRemove.Add(Var.VarName);
					UE_LOG(LogBackrooms, Log, TEXT("[EditorCleanup] Removing variable '%s' (%s) in BP '%s'"),
						*Var.VarName.ToString(), *TypePath, *Blueprint->GetName());
					break;
				}
			}
		}
	}
	for (const FName& VarName : VarsToRemove)
	{
		FBlueprintEditorUtils::RemoveMemberVariable(Blueprint, VarName);
		++RemovedCount;
	}

	if (RemovedCount > 0)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
	}
	return RemovedCount;
}
#endif

int32 UBackroomsEditorUtils::StripLegacyUINodesFromBlueprint(UBlueprint* Blueprint, const TArray<FString>& Keywords)
{
#if WITH_EDITOR
	return StripFromBPInternal(Blueprint, Keywords);
#else
	(void)Blueprint;
	(void)Keywords;
	return 0;
#endif
}

int32 UBackroomsEditorUtils::StripLegacyUINodesFromLevel(UWorld* World, const TArray<FString>& Keywords)
{
#if WITH_EDITOR
	if (!World || !World->PersistentLevel)
	{
		return 0;
	}
	ULevelScriptBlueprint* LSB = World->PersistentLevel->GetLevelScriptBlueprint(true);
	if (!LSB)
	{
		return 0;
	}
	return StripFromBPInternal(LSB, Keywords);
#else
	(void)World;
	(void)Keywords;
	return 0;
#endif
}

bool UBackroomsEditorUtils::ConfigureCompositeVCRFont(UFont* FontAsset, UFontFace* FontFaceAsset)
{
#if WITH_EDITOR
	if (!FontAsset || !FontFaceAsset)
	{
		return false;
	}
	FontAsset->FontCacheType = EFontCacheType::Runtime;
	FCompositeFont& Comp = FontAsset->CompositeFont;
	Comp.DefaultTypeface.Fonts.Empty();
	FTypefaceEntry& Entry = Comp.DefaultTypeface.Fonts.AddDefaulted_GetRef();
	Entry.Name = FName(TEXT("Default"));
	Entry.Font = FFontData(FontFaceAsset);
	FontAsset->Modify();
	FontAsset->PostEditChange();
	UE_LOG(LogBackrooms, Log, TEXT("[EditorFont] Wired composite UFont '%s' -> FontFace '%s' (Typeface='Default', Runtime cache)"),
		*FontAsset->GetPathName(), *FontFaceAsset->GetPathName());
	return true;
#else
	(void)FontAsset;
	(void)FontFaceAsset;
	return false;
#endif
}
