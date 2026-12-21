#include "BackroomsEnemyController.h"
#include "BackroomsEnemy.h"
#include "BackroomsGameManager.h"
#include "BackroomsPlayerCharacter.h"
#include "CarryComponent.h"
#include "MonsterEscalationComponent.h"
#include "MyProject2.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "TimerManager.h"

ABackroomsEnemyController::ABackroomsEnemyController()
{
	PrimaryActorTick.bCanEverTick = false;

	AIPerceptionComp = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AIPerceptionComp"));
	SetPerceptionComponent(*AIPerceptionComp);

	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = 3800.0f;
	SightConfig->LoseSightRadius = 4600.0f;
	SightConfig->PeripheralVisionAngleDegrees = 85.0f;
	SightConfig->SetMaxAge(7.0f);
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;

	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	HearingConfig->HearingRange = 1400.0f;
	HearingConfig->SetMaxAge(6.0f);
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;

	AIPerceptionComp->ConfigureSense(*SightConfig);
	AIPerceptionComp->ConfigureSense(*HearingConfig);
	AIPerceptionComp->SetDominantSense(SightConfig->GetSenseImplementation());
}

void ABackroomsEnemyController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	ControlledEnemy = Cast<ABackroomsEnemy>(InPawn);

	if (AIPerceptionComp)
	{
		AIPerceptionComp->OnTargetPerceptionUpdated.RemoveAll(this);
		AIPerceptionComp->OnTargetPerceptionUpdated.AddDynamic(this, &ABackroomsEnemyController::HandleTargetPerceptionUpdated);
	}

	if (ControlledEnemy.IsValid() && ControlledEnemy->EscalationComponent)
	{
		UMonsterEscalationComponent* Esc = ControlledEnemy->EscalationComponent;
		Esc->OnTierEscalated.RemoveAll(this);
		Esc->OnTierEscalated.AddDynamic(this, &ABackroomsEnemyController::HandleTierEscalated);
		Esc->OnSoftZonePing.RemoveAll(this);
		Esc->OnSoftZonePing.AddDynamic(this, &ABackroomsEnemyController::HandleSoftZonePing);
		UpdatePerceptionConfig(Esc->GetCurrentTierConfig());
	}

	if (bUseBehaviorTree && OptionalBehaviorTree)
	{
		RunBehaviorTree(OptionalBehaviorTree);
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			BrainTimerHandle, this, &ABackroomsEnemyController::UpdateAIBrain, BrainUpdateInterval, true);
		// Refresh perception listeners next tick in case player stimuli registered after OnPossess.
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (AIPerceptionComp)
			{
				AIPerceptionComp->RequestStimuliListenerUpdate();
			}
		}));
	}

	ChooseNextPatrolPoint();
}

void ABackroomsEnemyController::OnUnPossess()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BrainTimerHandle);
	}
	ControlledEnemy.Reset();
	Super::OnUnPossess();
}

void ABackroomsEnemyController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BrainTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void ABackroomsEnemyController::UpdatePerceptionConfig(const FMonsterTierConfig& Config)
{
	if (!AIPerceptionComp)
	{
		return;
	}

	if (SightConfig)
	{
		SightConfig->SightRadius = Config.SightRadius;
		SightConfig->LoseSightRadius = FMath::Max(Config.SightRadius + 200.0f, Config.LoseSightRadius);
		SightConfig->PeripheralVisionAngleDegrees = Config.PeripheralVisionAngleDegrees;
		SightConfig->DetectionByAffiliation.bDetectEnemies = true;
		SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
		SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
		AIPerceptionComp->ConfigureSense(*SightConfig);
	}

	if (HearingConfig)
	{
		HearingConfig->HearingRange = Config.HearingRange;
		HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
		HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
		HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;
		AIPerceptionComp->ConfigureSense(*HearingConfig);
	}

	AIPerceptionComp->RequestStimuliListenerUpdate();
}

void ABackroomsEnemyController::HandleTierEscalated(int32 /*NewTier*/, const FMonsterTierConfig& Config)
{
	UpdatePerceptionConfig(Config);
}

void ABackroomsEnemyController::ResetForPlayerRespawn()
{
	StopMovement();

	CurrentState = EBackroomsEnemyState::Patrol;
	bPerceptionSeesPlayer = false;
	bCurrentlySeesPlayer = false;
	bHasInvestigateGoal = false;
	bHasActivePatrolGoal = false;
	ChasedPlayer.Reset();
	ActiveChaseMoveTarget.Reset();
	ActiveLocationMoveGoal = FVector(BIG_NUMBER);
	PredictiveSearchQueue.Empty();
	TimeSinceLastSight = 0.0f;
	LastKnownTargetLocation = FVector::ZeroVector;
	LastKnownPlayerVelocity = FVector::ZeroVector;
	InvestigateLocation = FVector::ZeroVector;

	if (const UWorld* World = GetWorld())
	{
		PostRespawnGraceUntilTime = World->GetTimeSeconds() + 8.0;
	}

	if (AIPerceptionComp)
	{
		AIPerceptionComp->ForgetAll();
	}

	if (ABackroomsEnemy* Enemy = ControlledEnemy.Get())
	{
		Enemy->ResetAttackAndLungeState();
	}

	ChooseNextPatrolPoint();
}

void ABackroomsEnemyController::EnterPostKillStand(const FVector& VictimLocation)
{
	StopMovement();

	CurrentState = EBackroomsEnemyState::PostKillLoom;
	PostKillVictimLocation = VictimLocation;
	bPerceptionSeesPlayer = false;
	bCurrentlySeesPlayer = false;
	bHasInvestigateGoal = false;
	bHasActivePatrolGoal = false;
	ChasedPlayer.Reset();
	ActiveChaseMoveTarget.Reset();
	ActiveLocationMoveGoal = FVector(BIG_NUMBER);
	PredictiveSearchQueue.Empty();
	TimeSinceLastSight = 0.0f;

	if (ABackroomsEnemy* Enemy = ControlledEnemy.Get())
	{
		if (UCharacterMovementComponent* MoveComp = Enemy->GetCharacterMovement())
		{
			MoveComp->StopMovementImmediately();
			MoveComp->Velocity = FVector::ZeroVector;
		}
		Enemy->ResetAttackAndLungeState();
		Enemy->SetMovementModeState(false, 1.0f, false);
	}

	UE_LOG(LogBackrooms, Log, TEXT("Enemy entered PostKillLoom standing over victim at %s"), *VictimLocation.ToCompactString());
}

void ABackroomsEnemyController::HandleSoftZonePing(FVector PingLocation)
{
	if (CurrentState == EBackroomsEnemyState::PostKillLoom
		|| bCurrentlySeesPlayer
		|| CurrentState == EBackroomsEnemyState::Chase
		|| CurrentState == EBackroomsEnemyState::Attack
		|| CurrentState == EBackroomsEnemyState::PredictiveSearch)
	{
		return;
	}

	InvestigateLocation = PingLocation;
	bHasInvestigateGoal = true;
	CurrentState = EBackroomsEnemyState::Investigate;
	if (ControlledEnemy.IsValid())
	{
		ControlledEnemy->SetMovementModeState(false, 1.0f, false);
	}
	IssueMoveToLocationIfNeeded(InvestigateLocation, AcceptanceRadius, true);
}

void ABackroomsEnemyController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (CurrentState == EBackroomsEnemyState::PostKillLoom)
	{
		return;
	}

	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Player || Actor != Player)
	{
		return;
	}

	if (const ABackroomsPlayerCharacter* BackroomsPlayer = Cast<ABackroomsPlayerCharacter>(Player))
	{
		if (BackroomsPlayer->IsDyingOrRespawning() || BackroomsPlayer->IsDefeated())
		{
			bPerceptionSeesPlayer = false;
			bCurrentlySeesPlayer = false;
			return;
		}
	}

	const FAISenseID SightID = UAISense::GetSenseID<UAISense_Sight>();
	const FAISenseID HearingID = UAISense::GetSenseID<UAISense_Hearing>();

	if (Stimulus.Type == SightID)
	{
		if (Stimulus.WasSuccessfullySensed())
		{
			const bool bFreshLockFromNonChase = !bCurrentlySeesPlayer
				&& (CurrentState == EBackroomsEnemyState::Patrol || CurrentState == EBackroomsEnemyState::Investigate || CurrentState == EBackroomsEnemyState::PredictiveSearch);
			bPerceptionSeesPlayer = true;
			bCurrentlySeesPlayer = true;
			ChasedPlayer = Player;
			PredictiveSearchQueue.Empty();
			TimeSinceLastSight = 0.0f;
			LastKnownTargetLocation = Player->GetActorLocation();
			LastKnownPlayerVelocity = Player->GetVelocity();
			CurrentState = EBackroomsEnemyState::Chase;

			if (ControlledEnemy.IsValid())
			{
				ControlledEnemy->SetMovementModeState(true, 1.0f, true);
				if (bFreshLockFromNonChase && ControlledEnemy->EscalationComponent)
				{
					ControlledEnemy->EscalationComponent->TryTriggerLOSLunge();
				}
			}
			IssueMoveToActorIfNeeded(Player, 25.0f);
		}
		else
		{
			bPerceptionSeesPlayer = false;
			float Dist2D = 0.0f;
			float AngleDeg = 0.0f;
			// Do not drop sight if authoritative 2-point direct LOS still sees the player.
			if (!CheckDirectLineOfSight(Player, Dist2D, AngleDeg))
			{
				bCurrentlySeesPlayer = false;
				LastKnownTargetLocation = Stimulus.StimulusLocation;
				LastKnownPlayerVelocity = Player->GetVelocity();
				ActiveChaseMoveTarget.Reset();
			}
		}
	}
	else if (Stimulus.Type == HearingID && Stimulus.WasSuccessfullySensed())
	{
		if (!bCurrentlySeesPlayer && CurrentState != EBackroomsEnemyState::Chase && CurrentState != EBackroomsEnemyState::Attack)
		{
			InvestigateLocation = Stimulus.StimulusLocation;
			bHasInvestigateGoal = true;
			CurrentState = EBackroomsEnemyState::Investigate;
			if (ControlledEnemy.IsValid())
			{
				ControlledEnemy->SetMovementModeState(false, 1.0f, false);
			}
			IssueMoveToLocationIfNeeded(InvestigateLocation, AcceptanceRadius, false);
		}
	}
}

void ABackroomsEnemyController::IssueMoveToActorIfNeeded(AActor* Target, float AcceptRadius)
{
	if (!Target)
	{
		return;
	}
	if (ActiveChaseMoveTarget.Get() == Target && GetMoveStatus() == EPathFollowingStatus::Moving)
	{
		return;
	}
	ActiveChaseMoveTarget = Target;
	ActiveLocationMoveGoal = FVector(BIG_NUMBER);
	// bStopOnOverlap=true, bUsePathfinding=true, bCanStrafe=false, FilterClass=nullptr, bAllowPartialPath=true
	MoveToActor(Target, AcceptRadius, true, true, false, nullptr, true);
}

void ABackroomsEnemyController::IssueMoveToLocationIfNeeded(const FVector& Goal, float AcceptRadius, bool bForce)
{
	if (!bForce && FVector::Dist2D(Goal, ActiveLocationMoveGoal) <= 120.0f && GetMoveStatus() == EPathFollowingStatus::Moving)
	{
		return;
	}
	ActiveChaseMoveTarget.Reset();
	ActiveLocationMoveGoal = Goal;
	// bStopOnOverlap=true, bUsePathfinding=true, bProjectDestinationToNavigation=true, bCanStrafe=false, FilterClass=nullptr, bAllowPartialPath=true
	MoveToLocation(Goal, AcceptRadius, true, true, true, false, nullptr, true);
}

bool ABackroomsEnemyController::CheckDirectLineOfSight(const ACharacter* Player, float& OutDist2D, float& OutAngleDeg) const
{
	OutDist2D = BIG_NUMBER;
	OutAngleDeg = 180.0f;

	const ABackroomsEnemy* Enemy = ControlledEnemy.Get();
	UWorld* World = GetWorld();
	if (!Enemy || !IsValid(Player) || !World)
	{
		return false;
	}

	const FVector EnemyLoc = Enemy->GetActorLocation();
	const FVector PlayerLoc = Player->GetActorLocation();
	OutDist2D = FVector::Dist2D(EnemyLoc, PlayerLoc);
	const float DeltaZ = FMath::Abs(PlayerLoc.Z - EnemyLoc.Z);

	float MaxSightRadius = SightConfig ? SightConfig->SightRadius : 3800.0f;
	float HalfFOVDeg = SightConfig ? SightConfig->PeripheralVisionAngleDegrees : 85.0f;
	if (Enemy->EscalationComponent)
	{
		const FMonsterTierConfig& Cfg = Enemy->EscalationComponent->GetCurrentTierConfig();
		MaxSightRadius = Cfg.SightRadius;
		HalfFOVDeg = Cfg.PeripheralVisionAngleDegrees;
	}

	const FVector EnemyFwd2D = Enemy->GetActorForwardVector().GetSafeNormal2D();
	const FVector ToPlayer2D = (PlayerLoc - EnemyLoc).GetSafeNormal2D();
	if (!EnemyFwd2D.IsNearlyZero() && !ToPlayer2D.IsNearlyZero())
	{
		const float Dot = FMath::Clamp(FVector::DotProduct(EnemyFwd2D, ToPlayer2D), -1.0f, 1.0f);
		OutAngleDeg = FMath::RadiansToDegrees(FMath::Acos(Dot));
	}
	else
	{
		OutAngleDeg = 0.0f;
	}

	if (OutDist2D > MaxSightRadius || DeltaZ > 220.0f)
	{
		return false;
	}

	// Cone check + 360 deg close-proximity awareness within 280 cm.
	constexpr float CloseAwarenessRadius = 280.0f;
	if (OutAngleDeg > HalfFOVDeg && OutDist2D > CloseAwarenessRadius)
	{
		return false;
	}

	FVector EyeLoc;
	FRotator EyeRot;
	Enemy->GetActorEyesViewPoint(EyeLoc, EyeRot);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BackroomsEnemyDirectLOS), false, Enemy);
	Params.AddIgnoredActor(Player);
	if (const ABackroomsPlayerCharacter* BP = Cast<ABackroomsPlayerCharacter>(Player))
	{
		if (BP->CarryComponent && IsValid(BP->CarryComponent->GetCarriedPieceActor()))
		{
			Params.AddIgnoredActor(BP->CarryComponent->GetCarriedPieceActor());
		}
	}

	// 2-point visibility check: Player head (+60 Z) and chest (+10 Z).
	const FVector TargetPoints[2] = {
		PlayerLoc + FVector(0.0f, 0.0f, 60.0f),
		PlayerLoc + FVector(0.0f, 0.0f, 10.0f)
	};

	for (const FVector& TargetPt : TargetPoints)
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, EyeLoc, TargetPt, ECC_Visibility, Params))
		{
			return true;
		}
	}
	return false;
}

void ABackroomsEnemyController::UpdateAIBrain()
{
	ABackroomsEnemy* Enemy = ControlledEnemy.Get();
	if (!Enemy)
	{
		return;
	}

	// Hold firmly in place looming over the fallen victim until CompleteRespawn() releases via ResetForPlayerRespawn().
	if (CurrentState == EBackroomsEnemyState::PostKillLoom)
	{
		if (GetMoveStatus() != EPathFollowingStatus::Idle)
		{
			StopMovement();
		}
		if (UCharacterMovementComponent* MoveComp = Enemy->GetCharacterMovement())
		{
			if (!MoveComp->Velocity.IsNearlyZero())
			{
				MoveComp->StopMovementImmediately();
			}
		}
		const FVector ToVictim = PostKillVictimLocation - Enemy->GetActorLocation();
		if (!ToVictim.IsNearlyZero())
		{
			const FRotator DesiredYaw(0.0f, ToVictim.Rotation().Yaw, 0.0f);
			Enemy->SetActorRotation(FMath::RInterpTo(Enemy->GetActorRotation(), DesiredYaw, BrainUpdateInterval, 8.0f));
		}
		return;
	}

	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(GetWorld(), 0);
	const ABackroomsPlayerCharacter* BackroomsPlayer = Cast<ABackroomsPlayerCharacter>(Player);
	const bool bPlayerUnavailable = BackroomsPlayer && (BackroomsPlayer->IsDyingOrRespawning() || BackroomsPlayer->IsDefeated());
	const bool bHasPlayer = IsValid(Player) && !bPlayerUnavailable;

	if (bPlayerUnavailable && (bCurrentlySeesPlayer || CurrentState == EBackroomsEnemyState::Chase || CurrentState == EBackroomsEnemyState::Attack || CurrentState == EBackroomsEnemyState::PredictiveSearch))
	{
		ResetForPlayerRespawn();
		return;
	}

	// Authoritative direct LOS check inside the 0.08s brain timer (independent of edge-triggered AIPerception callbacks).
	if (bHasPlayer)
	{
		float DirectDist2D = 0.0f;
		float DirectAngleDeg = 0.0f;
		const bool bDirectLOS = CheckDirectLineOfSight(Player, DirectDist2D, DirectAngleDeg);
		if (bDirectLOS)
		{
			const bool bFreshLockFromNonChase = !bCurrentlySeesPlayer
				&& (CurrentState == EBackroomsEnemyState::Patrol || CurrentState == EBackroomsEnemyState::Investigate || CurrentState == EBackroomsEnemyState::PredictiveSearch);
			bCurrentlySeesPlayer = true;
			ChasedPlayer = Player;
			PredictiveSearchQueue.Empty();
			TimeSinceLastSight = 0.0f;
			LastKnownTargetLocation = Player->GetActorLocation();
			LastKnownPlayerVelocity = Player->GetVelocity();
			if (bFreshLockFromNonChase && Enemy->EscalationComponent)
			{
				Enemy->EscalationComponent->TryTriggerLOSLunge();
			}
		}
		else if (!bPerceptionSeesPlayer)
		{
			bCurrentlySeesPlayer = false;
		}
	}
	else
	{
		bPerceptionSeesPlayer = false;
		bCurrentlySeesPlayer = false;
	}

	if (bCurrentlySeesPlayer && bHasPlayer)
	{
		LastKnownTargetLocation = Player->GetActorLocation();
		LastKnownPlayerVelocity = Player->GetVelocity();
		TimeSinceLastSight = 0.0f;

		const float Dist2D = FVector::Dist2D(Enemy->GetActorLocation(), Player->GetActorLocation());
		const float DeltaZ = FMath::Abs(Player->GetActorLocation().Z - Enemy->GetActorLocation().Z);
		if (Dist2D <= Enemy->AttackRange && DeltaZ <= 180.0f)
		{
			CurrentState = EBackroomsEnemyState::Attack;
			StopMovement();
			ActiveChaseMoveTarget.Reset();
			ActiveLocationMoveGoal = FVector(BIG_NUMBER);
			const FVector ToPlayer = Player->GetActorLocation() - Enemy->GetActorLocation();
			if (!ToPlayer.IsNearlyZero())
			{
				const FRotator DesiredYaw(0.0f, ToPlayer.Rotation().Yaw, 0.0f);
				const FRotator SmoothRot = FMath::RInterpTo(Enemy->GetActorRotation(), DesiredYaw, BrainUpdateInterval, 14.0f);
				Enemy->SetActorRotation(SmoothRot);
			}
			Enemy->PerformAttack(Player);
			return;
		}

		CurrentState = EBackroomsEnemyState::Chase;
		Enemy->SetMovementModeState(true, 1.0f, true);
		IssueMoveToActorIfNeeded(Player, 25.0f);
		return;
	}

	if (CurrentState == EBackroomsEnemyState::Chase || CurrentState == EBackroomsEnemyState::Attack)
	{
		TimeSinceLastSight += BrainUpdateInterval;
		Enemy->SetMovementModeState(true, 1.0f, true);
		IssueMoveToLocationIfNeeded(LastKnownTargetLocation, AcceptanceRadius, false);
		if (TimeSinceLastSight >= LoseSightGraceSeconds)
		{
			BeginPredictiveSearch(LastKnownTargetLocation, LastKnownPlayerVelocity);
		}
		return;
	}

	if (CurrentState == EBackroomsEnemyState::PredictiveSearch)
	{
		Enemy->SetMovementModeState(true, 0.85f, true);
		if (GetMoveStatus() == EPathFollowingStatus::Idle || FVector::Dist2D(Enemy->GetActorLocation(), ActiveLocationMoveGoal) <= AcceptanceRadius + 40.0f)
		{
			AdvancePredictiveSearch();
		}
		return;
	}

	if (CurrentState == EBackroomsEnemyState::Investigate)
	{
		Enemy->SetMovementModeState(false, 1.0f, false);
		const float DistToGoal = FVector::Dist2D(Enemy->GetActorLocation(), InvestigateLocation);
		if (!bHasInvestigateGoal || DistToGoal <= AcceptanceRadius + 30.0f || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			bHasInvestigateGoal = false;
			CurrentState = EBackroomsEnemyState::Patrol;
			ChooseNextPatrolPoint();
		}
		return;
	}

	// Patrol state
	Enemy->SetMovementModeState(false, 1.0f, false);
	if (!bHasActivePatrolGoal || GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		ChooseNextPatrolPoint();
	}
}

void ABackroomsEnemyController::BeginPredictiveSearch(const FVector& Origin, const FVector& LastVel)
{
	PredictiveSearchQueue.Empty();
	CurrentState = EBackroomsEnemyState::PredictiveSearch;

	ABackroomsEnemy* Enemy = ControlledEnemy.Get();
	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	if (!Enemy || !NavSys)
	{
		CurrentState = EBackroomsEnemyState::Patrol;
		ChooseNextPatrolPoint();
		return;
	}

	// 1. Overshoot corner cut-off point along player's last heading.
	FVector Dir = LastVel.GetSafeNormal2D();
	if (Dir.IsNearlyZero())
	{
		Dir = (Origin - Enemy->GetActorLocation()).GetSafeNormal2D();
	}
	if (Dir.IsNearlyZero())
	{
		Dir = Enemy->GetActorForwardVector().GetSafeNormal2D();
	}

	const FVector OvershootCandidate = Origin + Dir * PredictiveOvershootDistance;
	FNavLocation NavLoc;
	FVector Anchor = Origin;
	if (NavSys->ProjectPointToNavigation(OvershootCandidate, NavLoc, FVector(220.0f, 220.0f, 240.0f)))
	{
		PredictiveSearchQueue.Add(NavLoc.Location);
		Anchor = NavLoc.Location;
	}
	else if (NavSys->ProjectPointToNavigation(Origin, NavLoc, FVector(220.0f, 220.0f, 240.0f)))
	{
		PredictiveSearchQueue.Add(NavLoc.Location);
		Anchor = NavLoc.Location;
	}

	// 2. Two nearby navigable flanking points (500-900 cm radius).
	for (int32 FlankIdx = 0; FlankIdx < 2; ++FlankIdx)
	{
		const float SideSign = (FlankIdx == 0) ? 1.0f : -1.0f;
		const float YawAngle = SideSign * FMath::FRandRange(55.0f, 115.0f);
		const float Radius = FMath::FRandRange(500.0f, 900.0f);
		const FVector FlankDir = Dir.RotateAngleAxis(YawAngle, FVector::UpVector);
		const FVector FlankCandidate = Anchor + FlankDir * Radius;
		if (NavSys->ProjectPointToNavigation(FlankCandidate, NavLoc, FVector(220.0f, 220.0f, 240.0f)))
		{
			PredictiveSearchQueue.Add(NavLoc.Location);
		}
		else if (NavSys->GetRandomReachablePointInRadius(Anchor, 900.0f, NavLoc))
		{
			PredictiveSearchQueue.Add(NavLoc.Location);
		}
	}

	UE_LOG(LogBackrooms, Log, TEXT("PredictiveSearch started with %d waypoints (Overshoot=%s)"),
		PredictiveSearchQueue.Num(), *Anchor.ToCompactString());

	Enemy->SetMovementModeState(true, 0.85f, true);
	AdvancePredictiveSearch();
}

void ABackroomsEnemyController::AdvancePredictiveSearch()
{
	if (PredictiveSearchQueue.Num() == 0)
	{
		CurrentState = EBackroomsEnemyState::Patrol;
		if (ABackroomsEnemy* Enemy = ControlledEnemy.Get())
		{
			Enemy->SetMovementModeState(false, 1.0f, false);
		}
		ChooseNextPatrolPoint();
		return;
	}

	const FVector NextGoal = PredictiveSearchQueue[0];
	PredictiveSearchQueue.RemoveAt(0);
	IssueMoveToLocationIfNeeded(NextGoal, AcceptanceRadius, true);
}

void ABackroomsEnemyController::ChooseNextPatrolPoint()
{
	ABackroomsEnemy* Enemy = ControlledEnemy.Get();
	UWorld* World = GetWorld();
	if (!Enemy || !World)
	{
		return;
	}

	++PatrolLegCounter;

	// Tier 2+: periodically inject the Photo Frame Hub room into patrol waypoints.
	if (Enemy->EscalationComponent && Enemy->EscalationComponent->ShouldIncludeHubInPatrol())
	{
		if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
		{
			FVector HubLoc;
			if (Manager->GetRegisteredHubLocation(HubLoc) && FMath::FRand() < HubPatrolChance)
			{
				CurrentPatrolGoal = HubLoc;
				bHasActivePatrolGoal = true;
				IssueMoveToLocationIfNeeded(CurrentPatrolGoal, AcceptanceRadius + 60.0f, true);
				UE_LOG(LogBackrooms, Verbose, TEXT("Tier 2+ Patrol injecting Photo Frame Hub at %s"), *HubLoc.ToString());
				return;
			}
		}
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSys)
	{
		return;
	}

	// Smarter Active Hunting: every 2nd patrol leg biases into a 1400-2800 cm ring around the player
	// (respects post-respawn grace bubble and never picks exact player coordinates).
	if (PatrolLegCounter % 2 == 0 && World->GetTimeSeconds() >= PostRespawnGraceUntilTime)
	{
		if (const ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
		{
			if (!Player->IsDyingOrRespawning() && !Player->IsDefeated())
			{
				const FVector PlayerLoc = Player->GetActorLocation();
				for (int32 Attempt = 0; Attempt < 10; ++Attempt)
				{
					const float Angle = FMath::FRandRange(0.0f, TWO_PI);
					const float Radius = FMath::FRandRange(1400.0f, 2800.0f);
					const FVector Candidate = PlayerLoc + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);
					FNavLocation RingNav;
					if (NavSys->ProjectPointToNavigation(Candidate, RingNav, FVector(220.0f, 220.0f, 260.0f))
						&& FVector::Dist2D(RingNav.Location, PlayerLoc) >= 1350.0f)
					{
						CurrentPatrolGoal = RingNav.Location;
						bHasActivePatrolGoal = true;
						IssueMoveToLocationIfNeeded(CurrentPatrolGoal, AcceptanceRadius, true);
						return;
					}
				}
			}
		}
	}

	FNavLocation NavLoc;
	if (NavSys->GetRandomReachablePointInRadius(Enemy->GetActorLocation(), PatrolRadius, NavLoc))
	{
		CurrentPatrolGoal = NavLoc.Location;
		bHasActivePatrolGoal = true;
		IssueMoveToLocationIfNeeded(CurrentPatrolGoal, AcceptanceRadius, true);
	}
}

bool ABackroomsEnemyController::IsValidNavTarget(const FVector& Loc) const
{
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!NavSys)
	{
		return false;
	}
	FNavLocation Out;
	return NavSys->ProjectPointToNavigation(Loc, Out, FVector(120.0f, 120.0f, 200.0f));
}
