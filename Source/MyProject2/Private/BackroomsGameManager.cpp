#include "BackroomsGameManager.h"
#include "MyProject2.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"

TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<ABackroomsGameManager>> ABackroomsGameManager::CachedManagersByWorld;

namespace
{
	const TArray<ECageID>& GetCanonicalCageOrder()
	{
		static const TArray<ECageID> Order = {
			ECageID::Cage1,
			ECageID::Cage2,
			ECageID::Cage3,
			ECageID::Cage4
		};
		return Order;
	}

	const TArray<EPhotoPieceID>& GetCanonicalPieceOrder()
	{
		static const TArray<EPhotoPieceID> Order = {
			EPhotoPieceID::Piece1,
			EPhotoPieceID::Piece2,
			EPhotoPieceID::Piece3,
			EPhotoPieceID::Piece4
		};
		return Order;
	}
}

ABackroomsGameManager::ABackroomsGameManager()
{
	PrimaryActorTick.bCanEverTick = false;
	EnsureDefaultCageConfigs();
}

ABackroomsGameManager* ABackroomsGameManager::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}

	UWorld* World = WorldContextObject->GetWorld();
	if (!World)
	{
		return nullptr;
	}

	if (TWeakObjectPtr<ABackroomsGameManager>* Found = CachedManagersByWorld.Find(World))
	{
		if (Found->IsValid())
		{
			return Found->Get();
		}
		CachedManagersByWorld.Remove(World);
	}

	for (TActorIterator<ABackroomsGameManager> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			CachedManagersByWorld.Add(World, *It);
			return *It;
		}
	}

	return nullptr;
}

void ABackroomsGameManager::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		CachedManagersByWorld.Add(World, this);
	}

	EnsureDefaultCageConfigs();

	if (bAutoInitializeOnBeginPlay)
	{
		InitializeRun(false);
	}
}

void ABackroomsGameManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		CachedManagersByWorld.Remove(World);
	}

	// Prune stale entries from other torn-down worlds.
	for (auto It = CachedManagersByWorld.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || !It.Value().IsValid())
		{
			It.RemoveCurrent();
		}
	}

	Super::EndPlay(EndPlayReason);
}

void ABackroomsGameManager::EnsureDefaultCageConfigs()
{
	auto HasCage = [this](ECageID ID) -> bool
	{
		for (const FCageConfig& Cfg : CageConfigs)
		{
			if (Cfg.CageID == ID)
			{
				return true;
			}
		}
		return false;
	};

	auto AddDefaultIfMissing = [&](ECageID ID, const TCHAR* Label, const TCHAR* Clue, const FLinearColor& Color)
	{
		if (!HasCage(ID))
		{
			FCageConfig Cfg;
			Cfg.CageID = ID;
			Cfg.DisplayLabel = FText::FromString(Label);
			Cfg.EnvironmentalClue = FText::FromString(Clue);
			Cfg.IndicatorColor = Color;
			Cfg.CodeLength = 4;
			Cfg.bUseEnvironmentalClue = false;
			CageConfigs.Add(Cfg);
		}
	};

	AddDefaultIfMissing(ECageID::Cage1, TEXT("RED CAGE"), TEXT("The cage near the rusted vent"), FLinearColor(0.90f, 0.15f, 0.15f));
	AddDefaultIfMissing(ECageID::Cage2, TEXT("BLUE CAGE"), TEXT("The cage beneath the leaking pipe"), FLinearColor(0.15f, 0.45f, 0.95f));
	AddDefaultIfMissing(ECageID::Cage3, TEXT("YELLOW CAGE"), TEXT("The cage by the humming transformer"), FLinearColor(0.95f, 0.85f, 0.15f));
	AddDefaultIfMissing(ECageID::Cage4, TEXT("GREEN CAGE"), TEXT("The cage beside the damp stairwell"), FLinearColor(0.15f, 0.85f, 0.30f));
}

void ABackroomsGameManager::InitializeRun(bool bForceReinitialize)
{
	if (bRunInitialized && !bForceReinitialize)
	{
		return;
	}

	EnsureDefaultCageConfigs();

	// Seed stream deterministically for testing or with fresh entropy per run.
	if (bUseFixedSeed)
	{
		ActiveSeed = RandomSeed;
	}
	else
	{
		const uint64 Cycles = FPlatformTime::Cycles64();
		const uint32 GuidHash = GetTypeHash(FGuid::NewGuid());
		ActiveSeed = static_cast<int32>((Cycles ^ (Cycles >> 32) ^ GuidHash) & 0x7FFFFFFF);
	}
	RandomStream.Initialize(ActiveSeed);

	UnlockedCageCount = 0;
	PlacedPieceCount = 0;
	CurrentThreatTier = 0;
	bExitGateOpen = false;
	bMatchEscaped = false;
	bHintsAssignedToFinalPool = false;

	CageAssignments.Empty();
	GeneratedHints.Empty();
	PlacedPieces.Empty();

	const TArray<ECageID>& Cages = GetCanonicalCageOrder();
	TArray<EPhotoPieceID> ShuffledPieces = GetCanonicalPieceOrder();
	ShuffleArray(ShuffledPieces);

	TSet<FString> UsedCodes;

	for (int32 i = 0; i < Cages.Num(); ++i)
	{
		const ECageID CageID = Cages[i];
		const FCageConfig* Config = FindCageConfigInternal(CageID);
		const int32 CodeLength = Config ? FMath::Clamp(Config->CodeLength, 3, 8) : 4;

		FCageRunAssignment Assignment;
		Assignment.CageID = CageID;
		Assignment.AssignedPiece = ShuffledPieces[i];
		Assignment.NumericCode = GenerateUniqueNumericCode(CodeLength, UsedCodes);
		Assignment.bIsUnlocked = false;
		Assignment.bPieceCollected = false;
		Assignment.bPiecePlaced = false;
		Assignment.AssignedHintPointIndex = INDEX_NONE;
		CageAssignments.Add(CageID, Assignment);

		FHintData Hint;
		Hint.TargetCageID = CageID;
		Hint.NumericCode = Assignment.NumericCode;
		Hint.CageIdentifier = Config ? Config->DisplayLabel : FText::FromString(TEXT("UNKNOWN CAGE"));
		Hint.ClueText = (Config && Config->bUseEnvironmentalClue && !Config->EnvironmentalClue.IsEmpty())
			? Config->EnvironmentalClue
			: Hint.CageIdentifier;
		Hint.IndicatorColor = Config ? Config->IndicatorColor : FLinearColor::White;
		Hint.bUseEnvironmentalClue = Config ? Config->bUseEnvironmentalClue : false;
		Hint.AssignedSpawnPointIndex = i;
		GeneratedHints.Add(Hint);
	}

	// If at least 4 anchors are already registered, shuffle across them immediately.
	if (RegisteredHintSpawnPoints.Num() >= GeneratedHints.Num())
	{
		AssignHintsToSpawnPoints(RegisteredHintSpawnPoints.Num());
	}
	else
	{
		// Assign shuffled fallback indices across the expected 4 slots until anchors finish registering.
		AssignHintsToSpawnPoints(GeneratedHints.Num());
		bHintsAssignedToFinalPool = false;
	}

	bRunInitialized = true;

#if !UE_BUILD_SHIPPING
	UE_LOG(LogBackrooms, Log, TEXT("Backrooms run initialized (Seed=%d, HintAnchors=%d)"), ActiveSeed, RegisteredHintSpawnPoints.Num());
	for (const ECageID CageID : Cages)
	{
		if (const FCageRunAssignment* A = CageAssignments.Find(CageID))
		{
			UE_LOG(LogBackrooms, Log, TEXT("  Cage %d -> Piece %d | Code=%s | HintSlot=%d"),
				static_cast<int32>(A->CageID),
				static_cast<int32>(A->AssignedPiece),
				*A->NumericCode,
				A->AssignedHintPointIndex);
		}
	}
#endif

	OnRunRandomized.Broadcast();
}

void ABackroomsGameManager::AssignHintsToSpawnPoints(int32 NumAvailableSpawnPoints)
{
	const int32 HintCount = GeneratedHints.Num();
	if (HintCount == 0 || NumAvailableSpawnPoints <= 0)
	{
		return;
	}

	TArray<int32> Pool;
	Pool.Reserve(NumAvailableSpawnPoints);
	for (int32 i = 0; i < NumAvailableSpawnPoints; ++i)
	{
		Pool.Add(i);
	}
	ShuffleArray(Pool);

	for (int32 i = 0; i < HintCount; ++i)
	{
		const int32 SlotIndex = (i < Pool.Num()) ? Pool[i] : (i % Pool.Num());
		GeneratedHints[i].AssignedSpawnPointIndex = SlotIndex;

		if (FCageRunAssignment* Assignment = CageAssignments.Find(GeneratedHints[i].TargetCageID))
		{
			Assignment->AssignedHintPointIndex = SlotIndex;
		}
	}

	bHintsAssignedToFinalPool = (NumAvailableSpawnPoints >= HintCount && RegisteredHintSpawnPoints.Num() >= HintCount);
}

FString ABackroomsGameManager::GenerateUniqueNumericCode(int32 CodeLength, TSet<FString>& UsedCodes)
{
	const int32 ClampedLen = FMath::Clamp(CodeLength, 3, 8);
	int32 MaxExclusive = 1;
	for (int32 i = 0; i < ClampedLen; ++i)
	{
		MaxExclusive *= 10;
	}

	const int32 MaxAttempts = 1000;
	for (int32 Attempt = 0; Attempt < MaxAttempts; ++Attempt)
	{
		const int32 Value = RandomStream.RandRange(0, MaxExclusive - 1);
		FString Candidate = FString::Printf(TEXT("%0*d"), ClampedLen, Value);
		if (!UsedCodes.Contains(Candidate))
		{
			UsedCodes.Add(Candidate);
			return Candidate;
		}
	}

	// Deterministic collision-free fallback.
	for (int32 Value = 0; Value < MaxExclusive; ++Value)
	{
		FString Candidate = FString::Printf(TEXT("%0*d"), ClampedLen, Value);
		if (!UsedCodes.Contains(Candidate))
		{
			UsedCodes.Add(Candidate);
			return Candidate;
		}
	}

	return FString::ChrN(ClampedLen, TEXT('0'));
}

const FCageConfig* ABackroomsGameManager::FindCageConfigInternal(ECageID CageID) const
{
	for (const FCageConfig& Cfg : CageConfigs)
	{
		if (Cfg.CageID == CageID)
		{
			return &Cfg;
		}
	}
	return nullptr;
}

void ABackroomsGameManager::RegisterCageActor(ECageID CageID, AActor* CageActor)
{
	if (CageID != ECageID::None && IsValid(CageActor))
	{
		RegisteredCages.Add(CageID, CageActor);
	}
}

int32 ABackroomsGameManager::RegisterHintSpawnPoint(AActor* HintSpawnPoint)
{
	if (!IsValid(HintSpawnPoint))
	{
		return INDEX_NONE;
	}

	for (int32 i = 0; i < RegisteredHintSpawnPoints.Num(); ++i)
	{
		if (RegisteredHintSpawnPoints[i].Get() == HintSpawnPoint)
		{
			return i;
		}
	}

	const int32 NewIndex = RegisteredHintSpawnPoints.Add(HintSpawnPoint);

	// If run already initialized before anchors registered, re-distribute once at least 4 exist.
	if (bRunInitialized && !bHintsAssignedToFinalPool && RegisteredHintSpawnPoints.Num() >= GeneratedHints.Num())
	{
		AssignHintsToSpawnPoints(RegisteredHintSpawnPoints.Num());
		OnRunRandomized.Broadcast();
	}

	return NewIndex;
}

void ABackroomsGameManager::RegisterHubActor(AActor* HubActor)
{
	if (IsValid(HubActor))
	{
		RegisteredHub = HubActor;
	}
}

void ABackroomsGameManager::RegisterExitGateActor(AActor* ExitGateActor)
{
	if (IsValid(ExitGateActor))
	{
		RegisteredExitGate = ExitGateActor;
	}
}

AActor* ABackroomsGameManager::GetRegisteredCageActor(ECageID CageID) const
{
	if (const TWeakObjectPtr<AActor>* Found = RegisteredCages.Find(CageID))
	{
		return Found->IsValid() ? Found->Get() : nullptr;
	}
	return nullptr;
}

AActor* ABackroomsGameManager::GetRegisteredHubActor() const
{
	return RegisteredHub.IsValid() ? RegisteredHub.Get() : nullptr;
}

bool ABackroomsGameManager::GetRegisteredHubLocation(FVector& OutLocation) const
{
	if (RegisteredHub.IsValid())
	{
		OutLocation = RegisteredHub->GetActorLocation();
		return true;
	}
	return false;
}

AActor* ABackroomsGameManager::GetRegisteredExitGateActor() const
{
	return RegisteredExitGate.IsValid() ? RegisteredExitGate.Get() : nullptr;
}

bool ABackroomsGameManager::ValidateCageCode(ECageID CageID, const FString& EnteredCode) const
{
	const FCageRunAssignment* Assignment = CageAssignments.Find(CageID);
	if (!Assignment || Assignment->bIsUnlocked)
	{
		return false;
	}

	const FString Trimmed = EnteredCode.TrimStartAndEnd();
	return !Trimmed.IsEmpty() && Trimmed.Equals(Assignment->NumericCode, ESearchCase::CaseSensitive);
}

bool ABackroomsGameManager::UnlockCage(ECageID CageID)
{
	FCageRunAssignment* Assignment = CageAssignments.Find(CageID);
	if (!Assignment || Assignment->bIsUnlocked)
	{
		return false;
	}

	Assignment->bIsUnlocked = true;
	++UnlockedCageCount;

	const int32 PreviousTier = CurrentThreatTier;
	CurrentThreatTier = FMath::Clamp(UnlockedCageCount, 0, 4);

	UE_LOG(LogBackrooms, Log, TEXT("Cage %d unlocked! UnlockedCount=%d ThreatTier=%d"),
		static_cast<int32>(CageID), UnlockedCageCount, CurrentThreatTier);

	OnCageUnlocked.Broadcast(CageID, UnlockedCageCount);

	if (CurrentThreatTier != PreviousTier)
	{
		OnThreatTierChanged.Broadcast(CurrentThreatTier, PreviousTier);
	}

	return true;
}

void ABackroomsGameManager::NotifyPieceCollected(EPhotoPieceID PieceID)
{
	if (PieceID == EPhotoPieceID::None)
	{
		return;
	}

	for (TPair<ECageID, FCageRunAssignment>& Pair : CageAssignments)
	{
		if (Pair.Value.AssignedPiece == PieceID)
		{
			Pair.Value.bPieceCollected = true;
			break;
		}
	}
}

bool ABackroomsGameManager::RegisterPhotoPiecePlaced(EPhotoPieceID PieceID)
{
	if (PieceID == EPhotoPieceID::None || PlacedPieces.Contains(PieceID))
	{
		return false;
	}

	PlacedPieces.Add(PieceID);
	PlacedPieceCount = PlacedPieces.Num();

	for (TPair<ECageID, FCageRunAssignment>& Pair : CageAssignments)
	{
		if (Pair.Value.AssignedPiece == PieceID)
		{
			Pair.Value.bPiecePlaced = true;
			break;
		}
	}

	UE_LOG(LogBackrooms, Log, TEXT("Photo Piece %d placed (%d/%d)"),
		static_cast<int32>(PieceID), PlacedPieceCount, TotalRequiredPieces);

	OnPhotoPiecePlaced.Broadcast(PieceID, PlacedPieceCount, TotalRequiredPieces);

	if (!bExitGateOpen && PlacedPieceCount >= TotalRequiredPieces)
	{
		bExitGateOpen = true;
		UE_LOG(LogBackrooms, Log, TEXT("Photo Frame repaired! Exit Gate opened."));
		OnExitGateOpened.Broadcast();
	}

	return true;
}

void ABackroomsGameManager::NotifyPlayerEscaped()
{
	if (bMatchEscaped)
	{
		return;
	}

	bMatchEscaped = true;
	UE_LOG(LogBackrooms, Log, TEXT("Player escaped the Backrooms!"));
	OnMatchEscaped.Broadcast();
}

FString ABackroomsGameManager::GetCageCode(ECageID CageID) const
{
	if (const FCageRunAssignment* Assignment = CageAssignments.Find(CageID))
	{
		return Assignment->NumericCode;
	}
	return FString();
}

EPhotoPieceID ABackroomsGameManager::GetAssignedPieceForCage(ECageID CageID) const
{
	if (const FCageRunAssignment* Assignment = CageAssignments.Find(CageID))
	{
		return Assignment->AssignedPiece;
	}
	return EPhotoPieceID::None;
}

bool ABackroomsGameManager::GetCageConfig(ECageID CageID, FCageConfig& OutConfig) const
{
	if (const FCageConfig* Config = FindCageConfigInternal(CageID))
	{
		OutConfig = *Config;
		return true;
	}
	return false;
}

bool ABackroomsGameManager::GetCageAssignment(ECageID CageID, FCageRunAssignment& OutAssignment) const
{
	if (const FCageRunAssignment* Assignment = CageAssignments.Find(CageID))
	{
		OutAssignment = *Assignment;
		return true;
	}
	return false;
}

bool ABackroomsGameManager::IsCageUnlocked(ECageID CageID) const
{
	const FCageRunAssignment* Assignment = CageAssignments.Find(CageID);
	return Assignment && Assignment->bIsUnlocked;
}

bool ABackroomsGameManager::GetHintForCage(ECageID CageID, FHintData& OutHint) const
{
	for (const FHintData& Hint : GeneratedHints)
	{
		if (Hint.TargetCageID == CageID)
		{
			OutHint = Hint;
			return true;
		}
	}
	return false;
}

bool ABackroomsGameManager::GetHintForSpawnPointIndex(int32 SpawnPointIndex, FHintData& OutHint) const
{
	for (const FHintData& Hint : GeneratedHints)
	{
		if (Hint.AssignedSpawnPointIndex == SpawnPointIndex)
		{
			OutHint = Hint;
			return true;
		}
	}
	return false;
}
