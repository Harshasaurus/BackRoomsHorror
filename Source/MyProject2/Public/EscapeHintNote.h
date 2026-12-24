#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InteractableInterface.h"
#include "EscapeHintNote.generated.h"

class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API AEscapeHintNote : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	AEscapeHintNote();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|EscapeNote")
	TObjectPtr<USceneComponent> Root = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|EscapeNote")
	TObjectPtr<UStaticMeshComponent> PaperMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|EscapeNote")
	TObjectPtr<UBoxComponent> InteractBox = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|EscapeNote")
	TObjectPtr<UStaticMesh> EquippedNoteMeshAsset = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|EscapeNote")
	FText PickupPrompt = FText::FromString(TEXT("[E] PICK UP NOTE"));

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|EscapeNote")
	bool bCollected = false;

	// IInteractableInterface
	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;
};
