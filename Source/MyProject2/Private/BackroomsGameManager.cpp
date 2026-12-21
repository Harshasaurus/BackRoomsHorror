#include "BackroomsGameManager.h"
#include "MyProject2.h"
#include "PhotoFrameHub.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"
#include "TimerManager.h"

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

	if (bAutoRegisterHallwayLights)
	{
		RegisterHallwayLights();
	}

	if (bAutoInitializeOnBeginPlay)
	{
		InitializeRun(false);
	}

	if (UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		// In packaged builds, UNavigationSystemV1::OnWorldInitDone skips full RebuildAll() for Dynamic navmeshes.
		// Trigger one full build on next tick after all level actors/bounds/enemy components finish BeginPlay.
		World->GetTimerManager().SetTimerForNextTick([WeakThis = TWeakObjectPtr<ABackroomsGameManager>(this)]()
		{
			if (!WeakThis.IsValid())
			{
				return;
			}
			UWorld* W = WeakThis->GetWorld();
			if (!W)
			{
				return;
			}
			if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W))
			{
				const double StartTime = FPlatformTime::Seconds();
				NavSys->ReleaseInitialBuildingLock();
				NavSys->Build();
				const double ElapsedMs = (FPlatformTime::Seconds() - StartTime) * 1000.0;
				UE_LOG(LogBackrooms, Log, TEXT("Full runtime NavMesh build finished in %.1f ms (IsBuilding=%d)"),
					ElapsedMs, NavSys->IsNavigationBeingBuilt(W) ? 1 : 0);
			}
		});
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

AActor* ABackroomsGameManager::GetRegisteredHintSpawnPoint(int32 Index) const
{
	if (RegisteredHintSpawnPoints.IsValidIndex(Index) && RegisteredHintSpawnPoints[Index].IsValid())
	{
		return RegisteredHintSpawnPoints[Index].Get();
	}
	return nullptr;
}

void ABackroomsGameManager::RegisterActiveEnemy(AActor* EnemyActor)
{
	if (IsValid(EnemyActor))
	{
		RegisteredEnemy = EnemyActor;
	}
}

AActor* ABackroomsGameManager::GetActiveEnemy() const
{
	return RegisteredEnemy.IsValid() ? RegisteredEnemy.Get() : nullptr;
}

void ABackroomsGameManager::RegisterActiveEventDirector(AActor* DirectorActor)
{
	if (IsValid(DirectorActor))
	{
		RegisteredEventDirector = DirectorActor;
	}
}

AActor* ABackroomsGameManager::GetActiveEventDirector() const
{
	return RegisteredEventDirector.IsValid() ? RegisteredEventDirector.Get() : nullptr;
}

void ABackroomsGameManager::RegisterHallwayLights()
{
	if (bHallwayLightsRegistered)
	{
		return;
	}

	SharedCeilingLights.Empty();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		UStaticMeshComponent* SMC = It->GetStaticMeshComponent();
		if (!SMC)
		{
			continue;
		}
		const int32 NumMats = SMC->GetNumMaterials();
		for (int32 i = 0; i < NumMats; ++i)
		{
			UMaterialInterface* Mat = SMC->GetMaterial(i);
			if (!Mat || !Mat->GetName().Contains(HallwayLightMaterialKeyword))
			{
				continue;
			}

			FSharedCeilingLightEntry Entry;
			Entry.MeshComp = SMC;
			Entry.MaterialIndex = i;
			Entry.OriginalMat = Mat;
			Entry.DynamicMat = SMC->CreateAndSetMaterialInstanceDynamic(i);
			Entry.State = ECeilingLightState::Alive;
			if (Entry.DynamicMat)
			{
				Entry.DynamicMat->GetScalarParameterValue(TEXT("Flicker Speed"), Entry.OrigFlickerSpeed);
				Entry.DynamicMat->GetScalarParameterValue(TEXT("Flicker Min"), Entry.OrigFlickerMin);
				Entry.DynamicMat->GetScalarParameterValue(TEXT("Flicker Max"), Entry.OrigFlickerMax);
			}
			Entry.TierFlickerSpeed = Entry.OrigFlickerSpeed;
			Entry.TierFlickerMin = Entry.OrigFlickerMin;
			Entry.TierFlickerMax = Entry.OrigFlickerMax;
			SharedCeilingLights.Add(Entry);
		}
	}

	bHallwayLightsRegistered = true;
	UE_LOG(LogBackrooms, Log, TEXT("ABackroomsGameManager registered %d shared ceiling lights (keyword='%s')"),
		SharedCeilingLights.Num(), *HallwayLightMaterialKeyword);
}

ECeilingLightState ABackroomsGameManager::GetLightState(int32 Index) const
{
	return SharedCeilingLights.IsValidIndex(Index) ? SharedCeilingLights[Index].State : ECeilingLightState::PermanentlyDead_Tier3;
}

bool ABackroomsGameManager::IsLightPermanentlyDead(int32 Index) const
{
	return !SharedCeilingLights.IsValidIndex(Index) || SharedCeilingLights[Index].State == ECeilingLightState::PermanentlyDead_Tier3;
}

bool ABackroomsGameManager::GetLightWorldLocation(int32 Index, FVector& OutLocation) const
{
	if (!SharedCeilingLights.IsValidIndex(Index) || !SharedCeilingLights[Index].MeshComp.IsValid())
	{
		return false;
	}
	OutLocation = SharedCeilingLights[Index].MeshComp->GetComponentLocation();
	return true;
}

void ABackroomsGameManager::KillLightsRandomFraction_Tier3(float FractionToKill)
{
	if (!bHallwayLightsRegistered)
	{
		RegisterHallwayLights();
	}
	if (bTier3DegradationApplied || SharedCeilingLights.Num() == 0 || FractionToKill <= 0.0f)
	{
		return;
	}
	bTier3DegradationApplied = true;

	TArray<int32> AliveIndices;
	for (int32 i = 0; i < SharedCeilingLights.Num(); ++i)
	{
		if (SharedCeilingLights[i].State == ECeilingLightState::Alive)
		{
			AliveIndices.Add(i);
		}
	}

	if (AliveIndices.Num() == 0)
	{
		return;
	}

	const int32 KillCount = FMath::Clamp(FMath::RoundToInt(SharedCeilingLights.Num() * FractionToKill), 1, AliveIndices.Num());
	for (int32 i = 0; i < AliveIndices.Num() - 1; ++i)
	{
		const int32 SwapIdx = FMath::RandRange(i, AliveIndices.Num() - 1);
		AliveIndices.Swap(i, SwapIdx);
	}

	for (int32 k = 0; k < FMath::Min(KillCount, AliveIndices.Num()); ++k)
	{
		FSharedCeilingLightEntry& L = SharedCeilingLights[AliveIndices[k]];
		L.State = ECeilingLightState::PermanentlyDead_Tier3;
		L.TierFlickerSpeed = 0.0f;
		L.TierFlickerMin = 0.0f;
		L.TierFlickerMax = 0.0f;
		if (L.DynamicMat)
		{
			L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Speed"), 0.0f);
			L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Min"), 0.0f);
			L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Max"), 0.0f);
		}
	}

	UE_LOG(LogBackrooms, Log, TEXT("Tier 3 Degradation: permanently killed %d/%d shared ceiling lights"),
		KillCount, SharedCeilingLights.Num());
}

int32 ABackroomsGameManager::ActivateRedEmergencyLights_Tier4(UMaterialInterface* RedMaterial, int32 Stride)
{
	if (!bHallwayLightsRegistered)
	{
		RegisterHallwayLights();
	}
	if (bTier4EmergencyApplied)
	{
		return 0;
	}
	bTier4EmergencyApplied = true;

	const int32 SafeStride = FMath::Max(1, Stride);
	int32 Count = 0;
	for (int32 i = 0; i < SharedCeilingLights.Num(); ++i)
	{
		FSharedCeilingLightEntry& L = SharedCeilingLights[i];
		if (L.State != ECeilingLightState::Alive || !L.MeshComp.IsValid())
		{
			continue;
		}
		if ((i % SafeStride) == 0)
		{
			L.State = ECeilingLightState::RedEmergency_Tier4;
			L.TierFlickerSpeed = 3.5f;
			L.TierFlickerMin = 0.5f;
			L.TierFlickerMax = 6.0f;
			if (RedMaterial)
			{
				L.DynamicMat = UMaterialInstanceDynamic::Create(RedMaterial, this);
				L.MeshComp->SetMaterial(L.MaterialIndex, L.DynamicMat);
			}
			if (L.DynamicMat)
			{
				L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Speed"), L.TierFlickerSpeed);
				L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Min"), L.TierFlickerMin);
				L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Max"), L.TierFlickerMax);
			}
			++Count;
		}
	}

	UE_LOG(LogBackrooms, Log, TEXT("Tier 4 Red Emergency Lighting activated on %d alive ceiling panels"), Count);
	return Count;
}

void ABackroomsGameManager::SetRedEmergencyPulse_Tier4(float FlickerMin, float FlickerMax, float FlickerSpeed)
{
	for (FSharedCeilingLightEntry& L : SharedCeilingLights)
	{
		if (L.State != ECeilingLightState::RedEmergency_Tier4)
		{
			continue;
		}
		L.TierFlickerMin = FlickerMin;
		L.TierFlickerMax = FlickerMax;
		L.TierFlickerSpeed = FlickerSpeed;
		if (L.DynamicMat)
		{
			L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Min"), FlickerMin);
			L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Max"), FlickerMax);
			L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Speed"), FlickerSpeed);
		}
	}
}

void ABackroomsGameManager::SetTemporaryLightOverride(int32 Index, float FlickerMin, float FlickerMax, float FlickerSpeed)
{
	if (!SharedCeilingLights.IsValidIndex(Index))
	{
		return;
	}
	FSharedCeilingLightEntry& L = SharedCeilingLights[Index];
	// Never turn permanently dead Tier 3 lights back on.
	if (L.State == ECeilingLightState::PermanentlyDead_Tier3 || !L.DynamicMat)
	{
		return;
	}
	L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Min"), FlickerMin);
	L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Max"), FlickerMax);
	L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Speed"), FlickerSpeed);
}

void ABackroomsGameManager::RestoreLightToTierState(int32 Index)
{
	if (!SharedCeilingLights.IsValidIndex(Index))
	{
		return;
	}
	FSharedCeilingLightEntry& L = SharedCeilingLights[Index];
	// Strictly respect Tier 3 dead panels and restore Tier 4 panels to red emergency pulse values.
	if (L.State == ECeilingLightState::PermanentlyDead_Tier3 || !L.DynamicMat)
	{
		return;
	}
	L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Min"), L.TierFlickerMin);
	L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Max"), L.TierFlickerMax);
	L.DynamicMat->SetScalarParameterValue(TEXT("Flicker Speed"), L.TierFlickerSpeed);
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

uint8 ABackroomsGameManager::GetFilledQuadrantMask() const
{
	if (const APhotoFrameHub* Hub = Cast<APhotoFrameHub>(RegisteredHub.Get()))
	{
		return Hub->GetFilledQuadrantMask();
	}

	uint8 Mask = 0;
	for (const EPhotoPieceID ID : PlacedPieces)
	{
		const int32 Idx = static_cast<int32>(ID) - 1;
		if (Idx >= 0 && Idx < 4)
		{
			Mask |= static_cast<uint8>(1u << Idx);
		}
	}
	return Mask;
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

void ABackroomsGameManager::StartGameplayRun()
{
	bGameplayStarted = true;
	if (!bRunTimerActive)
	{
		bRunTimerActive = true;
		FrozenRunElapsedSeconds = 0.0f;
		RunStartWorldTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	}
}

void ABackroomsGameManager::FreezeRunTimer()
{
	if (bRunTimerActive && GetWorld())
	{
		FrozenRunElapsedSeconds = FMath::Max(0.0f, static_cast<float>(GetWorld()->GetTimeSeconds() - RunStartWorldTime));
		bRunTimerActive = false;
	}
}

float ABackroomsGameManager::GetRunElapsedSeconds() const
{
	if (bRunTimerActive && GetWorld())
	{
		return FMath::Max(0.0f, static_cast<float>(GetWorld()->GetTimeSeconds() - RunStartWorldTime));
	}
	return FrozenRunElapsedSeconds;
}

void ABackroomsGameManager::NotifyPlayerEscaped()
{
	if (bMatchEscaped)
	{
		return;
	}

	FreezeRunTimer();
	bMatchEscaped = true;
	UE_LOG(LogBackrooms, Log, TEXT("Player escaped the Backrooms! (Elapsed=%.1fs)"), FrozenRunElapsedSeconds);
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
