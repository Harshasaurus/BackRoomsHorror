#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BackroomsTypes.h"
#include "HorrorEventDirector.generated.h"

class APhantomSilhouette;
class USoundAttenuation;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHorrorEventTriggeredSignature, EHorrorEventType, EventType);

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API AHorrorEventDirector : public AActor
{
	GENERATED_BODY()

public:
	AHorrorEventDirector();

	// --- Scheduler & Fairness Guardrail ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director")
	bool bAutoStartOnBeginPlay = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director", meta = (ClampMin = "5.0"))
	float MinEventInterval = 18.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director", meta = (ClampMin = "5.0"))
	float MaxEventInterval = 35.0f;

	// Scales event intervals faster as Threat Tier rises (indexed 0..4).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director")
	TArray<float> TierIntervalMultipliers;

	// Mandatory fairness check: cancels/rerolls Slowness & Stamina Freeze when monster is closer than this.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Fairness", meta = (ClampMin = "300.0"))
	float MinSafeDebuffDistance = 1100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director")
	TArray<FHorrorEventWeight> EventWeights;

	// --- Event Tuning ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Lights", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float GlobalFlickerLightFraction = 0.50f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Lights", meta = (ClampMin = "500.0"))
	float BlackoutRadiusMin = 1500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Lights", meta = (ClampMin = "500.0"))
	float BlackoutRadiusMax = 2500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Debuffs", meta = (ClampMin = "0.3", ClampMax = "0.9"))
	float SlownessMultiplierMin = 0.60f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Debuffs", meta = (ClampMin = "0.3", ClampMax = "0.9"))
	float SlownessMultiplierMax = 0.70f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Debuffs", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeavyAirVignetteIntensity = 0.92f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Phantom")
	TSubclassOf<APhantomSilhouette> PhantomSilhouetteClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Phantom", meta = (ClampMin = "500.0"))
	float PhantomSpawnMinDistance = 1200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Phantom", meta = (ClampMin = "500.0"))
	float PhantomSpawnMaxDistance = 2500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Decoy", meta = (ClampMin = "300.0"))
	float DecoyMinDistance = 800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Decoy", meta = (ClampMin = "300.0"))
	float DecoyMaxDistance = 1800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Keypad", meta = (ClampMin = "0.5"))
	float KeypadStaticDuration = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Keypad", meta = (ClampMin = "1.0"))
	float KeypadPendingWindowSeconds = 10.0f;

	// --- Audio Slots ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Audio")
	TObjectPtr<USoundBase> LightFlickerBuzzSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Audio")
	TObjectPtr<USoundBase> BlackoutSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Audio")
	TObjectPtr<USoundBase> SlownessSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Audio")
	TObjectPtr<USoundBase> HeavyBreathingSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Audio")
	TObjectPtr<USoundBase> KeypadStaticSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Audio")
	TArray<TObjectPtr<USoundBase>> AudioDecoySounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Director|Audio")
	TObjectPtr<USoundAttenuation> DecoyAttenuation = nullptr;

	// --- Delegates ---

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Director|Events")
	FOnHorrorEventTriggeredSignature OnHorrorEventTriggered;

	// --- Control / QA API ---

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Director")
	void StartDirector();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Director")
	void StopDirector();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Director")
	void TriggerRandomEvent();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Director")
	bool TriggerEventByType(EHorrorEventType EventType);

	UFUNCTION(BlueprintPure, Category = "Backrooms|Director")
	float GetTimeUntilNextEvent() const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Director")
	bool IsEventCurrentlyActive() const;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Director")
	FText GetActiveEventDisplayName() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void EnsureDefaultWeights();
	void ScheduleNextEvent();

	UFUNCTION()
	void HandleThreatTierChanged(int32 NewTier, int32 PreviousTier);

	EHorrorEventType ChooseWeightedEvent();
	bool IsMonsterTooCloseForDebuff(float& OutDistance) const;
	void RerollToAtmosphericEvent();

	// 7 Event Handlers
	void ExecuteGlobalLightFlicker();
	void StepGlobalLightFlicker();
	void EndGlobalLightFlicker();

	void ExecuteLocalizedZoneBlackout();
	void FlickerBackZoneBlackout();
	void EndLocalizedZoneBlackout();

	void ExecutePlayerSlowness();
	void ExecuteStaminaFreeze();
	void EndHeavyAirVignette();

	void ExecuteSpatialAudioDecoy();
	bool ExecutePhantomSilhouette();
	void ExecuteKeypadStaticInterference();
	void PollPendingKeypadStatic();
	void StartActiveEventBanner(EHorrorEventType EventType, float DurationSeconds);
	void ClearActiveEventBanner();

	bool bDirectorActive = false;
	int32 CurrentThreatTier = 0;
	EHorrorEventType LastTriggeredEvent = EHorrorEventType::None;
	EHorrorEventType ActiveEventType = EHorrorEventType::None;
	TMap<EHorrorEventType, double> EventNextReadyTime;

	// Active flicker state
	TArray<int32> FlickerLightIndices;
	float FlickerTimeRemaining = 0.0f;

	// Active blackout state
	TArray<int32> BlackoutLightIndices;
	bool bBlackoutPulseHigh = false;
	int32 BlackoutPulseTicksRemaining = 0;

	// Pending keypad static window
	float KeypadPendingTimeRemaining = 0.0f;

	FTimerHandle NextEventTimerHandle;
	FTimerHandle FlickerTickTimerHandle;
	FTimerHandle BlackoutEndTimerHandle;
	FTimerHandle BlackoutRestorePulseTimerHandle;
	FTimerHandle HeavyAirEndTimerHandle;
	FTimerHandle KeypadPollTimerHandle;
	FTimerHandle ActiveEventBannerTimerHandle;
};
