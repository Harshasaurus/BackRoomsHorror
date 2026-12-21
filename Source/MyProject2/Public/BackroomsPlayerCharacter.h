#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "GameFramework/Character.h"
#include "BackroomsTypes.h"
#include "BackroomsPlayerCharacter.generated.h"

class UBackroomsInteractionHUDWidget;
class UCameraComponent;
class UCarryComponent;
class UInputAction;
class UInputMappingContext;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMeshComponent;
class USoundBase;
class UAIPerceptionStimuliSourceComponent;
class UUserWidget;

// Smooth procedural tremor pattern active whenever the enemy has line of sight on the player.
UCLASS()
class MYPROJECT2_API UBackroomsFearShakePattern : public UCameraShakePattern
{
	GENERATED_BODY()

public:
	float IntensityDeg = 0.0f;
	float FrequencyHz = 11.0f;

private:
	virtual void GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const override;
	virtual void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override;
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult) override;
	virtual bool IsFinishedImpl() const override;
	virtual void StopShakePatternImpl(const FCameraShakePatternStopParams& Params) override;

	float ElapsedTime = 0.0f;
	bool bFinished = false;
};

UCLASS()
class MYPROJECT2_API UBackroomsFearCameraShake : public UCameraShakeBase
{
	GENERATED_BODY()

public:
	UBackroomsFearCameraShake(const FObjectInitializer& ObjectInitializer);
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPlayerDefeatedSignature);

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API ABackroomsPlayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ABackroomsPlayerCharacter();

	// --- Components ---

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Components")
	TObjectPtr<UCarryComponent> CarryComponent = nullptr;

	// --- Enhanced Input ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Input")
	TObjectPtr<UInputMappingContext> BackroomsMappingContext = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Input")
	TObjectPtr<UInputAction> InteractAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Input")
	TObjectPtr<UInputAction> DropAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Input")
	TObjectPtr<UInputAction> SprintAction = nullptr;

	// --- Interaction Tuning ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Interaction", meta = (ClampMin = "50.0"))
	float InteractionDistance = 260.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Interaction", meta = (ClampMin = "0.0"))
	float InteractionTraceRadius = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Interaction", meta = (ClampMin = "0.02"))
	float InteractionTraceInterval = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Interaction")
	TEnumAsByte<ECollisionChannel> InteractionTraceChannel = ECC_Visibility;

	// --- Movement & Stamina Tuning ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Movement", meta = (ClampMin = "50.0"))
	float BaseWalkSpeed = 380.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Movement", meta = (ClampMin = "100.0"))
	float SprintSpeed = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Stamina", meta = (ClampMin = "10.0"))
	float MaxStamina = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Stamina", meta = (ClampMin = "1.0"))
	float StaminaDrainPerSecond = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Stamina", meta = (ClampMin = "1.0"))
	float StaminaRegenPerSecond = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Stamina", meta = (ClampMin = "1.0"))
	float ExhaustedRecoveryThreshold = 25.0f;

	// --- Noise / AI Hearing ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Noise", meta = (ClampMin = "100.0"))
	float BaseFootstepNoiseRange = 750.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Noise", meta = (ClampMin = "100.0"))
	float SprintNoiseRange = 1400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Noise", meta = (ClampMin = "0.1"))
	float NoiseReportInterval = 0.45f;

	// --- HUD ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|HUD")
	TSubclassOf<UBackroomsInteractionHUDWidget> InteractionHUDClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Health", meta = (ClampMin = "1.0"))
	float MaxHealth = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Health")
	bool bOneHitKill = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Lives", meta = (ClampMin = "1"))
	int32 MaxLives = 3;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|Lives")
	int32 RemainingLives = 3;

	// Full-blackout hold duration after signal cut before reconnecting at respawn point (Lives > 0).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Lives", meta = (ClampMin = "4.0"))
	float RespawnBlackoutDelay = 4.0f;

	// --- Analog Camcorder Feed, GPU Post-Process & Glitch Tuning ---

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder")
	TObjectPtr<UMaterialInterface> NoSignalPostProcessMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder")
	TObjectPtr<UMaterialInterface> VHSPostProcessMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder")
	TObjectPtr<UMaterialInterface> OldTVPostProcessMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder")
	TObjectPtr<UMaterialInterface> GlitchPostProcessMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BaseVHSWeight = 0.50f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BaseOldTVWeight = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxAmbientGlitchWeight = 0.65f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DeathGlitchWeight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BaseFilmGrainIntensity = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder", meta = (ClampMin = "0.0", ClampMax = "10.0"))
	float BaseChromaticAberration = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder", meta = (ClampMin = "2.0"))
	float MinAmbientGlitchInterval = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Camcorder", meta = (ClampMin = "4.0"))
	float MaxAmbientGlitchInterval = 28.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Health")
	TSubclassOf<UUserWidget> LoseWidgetClass;

	// Single lub-dub beat sound driven by the proximity + line-of-sight dynamic heartbeat timer (all tiers 0-4).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Audio")
	TObjectPtr<USoundBase> HeartbeatBeatSound = nullptr;

	// Brief jumpscare punch fired on the lethal 1-hit strike before the rigid dropped-camera fall.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Audio")
	TObjectPtr<USoundBase> KillScareSound = nullptr;

	// Low-pitched body/camera impact thud played when the dropped camera hits the carpet.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Audio")
	TObjectPtr<USoundBase> BodyThudSound = nullptr;

	// Short analog VHS static crackle played during ambient micro-glitches and death/respawn signal cuts.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Audio")
	TObjectPtr<USoundBase> CameraGlitchSound = nullptr;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Health")
	FOnPlayerDefeatedSignature OnPlayerDefeated;

	// --- Actions ---

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Interaction")
	void TryInteract();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Carry")
	void TryDropCarriedPiece();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Movement")
	void StartSprint();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Movement")
	void StopSprint();

	// Stack-proof debuff hooks for Phase 5 Horror Event Director.
	UFUNCTION(BlueprintCallable, Category = "Backrooms|Debuffs")
	void ApplyTemporarySlowness(float SpeedMultiplier, float DurationSeconds);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Debuffs")
	void ClearTemporarySlowness();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Debuffs")
	void ApplyStaminaFreeze(float DurationSeconds);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Debuffs")
	void ClearStaminaFreeze();

	// Smooth camera vignette overlay used by Stamina Freeze / "Heavy Air" and damage feedback.
	UFUNCTION(BlueprintCallable, Category = "Backrooms|Debuffs")
	void SetCameraVignetteTarget(float TargetIntensity, float FadeSpeed = 2.5f);

	UFUNCTION(BlueprintPure, Category = "Backrooms|Health")
	float GetCurrentHealth() const { return CurrentHealth; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Health")
	bool IsDefeated() const { return bIsDefeated; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Lives")
	int32 GetRemainingLives() const { return RemainingLives; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Lives")
	int32 GetMaxLives() const { return MaxLives; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Lives")
	bool IsDyingOrRespawning() const { return bIsDyingOrRespawning; }

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|Health")
	void OnPlayerDefeatedBP();

	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;

	UFUNCTION(Exec, Category = "Backrooms|QA")
	void Backrooms_PrintCodes();

	UFUNCTION(Exec, Category = "Backrooms|QA")
	void Backrooms_UnlockNextCage();

	// 0=GlobalLightFlicker, 1=LocalizedZoneBlackout, 2=PlayerSlowness, 3=StaminaFreeze, 4=SpatialAudioDecoy, 5=PhantomSilhouette, 6=KeypadStaticInterference
	UFUNCTION(Exec, Category = "Backrooms|QA")
	void Backrooms_TriggerEvent(int32 EventIndex);

	UFUNCTION(Exec, Category = "Backrooms|QA")
	void Backrooms_TestDamage(float Amount = 35.0f);

	UFUNCTION(Exec, Category = "Backrooms|QA")
	void Backrooms_TestStamina(float NewStaminaPercent = 0.25f);

	UFUNCTION(Exec, Category = "Backrooms|QA")
	void Backrooms_DebugAI();

	UFUNCTION(Exec, Category = "Backrooms|QA")
	void Backrooms_TestGlitch(float Duration = 0.5f, float Strength = 0.85f);

	// --- Queries ---

	UFUNCTION(BlueprintPure, Category = "Backrooms|HUD")
	UBackroomsInteractionHUDWidget* GetHUDWidget() const { return HUDWidgetInstance; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Stamina")
	float GetStaminaNormalized() const { return MaxStamina > 0.0f ? CurrentStamina / MaxStamina : 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Stamina")
	bool IsSprinting() const { return bIsSprinting && !bExhausted; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Stamina")
	bool IsStaminaFrozen() const { return bStaminaFrozen; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Debuffs")
	bool IsSlowed() const { return ActiveSlownessMultiplier < 0.999f; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Interaction")
	AActor* GetFocusedInteractable() const { return FocusedInteractable.Get(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
	void SetupPerceptionStimuli();
	void CreateInteractionHUD();
	void BindGameManagerEvents();
	void UpdateInteractionTrace();
	void UpdateStaminaAndMovement();
	void EmitMovementNoise();
	void UpdateEventCountdownHUD();
	void RemoveLegacyViewportWidgets();
	void RefreshMovementSpeed();
	void RefreshDebuffHUD();
	void StepCameraVignette();
	void UpdateFearCameraShake();
	void StopFearCameraShake();
	void StepDynamicHeartbeat();
	void StartVignetteTimerIfNeeded();
	void BeginDeathSequence(AActor* DamageCauser);
	void BeginCollapseAfterKillScare();
	void StartPhysicsCollapse(AActor* DamageCauser);
	void StepPhysicsCollapse();
	void BeginSignalCutSequence();
	void StepSignalCut();
	void BeginSignalBlackoutHold();
	void StepBlackoutStatic();
	void FinishSignalBlackoutHold();
	void CompleteRespawn();
	void BeginRespawnReconnectGlitch();
	void StepRespawnReconnect();
	void FinishRespawnReconnect();
	void SetupCamcorderPostProcessMaterials();
	void SetBlendableWeight(UMaterialInstanceDynamic* MID, float Weight01);
	void SetNoSignalState(float Amount01);
	void SetGlitchMaterialBlend(float Weight01, float SpeedVal, float SpanVal, float MoireMaxVal);
	void StepBlackoutGlitchPulse();
	void ScheduleNextAmbientGlitch();
	void TriggerAmbientGlitch();
	void TriggerGlitchBurst(float DurationSec, float PeakWeight, float PeakGrain, float PeakFringe, float SoundVolume);
	void StepGlitchBurst();
	void ApplyBaseCamcorderPP();
	void ApplyGlitchPP(float GrainIntensity, float FringeIntensity);
	void ClearCamcorderPP();
	void CleanupCollapseProxy();
	void ApplyCollapsePostProcess(float FocalDist, float Fstop, float MinFstop, float SensorWidth, float BloomIntensity, float MotionBlurAmount);
	void ClearCollapsePostProcess();
	void CloseOpenModalsForDeath();
	USkeletalMeshComponent* FindFirstPersonArmsMesh() const;
	void HandlePlayerDefeated();
	bool PerformInteractionTrace(AActor*& OutInteractable) const;

	UFUNCTION()
	void HandleCarriedPieceChanged(AActor* PieceActor, EPhotoPieceID PieceID);

	UFUNCTION()
	void HandleCarryFeedback(const FText& Message);

	UFUNCTION()
	void HandlePhotoPiecePlaced(EPhotoPieceID PieceID, int32 PlacedCount, int32 TotalCount);

	UFUNCTION()
	void HandleExitGateOpened();

	TWeakObjectPtr<UCameraComponent> CachedCamera;
	TWeakObjectPtr<USkeletalMeshComponent> CachedArmsMesh;
	TWeakObjectPtr<AActor> FocusedInteractable;
	TWeakObjectPtr<AActor> PendingCollapseCauser;

	UPROPERTY(Transient)
	TObjectPtr<UBackroomsInteractionHUDWidget> HUDWidgetInstance = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UCameraShakeBase> ActiveFearShake = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> NoSignalMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VHSMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OldTVMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlitchMID = nullptr;

	FTransform InitialSpawnTransform = FTransform::Identity;
	FVector SavedCameraRelLoc = FVector::ZeroVector;
	FRotator SavedCameraRelRot = FRotator::ZeroRotator;
	FRotator DrowsyWakeUpRelRot = FRotator::ZeroRotator;
	FVector CollapseStartLoc = FVector::ZeroVector;
	FVector CollapseSlideDir = FVector::RightVector;
	FVector CollapseImpactLoc = FVector::ZeroVector;
	FVector CollapseRestLoc = FVector::ZeroVector;
	float CollapseGroundZ = 0.0f;
	float CollapseAirDuration = 0.44f;
	float CollapseTotalDuration = 1.43f;
	float CollapseStartPitch = 0.0f;
	float CollapseStartYaw = 0.0f;
	float CollapseStartRoll = 0.0f;
	float CollapseYawDelta = 0.0f;
	float CollapseDropRoll = 26.0f;
	float CollapseDropPitch = -15.0f;
	float CollapseRestRoll = 61.0f;
	float CollapseTargetPitch = 13.0f;
	float CollapseTargetYaw = 0.0f;
	float CollapseRollSign = 1.0f;
	float CollapseCarpetFocusDist = 22.0f;
	float CollapseElapsed = 0.0f;
	float CollapseBaseBloom = 0.675f;
	bool bCollapseImpact1Played = false;
	bool bCollapseImpact2Played = false;
	float SignalCutElapsed = 0.0f;
	float ReconnectElapsed = 0.0f;
	float GlitchBurstElapsed = 0.0f;
	float GlitchBurstDuration = 0.20f;
	float GlitchBurstPeakWeight = 0.65f;
	float GlitchBurstPeakGrain = 0.40f;
	float GlitchBurstPeakFringe = 2.5f;
	bool bGlitchBurstIsAmbient = false;
	bool bBlackoutTextAlt = false;
	bool bSavedUsePawnControlRot = true;
	bool bSavedUseCtrlRotPitch = false;
	bool bSavedUseCtrlRotYaw = true;
	bool bSavedUseCtrlRotRoll = false;
	bool bSavedArmsHidden = false;
	bool bSprintHeld = false;
	bool bIsSprinting = false;
	bool bExhausted = false;
	bool bStaminaFrozen = false;
	float CurrentStamina = 100.0f;
	float ActiveSlownessMultiplier = 1.0f;
	float CurrentHealth = 100.0f;
	bool bIsDefeated = false;
	bool bIsDyingOrRespawning = false;
	float WakeUpElapsed = 0.0f;
	float CurrentVignetteIntensity = 0.0f;
	float HeavyAirVignetteIntensity = 0.0f;
	float HeartbeatVignetteIntensity = 0.0f;
	float HeartbeatVignetteFloor = 0.0f;
	float VignetteFadeSpeed = 2.5f;
	float CurrentShakeAmp = 0.0f;
	float CurrentShakeFreq = 11.0f;

	FTimerHandle InteractionTraceTimerHandle;
	FTimerHandle StaminaTimerHandle;
	FTimerHandle NoiseTimerHandle;
	FTimerHandle SlownessTimerHandle;
	FTimerHandle StaminaFreezeTimerHandle;
	FTimerHandle VignetteTimerHandle;
	FTimerHandle EventCountdownTimerHandle;
	FTimerHandle FearShakeTimerHandle;
	FTimerHandle HeartbeatTimerHandle;
	FTimerHandle DeathSequenceTimerHandle;
	FTimerHandle CollapseUpdateTimerHandle;
	FTimerHandle ReconnectGlitchTimerHandle;
	FTimerHandle AmbientGlitchTimerHandle;
	FTimerHandle GlitchEffectTimerHandle;
	FTimerHandle BlackoutStaticTimerHandle;
	FTimerHandle BlackoutGlitchTimerHandle;
};
