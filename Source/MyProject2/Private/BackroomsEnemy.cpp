#include "BackroomsEnemy.h"
#include "BackroomsEnemyController.h"
#include "BackroomsGameManager.h"
#include "MonsterEscalationComponent.h"
#include "MyProject2.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"

ABackroomsEnemy::ABackroomsEnemy()
{
	PrimaryActorTick.bCanEverTick = false;

	// Match scaled SKM_Quinn standing height (180.169 * 1.2887 = 232.18 cm -> half-height 116.1 cm, feet flush at -116.1).
	if (UCapsuleComponent* Cap = GetCapsuleComponent())
	{
		Cap->InitCapsuleSize(34.0f, 116.1f);
	}
	if (USkeletalMeshComponent* EnemyMesh = GetMesh())
	{
		EnemyMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -116.1f));
	}

	AIControllerClass = ABackroomsEnemyController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	EscalationComponent = CreateDefaultSubobject<UMonsterEscalationComponent>(TEXT("EscalationComponent"));

	VocalLoopAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("VocalLoopAudio"));
	VocalLoopAudio->SetupAttachment(RootComponent);
	VocalLoopAudio->bAutoActivate = false;

	HeartbeatAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("HeartbeatAudio"));
	HeartbeatAudio->SetupAttachment(RootComponent);
	HeartbeatAudio->bAutoActivate = false;

	ApplyTightMovementTuning();
}

void ABackroomsEnemy::ApplyTightMovementTuning()
{
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->bUseControllerDesiredRotation = false;
		MoveComp->RotationRate = FRotator(0.0f, 840.0f, 0.0f);
		MoveComp->MaxAcceleration = 3800.0f;
		MoveComp->BrakingDecelerationWalking = 3200.0f;
		MoveComp->GroundFriction = 10.0f;
		if (FBoolProperty* UseAccelProp = FindFProperty<FBoolProperty>(UNavMovementComponent::StaticClass(), TEXT("bUseAccelerationForPaths")))
		{
			UseAccelProp->SetPropertyValue_InContainer(MoveComp, true);
		}
		MoveComp->bRequestedMoveUseAcceleration = true;
		MoveComp->MaxStepHeight = 45.0f;
		MoveComp->MaxWalkSpeed = BasePatrolSpeed;
		// Explicitly match RecastNavMesh-Default (40 / 144 / 45) without altering visual mesh scale or capsule height.
		MoveComp->SetUpdateNavAgentWithOwnersCollisions(false);
		MoveComp->NavAgentProps.AgentRadius = 40.0f;
		MoveComp->NavAgentProps.AgentHeight = 144.0f;
		MoveComp->NavAgentProps.AgentStepHeight = 45.0f;
		MoveComp->NavAgentProps.bCanWalk = true;
	}
}

void ABackroomsEnemy::BeginPlay()
{
	Super::BeginPlay();

	InitialSpawnTransform = GetActorTransform();

	// Neutralize legacy Blueprint/Level-BP touch-kill overlap bindings (e.g., GrabCollison -> OnActorBeginOverlap -> LOSE_C).
	// Damage must flow strictly through ABackroomsEnemy::PerformAttack -> ABackroomsPlayerCharacter::TakeDamage.
	OnActorBeginOverlap.Clear();
	TArray<UPrimitiveComponent*> PrimComps;
	GetComponents<UPrimitiveComponent>(PrimComps);
	for (UPrimitiveComponent* Comp : PrimComps)
	{
		if (!Comp)
		{
			continue;
		}
		// Never let the moving monster's components (e.g. legacy GrabCollison / Plane) dirty NavOctree every frame.
		Comp->SetCanEverAffectNavigation(false);
		if (Comp->GetName().Contains(TEXT("Grab")))
		{
			Comp->SetGenerateOverlapEvents(false);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			UE_LOG(LogBackrooms, Log, TEXT("Disabled legacy enemy grab overlap trigger: %s.%s"), *GetName(), *Comp->GetName());
		}
	}
	if (UCapsuleComponent* Cap = GetCapsuleComponent())
	{
		Cap->SetGenerateOverlapEvents(false);
	}

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->RegisterActiveEnemy(this);
	}

	if (EscalationComponent)
	{
		EscalationComponent->OnTierEscalated.RemoveAll(this);
		EscalationComponent->OnLOSLungeTriggered.RemoveAll(this);
		EscalationComponent->OnTierEscalated.AddDynamic(this, &ABackroomsEnemy::HandleTierEscalated);
		EscalationComponent->OnLOSLungeTriggered.AddDynamic(this, &ABackroomsEnemy::HandleLOSLunge);
	}

	if (VocalLoopAudio && VocalLoopSound)
	{
		VocalLoopAudio->SetSound(VocalLoopSound);
		VocalLoopAudio->Play();
	}

	// Enemy-side HeartbeatAudio is intentionally disabled so it never double-plays with the all-tier player heartbeat.
	if (HeartbeatAudio && HeartbeatAudio->IsPlaying())
	{
		HeartbeatAudio->Stop();
	}

	ApplyTightMovementTuning();
	UpdateVocalAudioForState();
	RefreshMoveSpeed();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			FootstepTimerHandle, this, &ABackroomsEnemy::StepMonsterFootstep, 0.40f, false);
	}
}

void ABackroomsEnemy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearLightFlickerAura();
	if (EscalationComponent)
	{
		EscalationComponent->OnTierEscalated.RemoveAll(this);
		EscalationComponent->OnLOSLungeTriggered.RemoveAll(this);
	}
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(LungeTimerHandle);
		TM.ClearTimer(AttackCooldownTimerHandle);
		TM.ClearTimer(FootstepTimerHandle);
		TM.ClearTimer(FlickerAuraTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void ABackroomsEnemy::SetChaseState(bool bChasing)
{
	SetMovementModeState(bChasing, 1.0f, bChasing);
}

void ABackroomsEnemy::SetMovementModeState(bool bChasing, float SpeedScale, bool bFlickerAuraActive)
{
	const float ClampedScale = FMath::Max(0.25f, SpeedScale);
	const bool bStateChanged = (bIsChasing != bChasing) || !FMath::IsNearlyEqual(ActiveStateSpeedScale, ClampedScale);
	bIsChasing = bChasing;
	ActiveStateSpeedScale = ClampedScale;

	if (bStateChanged)
	{
		RefreshMoveSpeed();
		UpdateVocalAudioForState();
	}

	if (bFlickerAuraEnabled != bFlickerAuraActive)
	{
		bFlickerAuraEnabled = bFlickerAuraActive;
		if (bFlickerAuraEnabled)
		{
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().SetTimer(
					FlickerAuraTimerHandle, this, &ABackroomsEnemy::StepLightFlickerAura, 0.15f, true);
			}
		}
		else
		{
			ClearLightFlickerAura();
		}
	}
}

bool ABackroomsEnemy::IsActivelySeeingPlayer() const
{
	if (const ABackroomsEnemyController* Ctrl = Cast<ABackroomsEnemyController>(GetController()))
	{
		return Ctrl->IsActivelySeeingPlayer();
	}
	return false;
}

void ABackroomsEnemy::RefreshMoveSpeed()
{
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	const float BaseSpeed = bIsChasing ? BaseChaseSpeed : BasePatrolSpeed;
	const float TierMult = EscalationComponent ? EscalationComponent->GetCurrentTierConfig().SpeedMultiplier : 1.0f;
	MoveComp->MaxWalkSpeed = BaseSpeed * ActiveStateSpeedScale * TierMult * ActiveLungeSpeedMultiplier;
}

void ABackroomsEnemy::UpdateVocalAudioForState()
{
	if (!VocalLoopAudio)
	{
		return;
	}

	const float TierPitch = EscalationComponent ? EscalationComponent->GetCurrentTierConfig().MonsterVocalPitchMultiplier : 1.0f;
	const float TierVol = EscalationComponent ? EscalationComponent->GetCurrentTierConfig().AmbientHumVolumeMultiplier : 1.0f;

	if (bIsChasing || bFlickerAuraEnabled)
	{
		VocalLoopAudio->SetPitchMultiplier(FMath::Clamp(TierPitch * 1.12f, 0.45f, 1.8f));
		VocalLoopAudio->SetVolumeMultiplier(FMath::Clamp(TierVol * 1.25f, 0.8f, 2.2f));
	}
	else
	{
		VocalLoopAudio->SetPitchMultiplier(FMath::Clamp(TierPitch * 0.85f, 0.40f, 1.4f));
		VocalLoopAudio->SetVolumeMultiplier(FMath::Clamp(TierVol * 0.55f, 0.3f, 1.2f));
	}
}

void ABackroomsEnemy::HandleTierEscalated(int32 NewTier, const FMonsterTierConfig& Config)
{
	RefreshMoveSpeed();

	if (VocalLoopAudio)
	{
		if (TierVocalOverrides.IsValidIndex(NewTier) && TierVocalOverrides[NewTier])
		{
			VocalLoopAudio->SetSound(TierVocalOverrides[NewTier]);
			if (!VocalLoopAudio->IsPlaying())
			{
				VocalLoopAudio->Play();
			}
		}
		UpdateVocalAudioForState();
	}

	OnTierVisualsUpdatedBP(NewTier, Config);
}

void ABackroomsEnemy::HandleLOSLunge(float DurationSeconds)
{
	if (!EscalationComponent)
	{
		return;
	}

	bIsLunging = true;
	ActiveLungeSpeedMultiplier = EscalationComponent->GetCurrentTierConfig().LungeSpeedMultiplier;
	RefreshMoveSpeed();

	if (LungeCueSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, LungeCueSound, GetActorLocation());
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LungeTimerHandle);
		World->GetTimerManager().SetTimer(
			LungeTimerHandle, this, &ABackroomsEnemy::EndLunge, FMath::Max(0.1f, DurationSeconds), false);
	}
}

void ABackroomsEnemy::EndLunge()
{
	bIsLunging = false;
	ActiveLungeSpeedMultiplier = 1.0f;
	RefreshMoveSpeed();
}

bool ABackroomsEnemy::PerformAttack(AActor* Target)
{
	if (bAttackOnCooldown || !IsValid(Target))
	{
		return false;
	}

	bAttackOnCooldown = true;
	const float Applied = UGameplayStatics::ApplyDamage(Target, AttackDamage, GetController(), this, nullptr);
	UE_LOG(LogBackrooms, Log, TEXT("ABackroomsEnemy::PerformAttack hit %s for %.1f damage (Applied=%.1f)"),
		*Target->GetName(), AttackDamage, Applied);
	OnAttackPlayerBP(Target);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			AttackCooldownTimerHandle, this, &ABackroomsEnemy::ResetAttackCooldown, AttackCooldown, false);
	}
	return true;
}

void ABackroomsEnemy::ResetAttackAndLungeState()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(LungeTimerHandle);
		TM.ClearTimer(AttackCooldownTimerHandle);
	}
	bIsLunging = false;
	bAttackOnCooldown = false;
	ActiveLungeSpeedMultiplier = 1.0f;
	SetMovementModeState(false, 1.0f, false);
	ClearLightFlickerAura();
	RefreshMoveSpeed();
}

void ABackroomsEnemy::ResetAttackCooldown()
{
	bAttackOnCooldown = false;
}

void ABackroomsEnemy::StepMonsterFootstep()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Speed2D = GetVelocity().Size2D();
	float NextDelay = 0.35f;

	if (FootstepSound && Speed2D > 30.0f)
	{
		const float Vol = FMath::GetMappedRangeValueClamped(FVector2D(300.0f, 560.0f), FVector2D(0.60f, 1.00f), Speed2D);
		const float Pitch = FMath::FRandRange(0.88f, 1.05f);
		UGameplayStatics::PlaySoundAtLocation(
			this, FootstepSound, GetActorLocation() - FVector(0.0f, 0.0f, 70.0f), Vol, Pitch, 0.0f, FootstepAttenuation);
		NextDelay = FMath::GetMappedRangeValueClamped(FVector2D(320.0f, 560.0f), FVector2D(0.42f, 0.22f), Speed2D);
	}

	World->GetTimerManager().SetTimer(
		FootstepTimerHandle, this, &ABackroomsEnemy::StepMonsterFootstep, NextDelay, false);
}

void ABackroomsEnemy::StepLightFlickerAura()
{
	ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	if (!Manager)
	{
		return;
	}

	Manager->RegisterHallwayLights();
	const FVector MyLoc = GetActorLocation();
	const int32 Total = Manager->GetRegisteredLightCount();

	TSet<int32> StillInRange;
	for (int32 i = 0; i < Total; ++i)
	{
		if (Manager->IsLightPermanentlyDead(i))
		{
			continue;
		}
		FVector LightLoc;
		if (Manager->GetLightWorldLocation(i, LightLoc) && FVector::Dist2D(LightLoc, MyLoc) <= LightFlickerAuraRadius)
		{
			StillInRange.Add(i);
			const bool bDim = FMath::FRand() < 0.50f;
			Manager->SetTemporaryLightOverride(i, bDim ? 0.0f : 0.35f, bDim ? 0.12f : 2.8f, 14.0f);
		}
	}

	// Restore any panel the monster moved away from (respecting Tier 3 dead / Tier 4 red states).
	for (const int32 OldIdx : ActiveFlickerLightIndices)
	{
		if (!StillInRange.Contains(OldIdx))
		{
			Manager->RestoreLightToTierState(OldIdx);
		}
	}
	ActiveFlickerLightIndices = MoveTemp(StillInRange);
}

void ABackroomsEnemy::ClearLightFlickerAura()
{
	bFlickerAuraEnabled = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FlickerAuraTimerHandle);
	}
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		for (const int32 Idx : ActiveFlickerLightIndices)
		{
			Manager->RestoreLightToTierState(Idx);
		}
	}
	ActiveFlickerLightIndices.Empty();
}
