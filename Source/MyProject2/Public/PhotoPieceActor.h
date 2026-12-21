#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BackroomsTypes.h"
#include "InteractableInterface.h"
#include "PhotoPieceActor.generated.h"

class UAudioComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USoundBase;
class UStaticMeshComponent;
class UTexture2D;

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API APhotoPieceActor : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	APhotoPieceActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|PhotoPiece")
	TObjectPtr<UStaticMeshComponent> PieceMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|PhotoPiece")
	TObjectPtr<UAudioComponent> WorldWhisperAudio = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|PhotoPiece")
	EPhotoPieceID PieceID = EPhotoPieceID::Piece1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|PhotoPiece")
	bool bLockedInCage = false;

	// Shared full photograph split into 2x2 UV quadrants automatically per PieceID.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|PhotoPiece|Visuals")
	TObjectPtr<UTexture2D> FullPhotoTexture = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|PhotoPiece|Visuals")
	TObjectPtr<UMaterialInterface> PhotoQuadrantBaseMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|PhotoPiece|Audio")
	TObjectPtr<USoundBase> WhisperSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|PhotoPiece|Audio", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WhisperVolume = 0.25f;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|PhotoPiece")
	void SetPieceID(EPhotoPieceID NewPieceID);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|PhotoPiece")
	void SetLockedInCage(bool bNewLocked);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|PhotoPiece|Visuals")
	void ApplyQuadrantMaterial();

	// Shared helper: Top-Left=Piece1 (0,0), Top-Right=Piece2 (0.5,0), Bottom-Left=Piece3 (0,0.5), Bottom-Right=Piece4 (0.5,0.5).
	static FVector2D GetUVOffsetForPiece(EPhotoPieceID InPieceID);

	// IInteractableInterface
	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> QuadrantMID = nullptr;
};
