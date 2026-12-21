#include "HorrorEventDirector.h"
#include "BackroomsEnemy.h"
#include "BackroomsGameManager.h"
#include "BackroomsInteractionHUDWidget.h"
#include "BackroomsPlayerCharacter.h"
#include "KeypadWidget.h"
#include "MyProject2.h"
#include "PhantomSilhouette.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"

AHorrorEventDirector::AHorrorEventDirector()
{
	PrimaryActorTick.bCanEverTick = false;

	TierIntervalMultipliers = { 1.0f, 0.92f, 0.82f, 0.72f, 0.60f };
	PhantomSilhouetteClass = APhantomSilhouette::StaticClass();
	EnsureDefaultWeights();
}

void AHorrorEventDirector::BeginPlay()
{
	Super::BeginPlay();
	EnsureDefaultWeights();

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->RegisterActiveEventDirector(this);
		CurrentThreatTier = Manager->GetCurrentThreatTier();
		Manager->OnThreatTierChanged.RemoveAll(this);
		Manager->OnThreatTierChanged.AddDynamic(this, &AHorrorEventDirector::HandleThreatTierChanged);
	}

	if (bAutoStartOnBeginPlay)
	{
		const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
		if (Manager && Manager->IsGameplayStarted())
		{
			StartDirector();
		}
	}
}

void AHorrorEventDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopDirector();
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->OnThreatTierChanged.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AHorrorEventDirector::EnsureDefaultWeights()
{
	if (EventWeights.Num() > 0)
	{
		return;
	}

	auto Add = [this](EHorrorEventType Type, float Weight, float Cooldown, bool bDebuff)
	{
		FHorrorEventWeight W;
		W.EventType = Type;
		W.Weight = Weight;
		W.CooldownSeconds = Cooldown;
		W.bIsDebuff = bDebuff;
		EventWeights.Add(W);
	};

	Add(EHorrorEventType::GlobalLightFlicker,       1.35f, 25.0f, false);
	Add(EHorrorEventType::LocalizedZoneBlackout,    1.00f, 35.0f, false);
	Add(EHorrorEventType::PlayerSlowness,           0.85f, 45.0f, true);
	Add(EHorrorEventType::StaminaFreeze,            0.90f, 42.0f, true);
	Add(EHorrorEventType::SpatialAudioDecoy,        1.50f, 20.0f, false);
	Add(EHorrorEventType::PhantomSilhouette,        0.95f, 40.0f, false);
	Add(EHorrorEventType::KeypadStaticInterference, 0.85f, 35.0f, false);
}

void AHorrorEventDirector::StartDirector()
{
	bDirectorActive = true;
	ScheduleNextEvent();
}

void AHorrorEventDirector::StopDirector()
{
	bDirectorActive = false;
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(NextEventTimerHandle);
		TM.ClearTimer(FlickerTickTimerHandle);
		TM.ClearTimer(BlackoutEndTimerHandle);
		TM.ClearTimer(BlackoutRestorePulseTimerHandle);
		TM.ClearTimer(HeavyAirEndTimerHandle);
		TM.ClearTimer(KeypadPollTimerHandle);
		TM.ClearTimer(ActiveEventBannerTimerHandle);
	}
	ActiveEventType = EHorrorEventType::None;
	EndGlobalLightFlicker();
	EndLocalizedZoneBlackout();
}

void AHorrorEventDirector::HandleThreatTierChanged(int32 NewTier, int32 /*PreviousTier*/)
{
	CurrentThreatTier = NewTier;
}

void AHorrorEventDirector::ScheduleNextEvent()
{
	if (!bDirectorActive || !GetWorld())
	{
		return;
	}

	float TierMult = 1.0f;
	if (TierIntervalMultipliers.Num() > 0)
	{
		const int32 MultIdx = FMath::Clamp(CurrentThreatTier, 0, TierIntervalMultipliers.Num() - 1);
		TierMult = TierIntervalMultipliers[MultIdx];
	}
	const float Delay = FMath::FRandRange(MinEventInterval, FMath::Max(MinEventInterval, MaxEventInterval)) * TierMult;

	GetWorld()->GetTimerManager().SetTimer(
		NextEventTimerHandle, this, &AHorrorEventDirector::TriggerRandomEvent, FMath::Max(4.0f, Delay), false);
}

void AHorrorEventDirector::TriggerRandomEvent()
{
	if (const ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		if (Player->IsInStartMenu() || Player->HasEscaped() || Player->IsDyingOrRespawning() || Player->IsDefeated())
		{
			UE_LOG(LogBackrooms, Log, TEXT("HorrorEventDirector deferred random event while player is unavailable."));
			if (GetWorld())
			{
				GetWorld()->GetTimerManager().SetTimer(
					NextEventTimerHandle, this, &AHorrorEventDirector::TriggerRandomEvent, 2.5f, false);
			}
			return;
		}
	}

	const EHorrorEventType Chosen = ChooseWeightedEvent();
	if (Chosen != EHorrorEventType::None)
	{
		TriggerEventByType(Chosen);
	}
	ScheduleNextEvent();
}

EHorrorEventType AHorrorEventDirector::ChooseWeightedEvent()
{
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;

	TArray<FHorrorEventWeight> Candidates;
	float TotalWeight = 0.0f;

	for (const FHorrorEventWeight& Entry : EventWeights)
	{
		if (Entry.EventType == EHorrorEventType::None || Entry.Weight <= 0.0f)
		{
			continue;
		}
		if (Entry.EventType == LastTriggeredEvent && EventWeights.Num() > 1)
		{
			continue;
		}
		const double* ReadyTime = EventNextReadyTime.Find(Entry.EventType);
		if (ReadyTime && Now < *ReadyTime)
		{
			continue;
		}
		Candidates.Add(Entry);
		TotalWeight += Entry.Weight;
	}

	if (Candidates.Num() == 0 || TotalWeight <= 0.0f)
	{
		return FMath::RandBool() ? EHorrorEventType::SpatialAudioDecoy : EHorrorEventType::GlobalLightFlicker;
	}

	float Roll = FMath::FRandRange(0.0f, TotalWeight);
	for (const FHorrorEventWeight& C : Candidates)
	{
		Roll -= C.Weight;
		if (Roll <= 0.0f)
		{
			return C.EventType;
		}
	}
	return Candidates.Last().EventType;
}

bool AHorrorEventDirector::IsMonsterTooCloseForDebuff(float& OutDistance) const
{
	OutDistance = BIG_NUMBER;
	const ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Player)
	{
		return true;
	}

	AActor* Enemy = nullptr;
	if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Enemy = Manager->GetActiveEnemy();
	}

	if (!IsValid(Enemy) && GetWorld())
	{
		for (TActorIterator<ABackroomsEnemy> It(GetWorld()); It; ++It)
		{
			if (IsValid(*It))
			{
				Enemy = *It;
				break;
			}
		}
	}

	if (!IsValid(Enemy))
	{
		return false;
	}

	OutDistance = FVector::Dist(Player->GetActorLocation(), Enemy->GetActorLocation());
	return OutDistance < MinSafeDebuffDistance;
}

void AHorrorEventDirector::RerollToAtmosphericEvent()
{
	const EHorrorEventType Fallback = FMath::RandBool()
		? EHorrorEventType::SpatialAudioDecoy
		: EHorrorEventType::GlobalLightFlicker;
	UE_LOG(LogBackrooms, Log, TEXT("Fairness Guardrail rerolled debuff -> %d"), static_cast<int32>(Fallback));
	TriggerEventByType(Fallback);
}

bool AHorrorEventDirector::TriggerEventByType(EHorrorEventType EventType)
{
	if (const ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		if (Player->IsInStartMenu() || Player->HasEscaped() || Player->IsDyingOrRespawning() || Player->IsDefeated())
		{
			UE_LOG(LogBackrooms, Log, TEXT("HorrorEventDirector skipped event %d while player is unavailable."), static_cast<int32>(EventType));
			return false;
		}
	}

	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;

	// Fairness Guardrail: prevent movement-impairing debuffs when monster is within MinSafeDebuffDistance.
	if (EventType == EHorrorEventType::PlayerSlowness || EventType == EHorrorEventType::StaminaFreeze)
	{
		float Dist = 0.0f;
		if (IsMonsterTooCloseForDebuff(Dist))
		{
			UE_LOG(LogBackrooms, Log, TEXT("Fairness Guardrail blocked debuff %d (MonsterDist=%.0f < %.0f cm)"),
				static_cast<int32>(EventType), Dist, MinSafeDebuffDistance);
			RerollToAtmosphericEvent();
			return false;
		}
	}

	LastTriggeredEvent = EventType;
	for (const FHorrorEventWeight& Entry : EventWeights)
	{
		if (Entry.EventType == EventType)
		{
			EventNextReadyTime.Add(EventType, Now + Entry.CooldownSeconds);
			break;
		}
	}

	UE_LOG(LogBackrooms, Log, TEXT("HorrorEventDirector firing event %d (Tier=%d)"), static_cast<int32>(EventType), CurrentThreatTier);

	switch (EventType)
	{
	case EHorrorEventType::GlobalLightFlicker:
		ExecuteGlobalLightFlicker();
		StartActiveEventBanner(EventType, FMath::Max(3.0f, FlickerTimeRemaining));
		break;
	case EHorrorEventType::LocalizedZoneBlackout:
		ExecuteLocalizedZoneBlackout();
		StartActiveEventBanner(EventType, 9.5f);
		break;
	case EHorrorEventType::PlayerSlowness:
		ExecutePlayerSlowness();
		StartActiveEventBanner(EventType, 6.0f);
		break;
	case EHorrorEventType::StaminaFreeze:
		ExecuteStaminaFreeze();
		StartActiveEventBanner(EventType, 7.5f);
		break;
	case EHorrorEventType::SpatialAudioDecoy:
		ExecuteSpatialAudioDecoy();
		StartActiveEventBanner(EventType, 3.5f);
		break;
	case EHorrorEventType::PhantomSilhouette:
		if (!ExecutePhantomSilhouette())
		{
			ExecuteSpatialAudioDecoy();
			StartActiveEventBanner(EHorrorEventType::SpatialAudioDecoy, 3.5f);
		}
		else
		{
			StartActiveEventBanner(EventType, 4.0f);
		}
		break;
	case EHorrorEventType::KeypadStaticInterference:
		ExecuteKeypadStaticInterference();
		StartActiveEventBanner(EventType, 3.0f);
		break;
	default:
		return false;
	}

	OnHorrorEventTriggered.Broadcast(EventType);
	return true;
}

float AHorrorEventDirector::GetTimeUntilNextEvent() const
{
	const UWorld* World = GetWorld();
	if (!World || !bDirectorActive)
	{
		return -1.0f;
	}
	const float Remaining = World->GetTimerManager().GetTimerRemaining(NextEventTimerHandle);
	return Remaining >= 0.0f ? Remaining : -1.0f;
}

bool AHorrorEventDirector::IsEventCurrentlyActive() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FTimerManager& TM = World->GetTimerManager();
	return TM.IsTimerActive(FlickerTickTimerHandle)
		|| TM.IsTimerActive(BlackoutEndTimerHandle)
		|| TM.IsTimerActive(BlackoutRestorePulseTimerHandle)
		|| TM.IsTimerActive(HeavyAirEndTimerHandle)
		|| TM.IsTimerActive(KeypadPollTimerHandle)
		|| TM.IsTimerActive(ActiveEventBannerTimerHandle);
}

FText AHorrorEventDirector::GetActiveEventDisplayName() const
{
	if (!IsEventCurrentlyActive())
	{
		return FText::GetEmpty();
	}
	return FText::FromString(TEXT("ANOMALY ACTIVE"));
}

void AHorrorEventDirector::StartActiveEventBanner(EHorrorEventType EventType, float DurationSeconds)
{
	ActiveEventType = EventType;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ActiveEventBannerTimerHandle);
		World->GetTimerManager().SetTimer(
			ActiveEventBannerTimerHandle, this, &AHorrorEventDirector::ClearActiveEventBanner, FMath::Max(1.0f, DurationSeconds), false);
	}
}

void AHorrorEventDirector::ClearActiveEventBanner()
{
	ActiveEventType = EHorrorEventType::None;
}

// --- 1. Global Light Flickering ---

void AHorrorEventDirector::ExecuteGlobalLightFlicker()
{
	ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	UWorld* World = GetWorld();
	if (!Manager || !World)
	{
		return;
	}

	EndGlobalLightFlicker();
	Manager->RegisterHallwayLights();
	const int32 Total = Manager->GetRegisteredLightCount();
	if (Total == 0)
	{
		return;
	}

	TArray<int32> Eligible;
	for (int32 i = 0; i < Total; ++i)
	{
		if (!Manager->IsLightPermanentlyDead(i))
		{
			Eligible.Add(i);
		}
	}
	if (Eligible.Num() == 0)
	{
		return;
	}

	for (int32 i = 0; i < Eligible.Num() - 1; ++i)
	{
		Eligible.Swap(i, FMath::RandRange(i, Eligible.Num() - 1));
	}

	const int32 Count = FMath::Clamp(FMath::RoundToInt(Eligible.Num() * GlobalFlickerLightFraction), 1, Eligible.Num());
	FlickerLightIndices.Reserve(Count);
	for (int32 i = 0; i < Count; ++i)
	{
		FlickerLightIndices.Add(Eligible[i]);
	}

	FlickerTimeRemaining = FMath::FRandRange(3.0f, 6.0f);
	if (LightFlickerBuzzSound)
	{
		UGameplayStatics::PlaySound2D(this, LightFlickerBuzzSound, 0.45f);
	}

	World->GetTimerManager().SetTimer(
		FlickerTickTimerHandle, this, &AHorrorEventDirector::StepGlobalLightFlicker, 0.12f, true);
}

void AHorrorEventDirector::StepGlobalLightFlicker()
{
	FlickerTimeRemaining -= 0.12f;
	if (FlickerTimeRemaining <= 0.0f)
	{
		EndGlobalLightFlicker();
		return;
	}

	ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	if (!Manager)
	{
		EndGlobalLightFlicker();
		return;
	}

	for (const int32 Idx : FlickerLightIndices)
	{
		const bool bDip = FMath::FRand() < 0.45f;
		const float MinVal = bDip ? 0.0f : FMath::FRandRange(0.4f, 1.0f);
		const float MaxVal = bDip ? 0.15f : FMath::FRandRange(1.0f, 3.0f);
		Manager->SetTemporaryLightOverride(Idx, MinVal, MaxVal, 12.0f);
	}
}

void AHorrorEventDirector::EndGlobalLightFlicker()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FlickerTickTimerHandle);
	}
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		for (const int32 Idx : FlickerLightIndices)
		{
			Manager->RestoreLightToTierState(Idx);
		}
	}
	FlickerLightIndices.Empty();
}

// --- 2. Localized Zone Blackout ---

void AHorrorEventDirector::ExecuteLocalizedZoneBlackout()
{
	ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	const ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	UWorld* World = GetWorld();
	if (!Manager || !Player || !World)
	{
		return;
	}

	EndLocalizedZoneBlackout();
	Manager->RegisterHallwayLights();
	const int32 Total = Manager->GetRegisteredLightCount();
	const float Radius = FMath::FRandRange(BlackoutRadiusMin, FMath::Max(BlackoutRadiusMin, BlackoutRadiusMax));
	const FVector PlayerLoc = Player->GetActorLocation();

	for (int32 i = 0; i < Total; ++i)
	{
		if (Manager->IsLightPermanentlyDead(i))
		{
			continue;
		}
		FVector LightLoc;
		if (Manager->GetLightWorldLocation(i, LightLoc) && FVector::Dist2D(LightLoc, PlayerLoc) <= Radius)
		{
			BlackoutLightIndices.Add(i);
			Manager->SetTemporaryLightOverride(i, 0.0f, 0.0f, 0.0f);
		}
	}

	if (BlackoutLightIndices.Num() == 0)
	{
		return;
	}

	if (BlackoutSound)
	{
		UGameplayStatics::PlaySound2D(this, BlackoutSound, 0.60f);
	}

	const float BlackoutDuration = FMath::FRandRange(8.0f, 12.0f);
	World->GetTimerManager().SetTimer(
		BlackoutEndTimerHandle, this, &AHorrorEventDirector::FlickerBackZoneBlackout, BlackoutDuration, false);
}

void AHorrorEventDirector::FlickerBackZoneBlackout()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		EndLocalizedZoneBlackout();
		return;
	}

	BlackoutPulseTicksRemaining = 6;
	bBlackoutPulseHigh = false;

	World->GetTimerManager().SetTimer(
		BlackoutRestorePulseTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
			if (!Manager || --BlackoutPulseTicksRemaining <= 0)
			{
				EndLocalizedZoneBlackout();
				return;
			}
			bBlackoutPulseHigh = !bBlackoutPulseHigh;
			for (const int32 Idx : BlackoutLightIndices)
			{
				Manager->SetTemporaryLightOverride(Idx, bBlackoutPulseHigh ? 0.8f : 0.0f, bBlackoutPulseHigh ? 2.2f : 0.0f, 6.0f);
			}
		}),
		0.10f,
		true);
}

void AHorrorEventDirector::EndLocalizedZoneBlackout()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BlackoutEndTimerHandle);
		World->GetTimerManager().ClearTimer(BlackoutRestorePulseTimerHandle);
	}
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		for (const int32 Idx : BlackoutLightIndices)
		{
			Manager->RestoreLightToTierState(Idx);
		}
	}
	BlackoutLightIndices.Empty();
}

// --- 3. Temporary Player Slowness ---

void AHorrorEventDirector::ExecutePlayerSlowness()
{
	ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player)
	{
		return;
	}

	const float Mult = FMath::FRandRange(SlownessMultiplierMin, FMath::Max(SlownessMultiplierMin, SlownessMultiplierMax));
	const float Duration = FMath::FRandRange(5.0f, 8.0f);
	Player->ApplyTemporarySlowness(Mult, Duration);

	if (UBackroomsInteractionHUDWidget* HUD = Player->GetHUDWidget())
	{
		HUD->ShowToastMessage(FText::FromString(TEXT("The air feels thick and heavy...")), 3.0f);
	}
	if (SlownessSound)
	{
		UGameplayStatics::PlaySound2D(this, SlownessSound, 0.50f);
	}
}

// --- 4. Stamina Freeze / "Heavy Air" ---

void AHorrorEventDirector::ExecuteStaminaFreeze()
{
	ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	UWorld* World = GetWorld();
	if (!Player || !World)
	{
		return;
	}

	const float Duration = FMath::FRandRange(6.0f, 10.0f);
	Player->ApplyStaminaFreeze(Duration);
	Player->SetCameraVignetteTarget(HeavyAirVignetteIntensity, 2.5f);

	if (UBackroomsInteractionHUDWidget* HUD = Player->GetHUDWidget())
	{
		HUD->ShowToastMessage(FText::FromString(TEXT("Heavy Air - Stamina frozen!")), 3.0f);
	}
	if (HeavyBreathingSound)
	{
		UGameplayStatics::PlaySound2D(this, HeavyBreathingSound, 0.60f);
	}

	World->GetTimerManager().ClearTimer(HeavyAirEndTimerHandle);
	World->GetTimerManager().SetTimer(
		HeavyAirEndTimerHandle, this, &AHorrorEventDirector::EndHeavyAirVignette, Duration, false);
}

void AHorrorEventDirector::EndHeavyAirVignette()
{
	if (ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		Player->SetCameraVignetteTarget(0.0f, 2.0f);
	}
}

// --- 5. Spatial Audio Decoys ---

void AHorrorEventDirector::ExecuteSpatialAudioDecoy()
{
	if (AudioDecoySounds.Num() == 0)
	{
		return;
	}

	const ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	UWorld* World = GetWorld();
	if (!Player || !World)
	{
		return;
	}

	USoundBase* ChosenSound = AudioDecoySounds[FMath::RandRange(0, AudioDecoySounds.Num() - 1)];
	if (!ChosenSound)
	{
		return;
	}

	const FVector PlayerLoc = Player->GetActorLocation();
	const float Angle = FMath::FRandRange(0.0f, TWO_PI);
	const float Radius = FMath::FRandRange(DecoyMinDistance, FMath::Max(DecoyMinDistance, DecoyMaxDistance));
	FVector SpawnLoc = PlayerLoc + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);

	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		FNavLocation NavLoc;
		if (NavSys->ProjectPointToNavigation(SpawnLoc, NavLoc, FVector(250.0f, 250.0f, 250.0f)))
		{
			SpawnLoc = NavLoc.Location + FVector(0.0f, 0.0f, 40.0f);
		}
	}

	UGameplayStatics::PlaySoundAtLocation(this, ChosenSound, SpawnLoc, 0.85f, FMath::FRandRange(0.90f, 1.08f), 0.0f, DecoyAttenuation);
}

// --- 6. Phantom Silhouette ---

bool AHorrorEventDirector::ExecutePhantomSilhouette()
{
	const ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	UWorld* World = GetWorld();
	if (!Player || !World || !PhantomSilhouetteClass)
	{
		return false;
	}

	FVector CamLoc = Player->GetActorLocation();
	FVector Forward = Player->GetActorForwardVector();
	if (const UCameraComponent* Cam = Player->FindComponentByClass<UCameraComponent>())
	{
		CamLoc = Cam->GetComponentLocation();
		Forward = Cam->GetForwardVector();
	}
	Forward.Z = 0.0f;
	Forward = Forward.GetSafeNormal();
	if (Forward.IsNearlyZero())
	{
		Forward = FVector::ForwardVector;
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSys)
	{
		return false;
	}

	for (int32 Attempt = 0; Attempt < 16; ++Attempt)
	{
		const float Dist = FMath::FRandRange(PhantomSpawnMinDistance, FMath::Max(PhantomSpawnMinDistance, PhantomSpawnMaxDistance));
		const float YawOffset = FMath::FRandRange(-32.0f, 32.0f);
		const FVector Dir = Forward.RotateAngleAxis(YawOffset, FVector::UpVector);
		const FVector Candidate = Player->GetActorLocation() + Dir * Dist;

		FNavLocation NavLoc;
		if (!NavSys->ProjectPointToNavigation(Candidate, NavLoc, FVector(160.0f, 160.0f, 220.0f)))
		{
			continue;
		}

		const FVector SpawnPos = NavLoc.Location + FVector(0.0f, 0.0f, 90.0f);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PhantomSpawnLOS), false, Player);
		if (World->LineTraceSingleByChannel(Hit, CamLoc, SpawnPos, ECC_Visibility, Params))
		{
			continue;
		}

		const FRotator FacingPlayer = (Player->GetActorLocation() - SpawnPos).GetSafeNormal2D().Rotation();
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (World->SpawnActor<APhantomSilhouette>(PhantomSilhouetteClass, SpawnPos, FacingPlayer, SpawnParams))
		{
			return true;
		}
	}

	return false;
}

// --- 7. Keypad Static Interference ---

void AHorrorEventDirector::ExecuteKeypadStaticInterference()
{
	if (UKeypadWidget* Keypad = UKeypadWidget::GetActiveKeypad(this))
	{
		if (KeypadStaticSound && !Keypad->StaticGlitchSound)
		{
			Keypad->StaticGlitchSound = KeypadStaticSound;
		}
		Keypad->TriggerStaticInterference(KeypadStaticDuration);
		return;
	}

	// Arm a short pending trigger window so opening a keypad soon after triggers the static burst.
	KeypadPendingTimeRemaining = KeypadPendingWindowSeconds;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			KeypadPollTimerHandle, this, &AHorrorEventDirector::PollPendingKeypadStatic, 0.25f, true);
	}
}

void AHorrorEventDirector::PollPendingKeypadStatic()
{
	KeypadPendingTimeRemaining -= 0.25f;
	if (UKeypadWidget* Keypad = UKeypadWidget::GetActiveKeypad(this))
	{
		if (KeypadStaticSound && !Keypad->StaticGlitchSound)
		{
			Keypad->StaticGlitchSound = KeypadStaticSound;
		}
		Keypad->TriggerStaticInterference(KeypadStaticDuration);
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(KeypadPollTimerHandle);
		}
		KeypadPendingTimeRemaining = 0.0f;
		return;
	}

	if (KeypadPendingTimeRemaining <= 0.0f && GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(KeypadPollTimerHandle);
		KeypadPendingTimeRemaining = 0.0f;
	}
}
