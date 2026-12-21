#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BackroomsEditorUtils.generated.h"

class UBlueprint;
class UFont;
class UFontFace;
class UWorld;

// Editor-only utility for safely stripping dead legacy Blueprint graph nodes/variables referencing deleted UI assets.
UCLASS()
class MYPROJECT2_API UBackroomsEditorUtils : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Backrooms|Editor")
	static int32 StripLegacyUINodesFromBlueprint(UBlueprint* Blueprint, const TArray<FString>& Keywords);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Editor")
	static int32 StripLegacyUINodesFromLevel(UWorld* World, const TArray<FString>& Keywords);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Editor")
	static bool ConfigureCompositeVCRFont(UFont* FontAsset, UFontFace* FontFaceAsset);
};
