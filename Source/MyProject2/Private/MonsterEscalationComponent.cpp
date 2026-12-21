#include "MonsterEscalationComponent.h"
#include "BackroomsGameManager.h"
#include "MyProject2.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "TimerManager.h"

UMonsterEscalationComponent::UMonsterEscalationComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	EnsureDefaultTierConfigs();
}

void UMonsterEscalationComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureDefaultTierConfigs();

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->RegisterHallwayLights();
		Manager->OnCageUnlocked.AddDynamic(this, &UMonsterEscalationComponent::HandleCageUnlocked);
		ApplyTier(Manager->GetCurrentThreatTier());
	}
	else
	{
		ApplyTier(0);
	}
}

void UMonsterEscalationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(LungeCooldownTimerHandle);
		TM.ClearTimer(SoftPingTimerHandle);
		TM.ClearTimer(EmergencyFlickerTimerHandle);
	}
	if (IsValid(AlarmAudioComp))
	{
		AlarmAudioComp->Stop();
		AlarmAudioComp->DestroyComponent();
		AlarmAudioComp = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void UMonsterEscalationComponent::EnsureDefaultTierConfigs()
{
	if (TierConfigs.Num() >= 5)
	{
		return;
	}

	TierConfigs.Empty();

	{
		FMonsterTierConfig C;
		C.Tier = 0;
		C.SpeedMultiplier = 1.00f;
		C.SightRadius = 3800.0f;
		C.LoseSightRadius = 4600.0f;
		C.PeripheralVisionAngleDegrees = 85.0f;
		C.HearingRange = 1400.0f;
		C.SuspicionGainMultiplier = 1.0f;
		C.bIncludeHubInPatrol = false;
		C.bEnableLOSLunge = true;
		C.LungeSpeedMultiplier = 1.22f;
		C.LungeDuration = 1.2f;
		C.LungeCooldown = 12.0f;
		C.HallwayLightKillFraction = 0.0f;
		C.bEnableSoftZonePing = false;
		C.bEnableRedEmergencyLighting = false;
		C.AmbientHumVolumeMultiplier = 1.0f;
		C.MonsterVocalPitchMultiplier = 1.0f;
		C.MetaSoundDistortionParam = 0.0f;
		C.EventIntervalMultiplier = 1.0f;
		TierConfigs.Add(C);
	}

	{
		FMonsterTierConfig C = TierConfigs[0];
		C.Tier = 1;
		C.SpeedMultiplier = 1.05f;
		C.SightRadius = 4200.0f;
		C.LoseSightRadius = 5000.0f;
		C.PeripheralVisionAngleDegrees = 92.0f;
		C.HearingRange = 1650.0f;
		C.LungeCooldown = 10.5f;
		C.AmbientHumVolumeMultiplier = 1.20f;
		C.MonsterVocalPitchMultiplier = 0.88f;
		C.MetaSoundDistortionParam = 0.25f;
		C.EventIntervalMultiplier = 0.92f;
		TierConfigs.Add(C);
	}

	{
		FMonsterTierConfig C = TierConfigs[1];
		C.Tier = 2;
		C.SpeedMultiplier = 1.10f;
		C.SightRadius = 4600.0f;
		C.LoseSightRadius = 5400.0f;
		C.PeripheralVisionAngleDegrees = 100.0f;
		C.HearingRange = 1900.0f;
		C.LungeCooldown = 9.2f;
		C.SuspicionGainMultiplier = 1.25f;
		C.bIncludeHubInPatrol = true;
		C.AmbientHumVolumeMultiplier = 1.38f;
		C.MonsterVocalPitchMultiplier = 0.78f;
		C.MetaSoundDistortionParam = 0.50f;
		C.EventIntervalMultiplier = 0.82f;
		TierConfigs.Add(C);
	}

	{
		FMonsterTierConfig C = TierConfigs[2];
		C.Tier = 3;
		C.SpeedMultiplier = 1.14f;
		C.SightRadius = 5000.0f;
		C.LoseSightRadius = 5800.0f;
		C.PeripheralVisionAngleDegrees = 108.0f;
		C.HearingRange = 2150.0f;
		C.SuspicionGainMultiplier = 1.50f;
		C.bEnableLOSLunge = true;
		C.LungeSpeedMultiplier = 1.22f;
		C.LungeDuration = 1.2f;
		C.LungeCooldown = 8.0f;
		C.HallwayLightKillFraction = 0.27f;
		C.AmbientHumVolumeMultiplier = 1.55f;
		C.MonsterVocalPitchMultiplier = 0.68f;
		C.MetaSoundDistortionParam = 0.78f;
		C.EventIntervalMultiplier = 0.72f;
		TierConfigs.Add(C);
	}

	{
		FMonsterTierConfig C = TierConfigs[3];
		C.Tier = 4;
		C.SpeedMultiplier = 1.18f;
		C.SightRadius = 5500.0f;
		C.LoseSightRadius = 6300.0f;
		C.PeripheralVisionAngleDegrees = 115.0f;
		C.HearingRange = 2400.0f;
		C.LungeCooldown = 7.0f;
		C.SuspicionGainMultiplier = 1.75f;
		C.bEnableSoftZonePing = true;
		C.SoftPingIntervalMin = 15.0f;
		C.SoftPingIntervalMax = 20.0f;
		C.SoftPingMinRadius = 600.0f;
		C.SoftPingMaxRadius = 900.0f;
		C.bEnableRedEmergencyLighting = true;
		C.AmbientHumVolumeMultiplier = 1.75f;
		C.MonsterVocalPitchMultiplier = 0.58f;
		C.MetaSoundDistortionParam = 1.0f;
		C.EventIntervalMultiplier = 0.60f;
		TierConfigs.Add(C);
	}
}

void UMonsterEscalationComponent::HandleCageUnlocked(ECageID /*CageID*/, int32 UnlockedCageCount)
{
	ApplyTier(FMath::Clamp(UnlockedCageCount, 0, 4));
}

void UMonsterEscalationComponent::ApplyTier(int32 NewTier)
{
	EnsureDefaultTierConfigs();
	CurrentTier = FMath::Clamp(NewTier, 0, TierConfigs.Num() - 1);
	const FMonsterTierConfig& Cfg = GetCurrentTierConfig();

	UE_LOG(LogBackrooms, Log, TEXT("Monster Escalation -> Tier %d (Speed=%.2fx, Sight=%.0f, Hearing=%.0f, HubPatrol=%d, Lunge=%d, SoftPing=%d)"),
		CurrentTier, Cfg.SpeedMultiplier, Cfg.SightRadius, Cfg.HearingRange,
		Cfg.bIncludeHubInPatrol ? 1 : 0, Cfg.bEnableLOSLunge ? 1 : 0, Cfg.bEnableSoftZonePing ? 1 : 0);

	OnTierEscalated.Broadcast(CurrentTier, Cfg);
	OnAmbientAtmosphereUpdated.Broadcast(Cfg.AmbientHumVolumeMultiplier, Cfg.MonsterVocalPitchMultiplier, Cfg.MetaSoundDistortionParam);

	if (!bHallwayDegraded && Cfg.HallwayLightKillFraction > 0.0f)
	{
		bHallwayDegraded = true;
		if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
		{
			Manager->KillLightsRandomFraction_Tier3(Cfg.HallwayLightKillFraction);
		}
	}

	if (Cfg.bEnableRedEmergencyLighting && !bEmergencyActive)
	{
		ActivateRedEmergencyLighting();
	}

	if (Cfg.bEnableSoftZonePing)
	{
		ScheduleNextSoftZonePing();
	}
	else if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SoftPingTimerHandle);
	}
}

const FMonsterTierConfig& UMonsterEscalationComponent::GetCurrentTierConfig() const
{
	for (const FMonsterTierConfig& Cfg : TierConfigs)
	{
		if (Cfg.Tier == CurrentTier)
		{
			return Cfg;
		}
	}
	if (TierConfigs.IsValidIndex(CurrentTier))
	{
		return TierConfigs[CurrentTier];
	}
	return TierConfigs.Num() > 0 ? TierConfigs[0] : FallbackConfig;
}

bool UMonsterEscalationComponent::ShouldIncludeHubInPatrol() const
{
	return GetCurrentTierConfig().bIncludeHubInPatrol;
}

bool UMonsterEscalationComponent::CanTriggerLOSLunge() const
{
	return GetCurrentTierConfig().bEnableLOSLunge && !bLungeOnCooldown;
}

bool UMonsterEscalationComponent::TryTriggerLOSLunge()
{
	if (!CanTriggerLOSLunge())
	{
		return false;
	}

	const FMonsterTierConfig& Cfg = GetCurrentTierConfig();
	bLungeOnCooldown = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			LungeCooldownTimerHandle, this, &UMonsterEscalationComponent::ResetLungeCooldown,
			FMath::Max(1.0f, Cfg.LungeCooldown), false);
	}

	UE_LOG(LogBackrooms, Log, TEXT("Tier %d LOS Lunge triggered! Duration=%.2fs SpeedBurst=%.2fx"),
		CurrentTier, Cfg.LungeDuration, Cfg.LungeSpeedMultiplier);

	OnLOSLungeTriggered.Broadcast(Cfg.LungeDuration);
	return true;
}

void UMonsterEscalationComponent::ResetLungeCooldown()
{
	bLungeOnCooldown = false;
}

void UMonsterEscalationComponent::ScheduleNextSoftZonePing()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FMonsterTierConfig& Cfg = GetCurrentTierConfig();
	const float Delay = FMath::FRandRange(
		FMath::Max(1.0f, Cfg.SoftPingIntervalMin),
		FMath::Max(Cfg.SoftPingIntervalMin, Cfg.SoftPingIntervalMax));

	World->GetTimerManager().SetTimer(
		SoftPingTimerHandle, this, &UMonsterEscalationComponent::FireSoftZonePing, Delay, false);
}

void UMonsterEscalationComponent::FireSoftZonePing()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FMonsterTierConfig& Cfg = GetCurrentTierConfig();
	if (!Cfg.bEnableSoftZonePing)
	{
		return;
	}

	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (Player && NavSys)
	{
		const FVector PlayerLoc = Player->GetActorLocation();
		const float MinR = Cfg.SoftPingMinRadius;
		const float MaxR = FMath::Max(MinR + 50.0f, Cfg.SoftPingMaxRadius);

		FVector ChosenPoint = PlayerLoc;
		bool bFound = false;

		for (int32 Attempt = 0; Attempt < 12; ++Attempt)
		{
			const float Angle = FMath::FRandRange(0.0f, TWO_PI);
			const float Radius = FMath::FRandRange(MinR, MaxR);
			const FVector Candidate = PlayerLoc + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);
			FNavLocation NavLoc;
			if (NavSys->ProjectPointToNavigation(Candidate, NavLoc, FVector(150.0f, 150.0f, 250.0f)))
			{
				const float Dist = FVector::Dist2D(NavLoc.Location, PlayerLoc);
				if (Dist >= MinR * 0.85f)
				{
					ChosenPoint = NavLoc.Location;
					bFound = true;
					break;
				}
			}
		}

		if (!bFound)
		{
			FNavLocation FallbackNav;
			if (NavSys->GetRandomReachablePointInRadius(PlayerLoc, MaxR, FallbackNav))
			{
				ChosenPoint = FallbackNav.Location;
				bFound = true;
			}
		}

		if (bFound)
		{
			UE_LOG(LogBackrooms, Log, TEXT("Tier 4 Soft Zone Ping emitted at %s (Dist=%.0f cm from player)"),
				*ChosenPoint.ToString(), FVector::Dist2D(ChosenPoint, PlayerLoc));
			OnSoftZonePing.Broadcast(ChosenPoint);
		}
	}

	ScheduleNextSoftZonePing();
}

void UMonsterEscalationComponent::ActivateRedEmergencyLighting()
{
	bEmergencyActive = true;

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->ActivateRedEmergencyLights_Tier4(RedEmergencyMaterial, EmergencyLightStride);
	}

	if (EmergencyAlarmSound && !AlarmAudioComp)
	{
		AlarmAudioComp = UGameplayStatics::SpawnSound2D(this, EmergencyAlarmSound, EmergencyAlarmVolume, 1.0f, 0.0f, nullptr, false, false);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			EmergencyFlickerTimerHandle, this, &UMonsterEscalationComponent::StepEmergencyFlicker, 0.18f, true);
	}

	OnEmergencyLightingActivated.Broadcast();
}

void UMonsterEscalationComponent::StepEmergencyFlicker()
{
	bEmergencyPulseHigh = !bEmergencyPulseHigh;
	const float MinVal = bEmergencyPulseHigh ? 2.5f : 0.35f;
	const float MaxVal = bEmergencyPulseHigh ? 6.5f : 1.0f;

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->SetRedEmergencyPulse_Tier4(MinVal, MaxVal, 3.5f);
	}
}
