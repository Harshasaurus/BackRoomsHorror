#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BackroomsTypes.h"
#include "InteractableInterface.h"
#include "PhotoFrameHub.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USoundBase;
class UStaticMeshComponent;
class UTexture2D;

USTRUCT()
struct FActivePieceSnapAnim
{
	GENERATED_BODY()

	TWeakObjectPtr<AActor> PieceActor;
	EPhotoPieceID PieceID = EPhotoPieceID::None;
	FVector TargetWorldLocation = FVector::ZeroVector;
	FRotator TargetWorldRotation = FRotator::ZeroRotator;
	float ElapsedSeconds = 0.0f;
};

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API APhotoFrameHub : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	APhotoFrameHub();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<USceneComponent> Root = nullptr;

	// Outer decorative frame mounted flush against a wall (back at X=0, front facing +X).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UStaticMeshComponent> FrameMesh = nullptr;

	// Dark recessed backing board inside the frame opening.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UStaticMeshComponent> BackingBoardMesh = nullptr;

	// 2x2 quadrant piece slots: 1=Top-Left, 2=Top-Right, 3=Bottom-Left, 4=Bottom-Right.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UStaticMeshComponent> Slot1Mesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UStaticMeshComponent> Slot2Mesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UStaticMeshComponent> Slot3Mesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UStaticMeshComponent> Slot4Mesh = nullptr;

	// Faint placeholder guides for missing slots.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UStaticMeshComponent> Guide1Mesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UStaticMeshComponent> Guide2Mesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UStaticMeshComponent> Guide3Mesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UStaticMeshComponent> Guide4Mesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hub")
	TObjectPtr<UPointLightComponent> HubLight = nullptr;

	// Shared full image split across the 4 quadrants via UV tiling/offset.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hub|Visuals")
	TObjectPtr<UTexture2D> FullPhotoTexture = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hub|Visuals")
	TObjectPtr<UMaterialInterface> PhotoQuadrantBaseMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hub|Visuals")
	TObjectPtr<UMaterialInterface> BackingBoardMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hub|Visuals")
	TObjectPtr<UMaterialInterface> PlaceholderGuideMaterial = nullptr;

	// Per-quadrant torn-paper opacity & rim masks (index 0..3 = Piece1..Piece4).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hub|Visuals")
	TArray<TObjectPtr<UTexture2D>> TearMaskTextures;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hub|Visuals")
	TArray<TObjectPtr<UTexture2D>> TearRimTextures;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hub|Animation", meta = (ClampMin = "0.05", ClampMax = "1.5"))
	float SnapDurationSeconds = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hub|Animation", meta = (ClampMin = "1.0"))
	float SnapInterpSpeed = 18.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hub|Audio")
	TObjectPtr<USoundBase> PlacePieceSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hub|Audio")
	TObjectPtr<USoundBase> FrameCompletedSound = nullptr;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Hub|Visuals")
	void RefreshSlotMaterials();

	// Maps a physical slot mesh into viewer front-facing HUD index: 0=TL, 1=TR, 2=BL, 3=BR.
	UFUNCTION(BlueprintPure, Category = "Backrooms|Hub")
	int32 GetHUDQuadrantIndexForPiece(EPhotoPieceID PieceID) const;

	// Returns exact 4-bit placed-slot mask (bit 0=TL, 1=TR, 2=BL, 3=BR) from the frame's physical slots.
	UFUNCTION(BlueprintPure, Category = "Backrooms|Hub")
	uint8 GetFilledQuadrantMask() const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Hub")
	int32 GetPlacedQuadrantCount() const;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Hub")
	void PushFrameProgressToHUD() const;

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|Hub")
	void OnPiecePlacedBP(EPhotoPieceID PieceID, int32 PlacedCount);

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|Hub")
	void OnFrameRepairedBP();

	// IInteractableInterface
	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UStaticMeshComponent* GetSlotMesh(EPhotoPieceID PieceID) const;
	UStaticMeshComponent* GetGuideMesh(EPhotoPieceID PieceID) const;
	void StepSnapAnimations();
	void FinalizePiecePlacement(EPhotoPieceID PieceID, AActor* HeldActor);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> SlotMIDs;

	TArray<FActivePieceSnapAnim> ActiveSnapAnims;
	FTimerHandle SnapAnimTimerHandle;
};
