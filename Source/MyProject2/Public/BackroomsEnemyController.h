#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "BackroomsTypes.h"
#include "BackroomsEnemyController.generated.h"

class ABackroomsEnemy;
class ACharacter;
class UAIPerceptionComponent;
class UAISenseConfig_Hearing;
class UAISenseConfig_Sight;
class UBehaviorTree;

UENUM(BlueprintType)
enum class EBackroomsEnemyState : uint8
{
	Patrol				UMETA(DisplayName = "Patrol"),
	Investigate			UMETA(DisplayName = "Investigate"),
	InvestigateLastSeen	UMETA(DisplayName = "Investigate Last Seen"),
	Chase				UMETA(DisplayName = "Chase"),
	Attack				UMETA(DisplayName = "Attack"),
	PostKillLoom		UMETA(DisplayName = "Post-Kill Loom")
};

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API ABackroomsEnemyController : public AAIController
{
	GENERATED_BODY()

public:
	ABackroomsEnemyController();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|AI")
	TObjectPtr<UAIPerceptionComponent> AIPerceptionComp = nullptr;

	// Defaults to C++ state machine (bypasses legacy broken BTTask_ChasePlayer).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI")
	bool bUseBehaviorTree = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI", meta = (EditCondition = "bUseBehaviorTree"))
	TObjectPtr<UBehaviorTree> OptionalBehaviorTree = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Patrol", meta = (ClampMin = "200.0"))
	float PatrolRadius = 3200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Patrol", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HubPatrolChance = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Patrol", meta = (ClampMin = "0.5"))
	float AcceptanceRadius = 85.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Investigate", meta = (ClampMin = "1.0"))
	float SpotInspectionMinSeconds = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Investigate", meta = (ClampMin = "1.0"))
	float SpotInspectionMaxSeconds = 3.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Investigate", meta = (ClampMin = "10.0", ClampMax = "120.0"))
	float SpotInspectionYawAmplitudeDeg = 55.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Brain", meta = (ClampMin = "0.04"))
	float BrainUpdateInterval = 0.08f;

	UFUNCTION(BlueprintPure, Category = "Backrooms|AI")
	EBackroomsEnemyState GetEnemyState() const { return CurrentState; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|AI")
	bool IsActivelySeeingPlayer() const { return bCurrentlySeesPlayer; }

	// Authoritative 2-point ECC_Visibility line-of-sight check (eyes -> head +60 Z / chest +10 Z).
	// Never passes through walls regardless of proximity or stale AIPerception sight age.
	UFUNCTION(BlueprintPure, Category = "Backrooms|AI")
	bool CheckDirectLineOfSight(const ACharacter* Player, float& OutDist2D, float& OutAngleDeg) const;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|AI")
	void UpdatePerceptionConfig(const FMonsterTierConfig& Config);

	// Clears chase/attack/perception state after a player respawn so the monster resumes patrol cleanly.
	UFUNCTION(BlueprintCallable, Category = "Backrooms|AI")
	void ResetForPlayerRespawn();

	// Freezes the monster in place in Idle looming over the fallen victim until blackout respawn releases it.
	UFUNCTION(BlueprintCallable, Category = "Backrooms|AI")
	void EnterPostKillStand(const FVector& VictimLocation);

	// Freezes/releases the monster completely during Start Menu or Win screen (no patrol, sight, chase, or attack).
	UFUNCTION(BlueprintCallable, Category = "Backrooms|AI")
	void SetMenuFrozen(bool bFrozen);

	UFUNCTION(BlueprintPure, Category = "Backrooms|AI")
	bool IsMenuFrozen() const { return bMenuFrozen; }

	// Full runtime diagnostic string (safe in PIE and packaged builds).
	UFUNCTION(BlueprintPure, Category = "Backrooms|AI")
	FString BuildDiagnosticSnapshot(const ACharacter* Player) const;

protected:
	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	UFUNCTION()
	void HandleTierEscalated(int32 NewTier, const FMonsterTierConfig& Config);

	void StartBrainTimerIfNeeded();
	void UpdateAIBrain();
	void EnterInvestigateLastSeen(const FVector& StaticLocation, bool bUseChaseSpeed);
	void BeginSpotInspection();
	void StepSpotInspection();
	void ChooseNextPatrolPoint();
	FVector ProjectToNavOrSelf(const FVector& WorldLoc) const;
	void IssueMoveToActorIfNeeded(AActor* Target, float AcceptRadius);
	void IssueMoveToLocationIfNeeded(const FVector& Goal, float AcceptRadius, bool bForce = false);

	UPROPERTY(Transient)
	TObjectPtr<UAISenseConfig_Sight> SightConfig = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig = nullptr;

	TWeakObjectPtr<ABackroomsEnemy> ControlledEnemy;
	TWeakObjectPtr<AActor> ActiveChaseMoveTarget;

	EBackroomsEnemyState CurrentState = EBackroomsEnemyState::Patrol;
	FVector LastSeenLocation = FVector::ZeroVector;
	FVector LastHeardLocation = FVector::ZeroVector;
	FVector CurrentPatrolGoal = FVector::ZeroVector;
	FVector ActiveLocationMoveGoal = FVector(BIG_NUMBER);
	FVector PostKillVictimLocation = FVector::ZeroVector;

	bool bCurrentlySeesPlayer = false;
	bool bMenuFrozen = false;
	bool bHasLastSeenGoal = false;
	bool bHasLastHeardGoal = false;
	bool bHasActivePatrolGoal = false;
	bool bInspectingSpot = false;
	bool bInvestigateUsesChaseSpeed = false;

	float InspectionElapsed = 0.0f;
	float InspectionDuration = 3.0f;
	float InspectionBaseYaw = 0.0f;

	float StuckTimerSeconds = 0.0f;
	double LastStuckWarnTime = -10.0;
	FVector LastStuckCheckLoc = FVector::ZeroVector;
	FString LastMoveResultStr = TEXT("None");

	FTimerHandle BrainTimerHandle;
};
