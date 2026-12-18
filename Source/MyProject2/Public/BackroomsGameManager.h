#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BackroomsTypes.h"
#include "BackroomsGameManager.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCageUnlockedSignature, ECageID, CageID, int32, UnlockedCageCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnPhotoPiecePlacedSignature, EPhotoPieceID, PieceID, int32, PlacedPieceCount, int32, TotalPieces);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnExitGateOpenedSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnThreatTierChangedSignature, int32, NewTier, int32, PreviousTier);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRunRandomizedSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnMatchEscapedSignature);

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API ABackroomsGameManager : public AActor
{
	GENERATED_BODY()

public:
	ABackroomsGameManager();

	// Single cached lookup per world (zero per-frame GetAllActorsOfClass calls).
	UFUNCTION(BlueprintPure, Category = "Backrooms|Manager", meta = (WorldContext = "WorldContextObject"))
	static ABackroomsGameManager* Get(const UObject* WorldContextObject);

	// --- Run Configuration ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Config")
	bool bAutoInitializeOnBeginPlay = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Config")
	bool bUseFixedSeed = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Config", meta = (EditCondition = "bUseFixedSeed"))
	int32 RandomSeed = 1337;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Config", meta = (ClampMin = "1", ClampMax = "4"))
	int32 TotalRequiredPieces = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Config")
	TArray<FCageConfig> CageConfigs;

	// --- Delegates ---

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Events")
	FOnCageUnlockedSignature OnCageUnlocked;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Events")
	FOnPhotoPiecePlacedSignature OnPhotoPiecePlaced;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Events")
	FOnExitGateOpenedSignature OnExitGateOpened;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Events")
	FOnThreatTierChangedSignature OnThreatTierChanged;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Events")
	FOnRunRandomizedSignature OnRunRandomized;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Events")
	FOnMatchEscapedSignature OnMatchEscaped;

	// --- Run Lifecycle & Randomizer ---

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Run")
	void InitializeRun(bool bForceReinitialize = false);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Run")
	void AssignHintsToSpawnPoints(int32 NumAvailableSpawnPoints);

	// --- Registry (avoids circular refs and runtime world searches) ---

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Registry")
	void RegisterCageActor(ECageID CageID, AActor* CageActor);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Registry")
	int32 RegisterHintSpawnPoint(AActor* HintSpawnPoint);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Registry")
	void RegisterHubActor(AActor* HubActor);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Registry")
	void RegisterExitGateActor(AActor* ExitGateActor);

	UFUNCTION(BlueprintPure, Category = "Backrooms|Registry")
	AActor* GetRegisteredCageActor(ECageID CageID) const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Registry")
	AActor* GetRegisteredHubActor() const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Registry")
	bool GetRegisteredHubLocation(FVector& OutLocation) const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Registry")
	AActor* GetRegisteredExitGateActor() const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Registry")
	int32 GetRegisteredHintSpawnPointCount() const { return RegisteredHintSpawnPoints.Num(); }

	// --- Gameplay Actions ---

	UFUNCTION(BlueprintPure, Category = "Backrooms|Cages")
	bool ValidateCageCode(ECageID CageID, const FString& EnteredCode) const;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Cages")
	bool UnlockCage(ECageID CageID);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Pieces")
	void NotifyPieceCollected(EPhotoPieceID PieceID);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Pieces")
	bool RegisterPhotoPiecePlaced(EPhotoPieceID PieceID);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Exit")
	void NotifyPlayerEscaped();

	// --- Queries ---

	UFUNCTION(BlueprintPure, Category = "Backrooms|Cages")
	FString GetCageCode(ECageID CageID) const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Cages")
	EPhotoPieceID GetAssignedPieceForCage(ECageID CageID) const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Cages")
	bool GetCageConfig(ECageID CageID, FCageConfig& OutConfig) const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Cages")
	bool GetCageAssignment(ECageID CageID, FCageRunAssignment& OutAssignment) const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Cages")
	bool IsCageUnlocked(ECageID CageID) const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Hints")
	bool GetHintForCage(ECageID CageID, FHintData& OutHint) const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Hints")
	bool GetHintForSpawnPointIndex(int32 SpawnPointIndex, FHintData& OutHint) const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Hints")
	const TArray<FHintData>& GetGeneratedHints() const { return GeneratedHints; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Pieces")
	bool IsPiecePlaced(EPhotoPieceID PieceID) const { return PlacedPieces.Contains(PieceID); }

	UFUNCTION(BlueprintPure, Category = "Backrooms|State")
	int32 GetUnlockedCageCount() const { return UnlockedCageCount; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|State")
	int32 GetPlacedPieceCount() const { return PlacedPieceCount; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|State")
	int32 GetTotalRequiredPieces() const { return TotalRequiredPieces; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|State")
	int32 GetCurrentThreatTier() const { return CurrentThreatTier; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|State")
	bool IsExitGateOpen() const { return bExitGateOpen; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|State")
	bool HasMatchEscaped() const { return bMatchEscaped; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|State")
	bool IsRunInitialized() const { return bRunInitialized; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|State")
	int32 GetActiveSeed() const { return ActiveSeed; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void EnsureDefaultCageConfigs();
	FString GenerateUniqueNumericCode(int32 CodeLength, TSet<FString>& UsedCodes);
	const FCageConfig* FindCageConfigInternal(ECageID CageID) const;

	template <typename T>
	void ShuffleArray(TArray<T>& Array)
	{
		const int32 LastIndex = Array.Num() - 1;
		for (int32 i = 0; i < LastIndex; ++i)
		{
			const int32 SwapIndex = RandomStream.RandRange(i, LastIndex);
			if (i != SwapIndex)
			{
				Array.Swap(i, SwapIndex);
			}
		}
	}

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|State", meta = (AllowPrivateAccess = "true"))
	bool bRunInitialized = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|State", meta = (AllowPrivateAccess = "true"))
	int32 ActiveSeed = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|State", meta = (AllowPrivateAccess = "true"))
	int32 UnlockedCageCount = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|State", meta = (AllowPrivateAccess = "true"))
	int32 PlacedPieceCount = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|State", meta = (AllowPrivateAccess = "true"))
	int32 CurrentThreatTier = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|State", meta = (AllowPrivateAccess = "true"))
	bool bExitGateOpen = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|State", meta = (AllowPrivateAccess = "true"))
	bool bMatchEscaped = false;

	UPROPERTY(VisibleInstanceOnly, Category = "Backrooms|State")
	TMap<ECageID, FCageRunAssignment> CageAssignments;

	UPROPERTY(VisibleInstanceOnly, Category = "Backrooms|State")
	TArray<FHintData> GeneratedHints;

	UPROPERTY(VisibleInstanceOnly, Category = "Backrooms|State")
	TSet<EPhotoPieceID> PlacedPieces;

	TMap<ECageID, TWeakObjectPtr<AActor>> RegisteredCages;
	TArray<TWeakObjectPtr<AActor>> RegisteredHintSpawnPoints;
	TWeakObjectPtr<AActor> RegisteredHub;
	TWeakObjectPtr<AActor> RegisteredExitGate;

	FRandomStream RandomStream;
	bool bHintsAssignedToFinalPool = false;

	static TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<ABackroomsGameManager>> CachedManagersByWorld;
};
