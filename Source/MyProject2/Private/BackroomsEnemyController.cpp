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
#include "TimerManager.h"

ABackroomsEnemyController::ABackroomsEnemyController()
{
	PrimaryActorTick.bCanEverTick = false;

	AIPerceptionComp = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AIPerceptionComp"));
	SetPerceptionComponent(*AIPerceptionComp);

	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = 3800.0f;
	SightConfig->LoseSightRadius = 4000.0f;
	SightConfig->PeripheralVisionAngleDegrees = 85.0f;
	SightConfig->SetMaxAge(0.5f);
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;

	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	HearingConfig->HearingRange = 1400.0f;
	HearingConfig->SetMaxAge(4.0f);
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;

	AIPerceptionComp->ConfigureSense(*SightConfig);
	AIPerceptionComp->ConfigureSense(*HearingConfig);
	AIPerceptionComp->SetDominantSense(SightConfig->GetSenseImplementation());
}

void ABackroomsEnemyController::BeginPlay()
{
	Super::BeginPlay();

	if (GetPawn())
	{
		if (!ControlledEnemy.IsValid())
		{
			ControlledEnemy = Cast<ABackroomsEnemy>(GetPawn());
		}
		if (!bUseBehaviorTree || !OptionalBehaviorTree)
		{
			StartBrainTimerIfNeeded();
		}
	}
}

void ABackroomsEnemyController::StartBrainTimerIfNeeded()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		if (!TM.IsTimerActive(BrainTimerHandle))
		{
			TM.SetTimer(BrainTimerHandle, this, &ABackroomsEnemyController::UpdateAIBrain, BrainUpdateInterval, true);
		}
	}
}

void ABackroomsEnemyController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	ControlledEnemy = Cast<ABackroomsEnemy>(InPawn);
	LastStuckCheckLoc = InPawn ? InPawn->GetActorLocation() : FVector::ZeroVector;
	StuckTimerSeconds = 0.0f;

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
		UpdatePerceptionConfig(Esc->GetCurrentTierConfig());
	}

	if (bUseBehaviorTree && OptionalBehaviorTree)
	{
		RunBehaviorTree(OptionalBehaviorTree);
		return;
	}

	StartBrainTimerIfNeeded();
	if (UWorld* World = GetWorld())
	{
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
	if (AIPerceptionComp)
	{
		AIPerceptionComp->OnTargetPerceptionUpdated.RemoveAll(this);
	}
	if (ControlledEnemy.IsValid() && ControlledEnemy->EscalationComponent)
	{
		ControlledEnemy->EscalationComponent->OnTierEscalated.RemoveAll(this);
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
	if (AIPerceptionComp)
	{
		AIPerceptionComp->OnTargetPerceptionUpdated.RemoveAll(this);
	}
	if (ControlledEnemy.IsValid() && ControlledEnemy->EscalationComponent)
	{
		ControlledEnemy->EscalationComponent->OnTierEscalated.RemoveAll(this);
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
		SightConfig->LoseSightRadius = FMath::Max(Config.SightRadius + 100.0f, Config.SightRadius);
		SightConfig->PeripheralVisionAngleDegrees = Config.PeripheralVisionAngleDegrees;
		SightConfig->SetMaxAge(0.5f);
		SightConfig->DetectionByAffiliation.bDetectEnemies = true;
		SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
		SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
		AIPerceptionComp->ConfigureSense(*SightConfig);
	}

	if (HearingConfig)
	{
		HearingConfig->HearingRange = Config.HearingRange;
		HearingConfig->SetMaxAge(4.0f);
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
	bCurrentlySeesPlayer = false;
	bHasLastSeenGoal = false;
	bHasLastHeardGoal = false;
	bHasActivePatrolGoal = false;
	bInspectingSpot = false;
	bInvestigateUsesChaseSpeed = false;
	InspectionElapsed = 0.0f;
	ActiveChaseMoveTarget.Reset();
	ActiveLocationMoveGoal = FVector(BIG_NUMBER);
	LastSeenLocation = FVector::ZeroVector;
	LastHeardLocation = FVector::ZeroVector;

	if (AIPerceptionComp)
	{
		AIPerceptionComp->ForgetAll();
	}

	if (ABackroomsEnemy* Enemy = ControlledEnemy.Get())
	{
		Enemy->ResetAttackAndLungeState();
		Enemy->SetMovementModeState(false, 1.0f, false);
	}

	ChooseNextPatrolPoint();
}

void ABackroomsEnemyController::EnterPostKillStand(const FVector& VictimLocation)
{
	StopMovement();

	CurrentState = EBackroomsEnemyState::PostKillLoom;
	PostKillVictimLocation = VictimLocation;
	bCurrentlySeesPlayer = false;
	bHasLastSeenGoal = false;
	bHasLastHeardGoal = false;
	bHasActivePatrolGoal = false;
	bInspectingSpot = false;
	bInvestigateUsesChaseSpeed = false;
	ActiveChaseMoveTarget.Reset();
	ActiveLocationMoveGoal = FVector(BIG_NUMBER);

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

void ABackroomsEnemyController::SetMenuFrozen(bool bFrozen)
{
	bMenuFrozen = bFrozen;
	if (bMenuFrozen)
	{
		StopMovement();
		bCurrentlySeesPlayer = false;
		bHasLastSeenGoal = false;
		bHasLastHeardGoal = false;
		bHasActivePatrolGoal = false;
		bInspectingSpot = false;
		ActiveChaseMoveTarget.Reset();
		ActiveLocationMoveGoal = FVector(BIG_NUMBER);
		if (AIPerceptionComp)
		{
			AIPerceptionComp->ForgetAll();
		}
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
	}
	else
	{
		CurrentState = EBackroomsEnemyState::Patrol;
		bHasActivePatrolGoal = false;
		ChooseNextPatrolPoint();
	}
}

void ABackroomsEnemyController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (bMenuFrozen || CurrentState == EBackroomsEnemyState::PostKillLoom)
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
			bCurrentlySeesPlayer = false;
			return;
		}
	}

	const FAISenseID HearingID = UAISense::GetSenseID<UAISense_Hearing>();
	// Sight state is strictly governed by CheckDirectLineOfSight inside UpdateAIBrain — never stale UAISense_Sight callbacks.
	if (Stimulus.Type == HearingID && Stimulus.WasSuccessfullySensed())
	{
		// Hearing only sets a static LastHeardLocation for investigation: never sets bCurrentlySeesPlayer,
		// never triggers fear camera shake / spotted heartbeat peak, and never calls MoveToActor(Player).
		if (!bCurrentlySeesPlayer && CurrentState != EBackroomsEnemyState::Chase && CurrentState != EBackroomsEnemyState::Attack)
		{
			LastHeardLocation = ProjectToNavOrSelf(Stimulus.StimulusLocation);
			bHasLastHeardGoal = true;
			bInspectingSpot = false;
			bInvestigateUsesChaseSpeed = false;
			CurrentState = EBackroomsEnemyState::Investigate;
			if (ControlledEnemy.IsValid())
			{
				ControlledEnemy->SetMovementModeState(false, 1.0f, false);
			}
			IssueMoveToLocationIfNeeded(LastHeardLocation, AcceptanceRadius, true);
		}
	}
}

FVector ABackroomsEnemyController::ProjectToNavOrSelf(const FVector& WorldLoc) const
{
	if (UWorld* World = GetWorld())
	{
		if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			FNavLocation OutNav;
			if (NavSys->ProjectPointToNavigation(WorldLoc, OutNav, FVector(250.0f, 250.0f, 260.0f)))
			{
				return OutNav.Location;
			}
		}
	}
	return WorldLoc;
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
	const EPathFollowingRequestResult::Type ReqResult = MoveToActor(Target, AcceptRadius, true, true, false, nullptr, true);
	auto ResultName = [](EPathFollowingRequestResult::Type R) -> const TCHAR*
	{
		switch (R)
		{
		case EPathFollowingRequestResult::Failed: return TEXT("Failed");
		case EPathFollowingRequestResult::AlreadyAtGoal: return TEXT("AlreadyAtGoal");
		case EPathFollowingRequestResult::RequestSuccessful: return TEXT("RequestSuccessful");
		default: return TEXT("Unknown");
		}
	};
	LastMoveResultStr = ResultName(ReqResult);

	if (ReqResult == EPathFollowingRequestResult::Failed)
	{
		const FVector ProjLoc = ProjectToNavOrSelf(Target->GetActorLocation());
		ActiveChaseMoveTarget.Reset();
		ActiveLocationMoveGoal = ProjLoc;
		const EPathFollowingRequestResult::Type FallbackRes = MoveToLocation(ProjLoc, AcceptRadius, true, true, true, false, nullptr, true);
		LastMoveResultStr = FString::Printf(TEXT("ActorFailed->Proj:%s"), ResultName(FallbackRes));
	}
}

void ABackroomsEnemyController::IssueMoveToLocationIfNeeded(const FVector& Goal, float AcceptRadius, bool bForce)
{
	if (!bForce && FVector::Dist2D(Goal, ActiveLocationMoveGoal) <= 120.0f && GetMoveStatus() == EPathFollowingStatus::Moving)
	{
		return;
	}
	ActiveChaseMoveTarget.Reset();
	ActiveLocationMoveGoal = Goal;
	const EPathFollowingRequestResult::Type ReqResult = MoveToLocation(Goal, AcceptRadius, true, true, true, false, nullptr, true);
	switch (ReqResult)
	{
	case EPathFollowingRequestResult::Failed: LastMoveResultStr = TEXT("Loc:Failed"); break;
	case EPathFollowingRequestResult::AlreadyAtGoal: LastMoveResultStr = TEXT("Loc:AlreadyAtGoal"); break;
	case EPathFollowingRequestResult::RequestSuccessful: LastMoveResultStr = TEXT("Loc:OK"); break;
	default: LastMoveResultStr = TEXT("Loc:Unknown"); break;
	}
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

	// Cone check; even within 280 cm close awareness, visibility raycasts below remain strictly mandatory.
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

	// Dynamic live-pose 2-point visibility check: actual eye location (drops when crouched!) and live capsule center.
	const FVector TargetPoints[2] = {
		Player->GetPawnViewLocation(),
		PlayerLoc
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

void ABackroomsEnemyController::EnterInvestigateLastSeen(const FVector& StaticLocation, bool bUseChaseSpeed)
{
	// Immediately abort any live MoveToActor(Player) path so UE5 stops tracking behind walls.
	StopMovement();
	ActiveChaseMoveTarget.Reset();
	ActiveLocationMoveGoal = FVector(BIG_NUMBER);

	LastSeenLocation = ProjectToNavOrSelf(StaticLocation);
	bHasLastSeenGoal = true;
	bInspectingSpot = false;
	bInvestigateUsesChaseSpeed = bUseChaseSpeed;
	InspectionElapsed = 0.0f;
	CurrentState = EBackroomsEnemyState::InvestigateLastSeen;

	if (ABackroomsEnemy* Enemy = ControlledEnemy.Get())
	{
		Enemy->SetMovementModeState(bUseChaseSpeed, bUseChaseSpeed ? 0.92f : 1.0f, bUseChaseSpeed);
	}
	IssueMoveToLocationIfNeeded(LastSeenLocation, AcceptanceRadius, true);
	UE_LOG(LogBackrooms, Log, TEXT("LOS lost -> InvestigateLastSeen static point %s"), *LastSeenLocation.ToCompactString());
}

void ABackroomsEnemyController::BeginSpotInspection()
{
	StopMovement();
	ActiveChaseMoveTarget.Reset();
	ActiveLocationMoveGoal = FVector(BIG_NUMBER);

	bInspectingSpot = true;
	InspectionElapsed = 0.0f;
	InspectionDuration = FMath::FRandRange(SpotInspectionMinSeconds, FMath::Max(SpotInspectionMinSeconds, SpotInspectionMaxSeconds));
	if (const ABackroomsEnemy* Enemy = ControlledEnemy.Get())
	{
		InspectionBaseYaw = Enemy->GetActorRotation().Yaw;
	}
}

void ABackroomsEnemyController::StepSpotInspection()
{
	ABackroomsEnemy* Enemy = ControlledEnemy.Get();
	if (!Enemy)
	{
		return;
	}

	InspectionElapsed += BrainUpdateInterval;
	if (InspectionElapsed >= InspectionDuration)
	{
		bInspectingSpot = false;
		bHasLastSeenGoal = false;
		bHasLastHeardGoal = false;
		bInvestigateUsesChaseSpeed = false;
		CurrentState = EBackroomsEnemyState::Patrol;
		Enemy->SetMovementModeState(false, 1.0f, false);
		ChooseNextPatrolPoint();
		return;
	}

	// Smooth timer-driven yaw scan (+/-55 deg) with zero Actor Tick.
	const float Phase = (InspectionElapsed / FMath::Max(0.5f, InspectionDuration)) * TWO_PI;
	const float TargetYaw = InspectionBaseYaw + FMath::Sin(Phase) * SpotInspectionYawAmplitudeDeg;
	const FRotator DesiredRot(0.0f, TargetYaw, 0.0f);
	Enemy->SetActorRotation(FMath::RInterpTo(Enemy->GetActorRotation(), DesiredRot, BrainUpdateInterval, 6.0f));
	Enemy->SetMovementModeState(false, 1.0f, false);
}

void ABackroomsEnemyController::UpdateAIBrain()
{
	ABackroomsEnemy* Enemy = ControlledEnemy.Get();
	if (!Enemy)
	{
		return;
	}

	if (bMenuFrozen)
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
		Enemy->SetMovementModeState(false, 1.0f, false);
		return;
	}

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

	if (bPlayerUnavailable && (bCurrentlySeesPlayer || CurrentState == EBackroomsEnemyState::Chase || CurrentState == EBackroomsEnemyState::Attack || CurrentState == EBackroomsEnemyState::InvestigateLastSeen))
	{
		ResetForPlayerRespawn();
		return;
	}

	// STRICT AUTHORITATIVE DIRECT LOS GATE:
	// If all rays are blocked by walls, bCurrentlySeesPlayer flips false IMMEDIATELY (zero grace, zero stale perception).
	const bool bWasSeeingPlayer = bCurrentlySeesPlayer;
	bool bDirectLOS = false;
	if (bHasPlayer)
	{
		float DirectDist2D = 0.0f;
		float DirectAngleDeg = 0.0f;
		bDirectLOS = CheckDirectLineOfSight(Player, DirectDist2D, DirectAngleDeg);
	}
	bCurrentlySeesPlayer = bDirectLOS;

	if (bCurrentlySeesPlayer && bHasPlayer)
	{
		const bool bFreshLock = !bWasSeeingPlayer
			&& (CurrentState != EBackroomsEnemyState::Chase && CurrentState != EBackroomsEnemyState::Attack);

		bInspectingSpot = false;
		bHasLastHeardGoal = false;
		LastSeenLocation = ProjectToNavOrSelf(Player->GetActorLocation());
		bHasLastSeenGoal = true;

		if (bFreshLock && Enemy->EscalationComponent)
		{
			Enemy->EscalationComponent->TryTriggerLOSLunge();
		}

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
				Enemy->SetActorRotation(FMath::RInterpTo(Enemy->GetActorRotation(), DesiredYaw, BrainUpdateInterval, 14.0f));
			}
			Enemy->PerformAttack(Player);
			return;
		}

		CurrentState = EBackroomsEnemyState::Chase;
		Enemy->SetMovementModeState(true, 1.0f, true);
		IssueMoveToActorIfNeeded(Player, 25.0f);
		return;
	}

	// Exact frame LOS breaks: IMMEDIATELY abort MoveToActor(Player) and go to static LastSeenLocation.
	if (CurrentState == EBackroomsEnemyState::Chase || CurrentState == EBackroomsEnemyState::Attack)
	{
		EnterInvestigateLastSeen(LastSeenLocation, true);
		return;
	}

	// InvestigateLastSeen (from LOS break) or Investigate (from static hearing stimulus)
	if (CurrentState == EBackroomsEnemyState::InvestigateLastSeen || CurrentState == EBackroomsEnemyState::Investigate)
	{
		if (bInspectingSpot)
		{
			StepSpotInspection();
			return;
		}

		const bool bUseLastSeen = (CurrentState == EBackroomsEnemyState::InvestigateLastSeen);
		const bool bHasGoal = bUseLastSeen ? bHasLastSeenGoal : bHasLastHeardGoal;
		const FVector Goal = bUseLastSeen ? LastSeenLocation : LastHeardLocation;

		Enemy->SetMovementModeState(bInvestigateUsesChaseSpeed, bInvestigateUsesChaseSpeed ? 0.92f : 1.0f, bInvestigateUsesChaseSpeed);
		const float DistToGoal = FVector::Dist2D(Enemy->GetActorLocation(), Goal);
		if (!bHasGoal || DistToGoal <= 130.0f || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			BeginSpotInspection();
		}
		return;
	}

	// Unbiased map-wide Patrol
	Enemy->SetMovementModeState(false, 1.0f, false);
	if (!bHasActivePatrolGoal || GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		ChooseNextPatrolPoint();
	}

	// Throttled stuck-detection diagnostic warning (> 2s stationary while moving).
	if (CurrentState != EBackroomsEnemyState::Attack && CurrentState != EBackroomsEnemyState::PostKillLoom && !bInspectingSpot)
	{
		const float Moved2D = FVector::Dist2D(Enemy->GetActorLocation(), LastStuckCheckLoc);
		if (Moved2D < 12.0f && Enemy->GetVelocity().Size2D() < 10.0f)
		{
			StuckTimerSeconds += BrainUpdateInterval;
			if (const UWorld* World = GetWorld())
			{
				const double Now = World->GetTimeSeconds();
				if (StuckTimerSeconds >= 2.0f && (Now - LastStuckWarnTime) >= 3.0)
				{
					LastStuckWarnTime = Now;
					UE_LOG(LogBackrooms, Warning, TEXT("Enemy stuck %.1fs -> %s"), StuckTimerSeconds, *BuildDiagnosticSnapshot(Player));
				}
			}
		}
		else
		{
			StuckTimerSeconds = 0.0f;
			LastStuckCheckLoc = Enemy->GetActorLocation();
		}
	}
}

void ABackroomsEnemyController::ChooseNextPatrolPoint()
{
	ABackroomsEnemy* Enemy = ControlledEnemy.Get();
	UWorld* World = GetWorld();
	if (!Enemy || !World)
	{
		return;
	}

	// Tier 2+: static Photo Frame Hub landmark check (never uses live player coordinates).
	if (Enemy->EscalationComponent && Enemy->EscalationComponent->ShouldIncludeHubInPatrol())
	{
		if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
		{
			FVector HubLoc;
			if (Manager->GetRegisteredHubLocation(HubLoc) && FMath::FRand() < HubPatrolChance)
			{
				CurrentPatrolGoal = ProjectToNavOrSelf(HubLoc);
				bHasActivePatrolGoal = true;
				IssueMoveToLocationIfNeeded(CurrentPatrolGoal, AcceptanceRadius + 60.0f, true);
				return;
			}
		}
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSys)
	{
		return;
	}

	// Strictly unbiased map-wide random patrol point (player-ring bias removed completely).
	FNavLocation NavLoc;
	if (NavSys->GetRandomReachablePointInRadius(Enemy->GetActorLocation(), PatrolRadius, NavLoc))
	{
		CurrentPatrolGoal = NavLoc.Location;
		bHasActivePatrolGoal = true;
		IssueMoveToLocationIfNeeded(CurrentPatrolGoal, AcceptanceRadius, true);
	}
}

FString ABackroomsEnemyController::BuildDiagnosticSnapshot(const ACharacter* Player) const
{
	const ABackroomsEnemy* Enemy = ControlledEnemy.Get();
	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	bool bNavDataValid = false;
	bool bEnemyOnNav = false;
	bool bPlayerOnNav = false;
	if (NavSys && Enemy)
	{
		const FNavAgentProperties& Props = Enemy->GetNavAgentPropertiesRef();
		const ANavigationData* NavData = NavSys->GetNavDataForProps(Props, Enemy->GetActorLocation());
		bNavDataValid = (NavData != nullptr);
		FNavLocation OutLoc;
		bEnemyOnNav = NavSys->ProjectPointToNavigation(Enemy->GetActorLocation(), OutLoc, FVector(120.0f, 120.0f, 220.0f), &Props);
		if (IsValid(Player))
		{
			bPlayerOnNav = NavSys->ProjectPointToNavigation(Player->GetActorLocation(), OutLoc, FVector(120.0f, 120.0f, 220.0f), &Props);
		}
	}

	const TCHAR* StateStr = TEXT("Unknown");
	switch (CurrentState)
	{
	case EBackroomsEnemyState::Patrol: StateStr = TEXT("Patrol"); break;
	case EBackroomsEnemyState::Investigate: StateStr = TEXT("Investigate"); break;
	case EBackroomsEnemyState::InvestigateLastSeen: StateStr = bInspectingSpot ? TEXT("InspectLastSeen") : TEXT("InvestigateLastSeen"); break;
	case EBackroomsEnemyState::Chase: StateStr = TEXT("Chase"); break;
	case EBackroomsEnemyState::Attack: StateStr = TEXT("Attack"); break;
	case EBackroomsEnemyState::PostKillLoom: StateStr = TEXT("PostKillLoom"); break;
	default: break;
	}
	const TCHAR* MoveStr = TEXT("Unknown");
	switch (GetMoveStatus())
	{
	case EPathFollowingStatus::Idle: MoveStr = TEXT("Idle"); break;
	case EPathFollowingStatus::Waiting: MoveStr = TEXT("Waiting"); break;
	case EPathFollowingStatus::Paused: MoveStr = TEXT("Paused"); break;
	case EPathFollowingStatus::Moving: MoveStr = TEXT("Moving"); break;
	default: break;
	}

	float MaxWalk = 0.0f;
	int32 MoveMode = -1;
	float CurSpeed = 0.0f;
	float Dist2D = -1.0f;
	float AngleDeg = -1.0f;
	bool bDirectLOS = false;
	if (Enemy)
	{
		CurSpeed = Enemy->GetVelocity().Size2D();
		if (const UCharacterMovementComponent* CMC = Enemy->GetCharacterMovement())
		{
			MaxWalk = CMC->MaxWalkSpeed;
			MoveMode = static_cast<int32>(CMC->MovementMode);
		}
		if (IsValid(Player))
		{
			bDirectLOS = CheckDirectLineOfSight(Player, Dist2D, AngleDeg);
		}
	}

	return FString::Printf(
		TEXT("[AI] Ctrl=1 | NavData=%d | EnemyOnNav=%d | PlayerOnNav=%d | State=%s | Move=%s | LastReq=%s | MaxWalk=%.0f | Mode=%d | Speed=%.0f | Sees=%d | DirectLOS=%d | Dist=%.0f | Angle=%.1f"),
		bNavDataValid ? 1 : 0, bEnemyOnNav ? 1 : 0, bPlayerOnNav ? 1 : 0,
		StateStr, MoveStr, *LastMoveResultStr, MaxWalk, MoveMode, CurSpeed,
		bCurrentlySeesPlayer ? 1 : 0, bDirectLOS ? 1 : 0, Dist2D, AngleDeg);
}
