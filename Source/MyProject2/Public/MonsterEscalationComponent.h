#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BackroomsTypes.h"
#include "MonsterEscalationComponent.generated.h"

class UAudioComponent;
class UMaterialInterface;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTierEscalatedSignature, int32, NewTier, const FMonsterTierConfig&, Config);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLOSLungeSignature, float, DurationSeconds);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSoftZonePingSignature, FVector, PingLocation);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnAmbientAtmosphereSignature, float, AmbientHumMultiplier, float, VocalPitchMultiplier, float, DistortionParam);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEmergencyLightingSignature);

UCLASS(ClassGroup = (Backrooms), Blueprintable, BlueprintType, meta = (BlueprintSpawnableComponent))
class MYPROJECT2_API UMonsterEscalationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMonsterEscalationComponent();

	// Editable Tier 0..4 configs — zero recompile tuning.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Escalation")
	TArray<FMonsterTierConfig> TierConfigs;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Escalation|Environment")
	TObjectPtr<UMaterialInterface> RedEmergencyMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Escalation|Environment", meta = (ClampMin = "1", ClampMax = "6"))
	int32 EmergencyLightStride = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Escalation|Audio")
	TObjectPtr<USoundBase> EmergencyAlarmSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Escalation|Audio", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float EmergencyAlarmVolume = 0.4f;

	// --- Delegates ---

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Escalation|Events")
	FOnTierEscalatedSignature OnTierEscalated;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Escalation|Events")
	FOnLOSLungeSignature OnLOSLungeTriggered;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Escalation|Events")
	FOnSoftZonePingSignature OnSoftZonePing;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Escalation|Events")
	FOnAmbientAtmosphereSignature OnAmbientAtmosphereUpdated;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Escalation|Events")
	FOnEmergencyLightingSignature OnEmergencyLightingActivated;

	// --- Queries & Control ---

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Escalation")
	void ApplyTier(int32 NewTier);

	UFUNCTION(BlueprintPure, Category = "Backrooms|Escalation")
	int32 GetCurrentTier() const { return CurrentTier; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Escalation")
	const FMonsterTierConfig& GetCurrentTierConfig() const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Escalation")
	bool ShouldIncludeHubInPatrol() const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Escalation|Lunge")
	bool CanTriggerLOSLunge() const;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Escalation|Lunge")
	bool TryTriggerLOSLunge();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void EnsureDefaultTierConfigs();

	UFUNCTION()
	void HandleCageUnlocked(ECageID CageID, int32 UnlockedCageCount);

	void ActivateRedEmergencyLighting();
	void StepEmergencyFlicker();
	void ResetLungeCooldown();
	void ScheduleNextSoftZonePing();
	void FireSoftZonePing();

	int32 CurrentTier = 0;
	bool bHallwayDegraded = false;
	bool bEmergencyActive = false;
	bool bLungeOnCooldown = false;
	bool bEmergencyPulseHigh = false;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> AlarmAudioComp = nullptr;

	FMonsterTierConfig FallbackConfig;

	FTimerHandle LungeCooldownTimerHandle;
	FTimerHandle SoftPingTimerHandle;
	FTimerHandle EmergencyFlickerTimerHandle;
};
