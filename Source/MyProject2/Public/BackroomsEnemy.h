#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BackroomsTypes.h"
#include "BackroomsEnemy.generated.h"

class UAudioComponent;
class UMonsterEscalationComponent;
class USoundAttenuation;
class USoundBase;

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API ABackroomsEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	ABackroomsEnemy();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Enemy")
	TObjectPtr<UMonsterEscalationComponent> EscalationComponent = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Enemy|Audio")
	TObjectPtr<UAudioComponent> VocalLoopAudio = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Enemy|Audio")
	TObjectPtr<UAudioComponent> HeartbeatAudio = nullptr;

	// Predatory speeds vs. player (walk=380, sprint=600) so Tiers 0..4 stay relentless yet escapable via corner breaks.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Movement", meta = (ClampMin = "50.0"))
	float BasePatrolSpeed = 340.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Movement", meta = (ClampMin = "100.0"))
	float BaseChaseSpeed = 535.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Combat", meta = (ClampMin = "50.0"))
	float AttackRange = 145.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Combat", meta = (ClampMin = "0.2"))
	float AttackCooldown = 1.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Combat", meta = (ClampMin = "0.0"))
	float AttackDamage = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Audio", meta = (ClampMin = "100.0"))
	float HeartbeatProximityRadius = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Terror", meta = (ClampMin = "100.0"))
	float LightFlickerAuraRadius = 750.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Audio")
	TObjectPtr<USoundBase> LungeCueSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Audio")
	TObjectPtr<USoundBase> VocalLoopSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Audio")
	TObjectPtr<USoundBase> HeartbeatSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Audio")
	TObjectPtr<USoundBase> FootstepSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Audio")
	TObjectPtr<USoundAttenuation> FootstepAttenuation = nullptr;

	// Optional per-tier vocal override cues (indexed 0..4).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Enemy|Audio")
	TArray<TObjectPtr<USoundBase>> TierVocalOverrides;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Enemy")
	void SetChaseState(bool bChasing);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Enemy")
	void SetMovementModeState(bool bChasing, float SpeedScale = 1.0f, bool bFlickerAuraActive = false);

	UFUNCTION(BlueprintPure, Category = "Backrooms|Enemy")
	bool IsActivelySeeingPlayer() const;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Enemy")
	void RefreshMoveSpeed();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Enemy")
	bool PerformAttack(AActor* Target);

	UFUNCTION(BlueprintPure, Category = "Backrooms|Enemy")
	bool IsLunging() const { return bIsLunging; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Enemy")
	FTransform GetInitialSpawnTransform() const { return InitialSpawnTransform; }

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Enemy")
	void ResetAttackAndLungeState();

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|Enemy")
	void OnAttackPlayerBP(AActor* Target);

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|Enemy")
	void OnTierVisualsUpdatedBP(int32 NewTier, const FMonsterTierConfig& Config);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleTierEscalated(int32 NewTier, const FMonsterTierConfig& Config);

	UFUNCTION()
	void HandleLOSLunge(float DurationSeconds);

	void EndLunge();
	void ResetAttackCooldown();
	void ApplyTightMovementTuning();
	void UpdateVocalAudioForState();
	void StepMonsterFootstep();
	void StepLightFlickerAura();
	void ClearLightFlickerAura();

	bool bIsChasing = false;
	bool bIsLunging = false;
	bool bAttackOnCooldown = false;
	bool bFlickerAuraEnabled = false;
	float ActiveStateSpeedScale = 1.0f;
	float ActiveLungeSpeedMultiplier = 1.0f;
	FTransform InitialSpawnTransform = FTransform::Identity;
	TSet<int32> ActiveFlickerLightIndices;

	FTimerHandle LungeTimerHandle;
	FTimerHandle AttackCooldownTimerHandle;
	FTimerHandle FootstepTimerHandle;
	FTimerHandle FlickerAuraTimerHandle;
};
