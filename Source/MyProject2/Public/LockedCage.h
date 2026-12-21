#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BackroomsTypes.h"
#include "InteractableInterface.h"
#include "LockedCage.generated.h"

class APhotoPieceActor;
class UBoxComponent;
class UKeypadWidget;
class UPointLightComponent;
class USceneComponent;
class USoundBase;
class UStaticMeshComponent;

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API ALockedCage : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	ALockedCage();

	// --- Components (assign final meshes in BP_LockedCage) ---

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Cage")
	TObjectPtr<USceneComponent> Root = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Cage")
	TObjectPtr<UStaticMeshComponent> CageBodyMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Cage")
	TObjectPtr<USceneComponent> DoorPivot = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Cage")
	TObjectPtr<UStaticMeshComponent> DoorMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Cage")
	TObjectPtr<UStaticMeshComponent> KeypadMesh = nullptr;

	// Optional companion screen mesh for multi-part codelock GLB imports (rides on KeypadMesh).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Cage")
	TObjectPtr<UStaticMeshComponent> KeypadScreenMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Cage")
	TObjectPtr<USceneComponent> PieceSpawnPoint = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Cage")
	TObjectPtr<UPointLightComponent> StatusLight = nullptr;

	// Physical lock barrier blocking entry and item pickup until passcode succeeds.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Cage")
	TObjectPtr<UBoxComponent> CageDoorBlocker = nullptr;

	// --- Config ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage")
	ECageID CageID = ECageID::Cage1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage")
	TSubclassOf<UKeypadWidget> KeypadWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage")
	TSubclassOf<APhotoPieceActor> PhotoPieceClass;

	// Optional manually-placed piece; auto-spawns one at PieceSpawnPoint if null.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage")
	TObjectPtr<APhotoPieceActor> LinkedPhotoPiece = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage|Door")
	bool bUseSlideAnimation = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage|Door")
	FRotator DoorOpenRotationOffset = FRotator(0.0f, -105.0f, 0.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage|Door")
	FVector DoorOpenLocationOffset = FVector(0.0f, 0.0f, 180.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage|Door", meta = (ClampMin = "0.5"))
	float DoorOpenInterpSpeed = 3.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage|Audio")
	TObjectPtr<USoundBase> UnlockSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage|Audio")
	TObjectPtr<USoundBase> ErrorSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage|Audio")
	TObjectPtr<USoundBase> StaticGlitchSound = nullptr;

	// --- API ---

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Cage")
	bool TrySubmitCode(const FString& EnteredCode);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Cage")
	void OpenCage();

	UFUNCTION(BlueprintPure, Category = "Backrooms|Cage")
	bool IsUnlocked() const { return bIsUnlocked; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Cage")
	int32 GetCodeLength() const { return CachedCodeLength; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Cage")
	FText GetCageDisplayLabel() const { return CachedDisplayLabel; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Cage")
	FLinearColor GetIndicatorColor() const { return CachedIndicatorColor; }

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|Cage")
	void OnCageOpenedBP();

	// IInteractableInterface
	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleRunRandomized();

	void SyncWithGameManager();
	void StepDoorAnimation();

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|Cage", meta = (AllowPrivateAccess = "true"))
	bool bIsUnlocked = false;

	int32 CachedCodeLength = 4;
	FText CachedDisplayLabel = NSLOCTEXT("Backrooms", "DefaultCage", "LOCKED CAGE");
	FLinearColor CachedIndicatorColor = FLinearColor::Yellow;

	FVector DoorClosedLoc = FVector::ZeroVector;
	FRotator DoorClosedRot = FRotator::ZeroRotator;
	FVector DoorTargetLoc = FVector::ZeroVector;
	FRotator DoorTargetRot = FRotator::ZeroRotator;

	FTimerHandle DoorAnimTimerHandle;
};
