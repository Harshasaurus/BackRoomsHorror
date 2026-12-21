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
	PredictiveSearch	UMETA(DisplayName = "Predictive Search"),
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
	float PatrolRadius = 1800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Patrol", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HubPatrolChance = 0.40f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Patrol", meta = (ClampMin = "0.5"))
	float AcceptanceRadius = 85.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Chase", meta = (ClampMin = "0.5"))
	float LoseSightGraceSeconds = 1.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Chase", meta = (ClampMin = "100.0"))
	float PredictiveOvershootDistance = 450.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|AI|Brain", meta = (ClampMin = "0.04"))
	float BrainUpdateInterval = 0.08f;

	UFUNCTION(BlueprintPure, Category = "Backrooms|AI")
	EBackroomsEnemyState GetEnemyState() const { return CurrentState; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|AI")
	bool IsActivelySeeingPlayer() const { return bCurrentlySeesPlayer; }

	// Authoritative 2-point visibility check (head + chest) with 360 deg close-proximity awareness (280 cm).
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

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	UFUNCTION()
	void HandleTierEscalated(int32 NewTier, const FMonsterTierConfig& Config);

	UFUNCTION()
	void HandleSoftZonePing(FVector PingLocation);

	void UpdateAIBrain();
	void ChooseNextPatrolPoint();
	void BeginPredictiveSearch(const FVector& Origin, const FVector& LastVel);
	void AdvancePredictiveSearch();
	void IssueMoveToActorIfNeeded(AActor* Target, float AcceptRadius);
	void IssueMoveToLocationIfNeeded(const FVector& Goal, float AcceptRadius, bool bForce = false);
	bool IsValidNavTarget(const FVector& Loc) const;

	UPROPERTY(Transient)
	TObjectPtr<UAISenseConfig_Sight> SightConfig = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig = nullptr;

	TWeakObjectPtr<ABackroomsEnemy> ControlledEnemy;
	TWeakObjectPtr<AActor> ChasedPlayer;
	TWeakObjectPtr<AActor> ActiveChaseMoveTarget;

	EBackroomsEnemyState CurrentState = EBackroomsEnemyState::Patrol;
	FVector LastKnownTargetLocation = FVector::ZeroVector;
	FVector LastKnownPlayerVelocity = FVector::ZeroVector;
	FVector InvestigateLocation = FVector::ZeroVector;
	FVector CurrentPatrolGoal = FVector::ZeroVector;
	FVector ActiveLocationMoveGoal = FVector(BIG_NUMBER);
	FVector PostKillVictimLocation = FVector::ZeroVector;
	TArray<FVector> PredictiveSearchQueue;
	bool bPerceptionSeesPlayer = false;
	bool bCurrentlySeesPlayer = false;
	bool bHasInvestigateGoal = false;
	bool bHasActivePatrolGoal = false;
	float TimeSinceLastSight = 0.0f;
	int32 PatrolLegCounter = 0;
	double PostRespawnGraceUntilTime = 0.0;

	FTimerHandle BrainTimerHandle;
};
