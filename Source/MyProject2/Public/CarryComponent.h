#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BackroomsTypes.h"
#include "CarryComponent.generated.h"

class UAudioComponent;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCarriedPieceChangedSignature, AActor*, PieceActor, EPhotoPieceID, PieceID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCarryFeedbackSignature, const FText&, Message);

UCLASS(ClassGroup = (Backrooms), Blueprintable, BlueprintType, meta = (BlueprintSpawnableComponent))
class MYPROJECT2_API UCarryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCarryComponent();

	// --- Tuning Properties ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry")
	FName HoldSocketName = TEXT("Hand_R_Carry");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry")
	FVector CameraHoldOffset = FVector(48.0f, 24.0f, -18.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry")
	FRotator CameraHoldRotation = FRotator(0.0f, -15.0f, 0.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry|Tension", meta = (ClampMin = "1.0", ClampMax = "2.5"))
	float CarryStaminaDrainMultiplier = 1.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry|Tension", meta = (ClampMin = "1.0", ClampMax = "2.5"))
	float CarryNoiseRadiusMultiplier = 1.18f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry|Tension", meta = (ClampMin = "0.5", ClampMax = "1.0"))
	float CarryWeightSpeedMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry|Drop", meta = (ClampMin = "30.0", ClampMax = "200.0"))
	float DropForwardDistance = 85.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry|Drop")
	float DropUpOffset = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry|Audio")
	TObjectPtr<USoundBase> HeldWhisperSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry|Audio", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float HeldWhisperVolume = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Carry|Feedback")
	FText HandsFullMessage = NSLOCTEXT("Backrooms", "HandsFull", "Hands full — return this piece to the Photo Frame first");

	// --- Delegates ---

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Carry|Events")
	FOnCarriedPieceChangedSignature OnCarriedPieceChanged;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Carry|Events")
	FOnCarryFeedbackSignature OnCarryFeedback;

	// --- Core API (strict capacity = 1) ---

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Carry")
	bool TryPickupPiece(AActor* PieceActor, EPhotoPieceID PieceID);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Carry")
	bool DropCarriedPiece();

	// Removes the held piece cleanly for placement into the Photo Frame Hub (does not enable physics).
	UFUNCTION(BlueprintCallable, Category = "Backrooms|Carry")
	bool ConsumeCarriedPiece(AActor*& OutPieceActor, EPhotoPieceID& OutPieceID);

	// --- Queries ---

	UFUNCTION(BlueprintPure, Category = "Backrooms|Carry")
	bool IsCarrying() const { return CarriedPieceActor.IsValid() && CarriedPieceID != EPhotoPieceID::None; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Carry")
	AActor* GetCarriedPieceActor() const { return CarriedPieceActor.Get(); }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Carry")
	EPhotoPieceID GetCarriedPieceID() const { return CarriedPieceID; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Carry|Tension")
	float GetStaminaDrainMultiplier() const { return IsCarrying() ? CarryStaminaDrainMultiplier : 1.0f; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Carry|Tension")
	float GetNoiseRadiusMultiplier() const { return IsCarrying() ? CarryNoiseRadiusMultiplier : 1.0f; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Carry|Tension")
	float GetMoveSpeedMultiplier() const { return IsCarrying() ? CarryWeightSpeedMultiplier : 1.0f; }

	// Allows Phase 3 Photo Piece to supply its own whisper cue when carried.
	UFUNCTION(BlueprintCallable, Category = "Backrooms|Carry|Audio")
	void StartWhisperAudio(USoundBase* OverrideWhisper = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Carry|Audio")
	void StopWhisperAudio();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void AttachPieceToOwner(AActor* PieceActor);
	void SetPiecePhysicsEnabled(AActor* PieceActor, bool bEnabled) const;

	TWeakObjectPtr<AActor> CarriedPieceActor;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|Carry", meta = (AllowPrivateAccess = "true"))
	EPhotoPieceID CarriedPieceID = EPhotoPieceID::None;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveWhisperComponent = nullptr;
};
