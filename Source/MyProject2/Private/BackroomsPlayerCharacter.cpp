#include "BackroomsPlayerCharacter.h"
#include "BackroomsEnemy.h"
#include "BackroomsEnemyController.h"
#include "BackroomsGameManager.h"
#include "BackroomsInteractionHUDWidget.h"
#include "CarryComponent.h"
#include "HintActor.h"
#include "HorrorEventDirector.h"
#include "InteractableInterface.h"
#include "KeypadWidget.h"
#include "LockedCage.h"
#include "MyProject2.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Navigation/PathFollowingComponent.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "TimerManager.h"

namespace
{
	constexpr float StaminaUpdateInterval = 0.05f;
	constexpr float MinMoveSpeedForNoise = 25.0f;
	constexpr float KillScarePunchDuration = 0.10f;
	constexpr float CollapseStepInterval = 0.016f;
	constexpr float CollapseGravity = 1450.0f;
	constexpr float CollapseRestEyeHeight = 11.5f;
	constexpr float CollapseBounceDuration = 0.16f;
	constexpr float CollapseRockDuration = 0.18f;
	constexpr float CollapseLoomHoldDuration = 0.65f;
	constexpr float SignalCutDuration = 0.55f;
	constexpr float FinalDeathHoldBlackDuration = 0.60f;
	constexpr float ReconnectGlitchDuration = 0.95f;
	constexpr float GlitchStepInterval = 0.03f;
	constexpr float AntiSpawnCampRadius = 2500.0f;
	constexpr float FearShakeInterval = 0.025f;
	constexpr float HeartbeatMaxRange = 2200.0f;
}

void UBackroomsFearShakePattern::GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const
{
	OutInfo.Duration = FCameraShakeDuration::Infinite();
	OutInfo.BlendIn = 0.08f;
	OutInfo.BlendOut = 0.35f;
}

void UBackroomsFearShakePattern::StartShakePatternImpl(const FCameraShakePatternStartParams& /*Params*/)
{
	bFinished = false;
	ElapsedTime = 0.0f;
}

void UBackroomsFearShakePattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult)
{
	ElapsedTime += Params.DeltaTime;
	const float W = FrequencyHz * TWO_PI;
	const float Pitch = (FMath::Sin(ElapsedTime * W) * 0.65f + FMath::Sin(ElapsedTime * W * 1.73f + 0.8f) * 0.35f) * IntensityDeg;
	const float Roll = (FMath::Sin(ElapsedTime * W * 0.91f + 1.9f) * 0.70f + FMath::Sin(ElapsedTime * W * 2.11f + 0.3f) * 0.30f) * IntensityDeg * 1.15f;
	const float Yaw = (FMath::Sin(ElapsedTime * W * 0.67f + 2.7f) * 0.50f + FMath::Sin(ElapsedTime * W * 1.49f + 1.1f) * 0.50f) * IntensityDeg * 0.45f;
	OutResult.Rotation = FRotator(Pitch, Yaw, Roll);
	OutResult.Location = FVector(0.0f, Roll * 0.35f, Pitch * 0.35f);
}

bool UBackroomsFearShakePattern::IsFinishedImpl() const
{
	return bFinished;
}

void UBackroomsFearShakePattern::StopShakePatternImpl(const FCameraShakePatternStopParams& /*Params*/)
{
	bFinished = true;
}

UBackroomsFearCameraShake::UBackroomsFearCameraShake(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bSingleInstance = true;
	SetRootShakePattern(ObjectInitializer.CreateDefaultSubobject<UBackroomsFearShakePattern>(this, TEXT("FearShakePattern")));
}

ABackroomsPlayerCharacter::ABackroomsPlayerCharacter()
{
	// Keep actor Tick off; interaction, stamina, and noise use lightweight timers.
	PrimaryActorTick.bCanEverTick = false;

	CarryComponent = CreateDefaultSubobject<UCarryComponent>(TEXT("CarryComponent"));
	InteractionHUDClass = UBackroomsInteractionHUDWidget::StaticClass();

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->MaxWalkSpeed = BaseWalkSpeed;
	}
}

void ABackroomsPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	MaxLives = FMath::Max(1, MaxLives);
	MaxHealth = FMath::Max(1.0f, MaxHealth);
	CurrentStamina = MaxStamina;
	CurrentHealth = MaxHealth;
	RemainingLives = MaxLives;
	bIsDefeated = false;
	bIsDyingOrRespawning = false;
	ActiveSlownessMultiplier = 1.0f;
	CurrentVignetteIntensity = 0.0f;
	HeavyAirVignetteIntensity = 0.0f;
	HeartbeatVignetteIntensity = 0.0f;
	HeartbeatVignetteFloor = 0.0f;
	CurrentShakeAmp = 0.0f;
	CurrentShakeFreq = 11.0f;
	bStaminaFrozen = false;
	bExhausted = false;
	bIsSprinting = false;
	InitialSpawnTransform = GetActorTransform();
	bSavedUseCtrlRotPitch = bUseControllerRotationPitch;
	bSavedUseCtrlRotYaw = bUseControllerRotationYaw;
	bSavedUseCtrlRotRoll = bUseControllerRotationRoll;

	CachedCamera = FindComponentByClass<UCameraComponent>();
	if (CachedCamera.IsValid())
	{
		SavedCameraRelLoc = CachedCamera->GetRelativeLocation();
		SavedCameraRelRot = CachedCamera->GetRelativeRotation();
		bSavedUsePawnControlRot = CachedCamera->bUsePawnControlRotation;
		SetupCamcorderPostProcessMaterials();
		ApplyBaseCamcorderPP();
	}
	CachedArmsMesh = FindFirstPersonArmsMesh();
	SetupPerceptionStimuli();

	if (CarryComponent)
	{
		CarryComponent->OnCarriedPieceChanged.AddDynamic(this, &ABackroomsPlayerCharacter::HandleCarriedPieceChanged);
		CarryComponent->OnCarryFeedback.AddDynamic(this, &ABackroomsPlayerCharacter::HandleCarryFeedback);
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (BackroomsMappingContext && PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = PC->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				Subsystem->AddMappingContext(BackroomsMappingContext, 1);
			}
		}
	}

	CreateInteractionHUD();
	BindGameManagerEvents();
	RefreshMovementSpeed();

	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.SetTimer(InteractionTraceTimerHandle, this, &ABackroomsPlayerCharacter::UpdateInteractionTrace, InteractionTraceInterval, true);
		TM.SetTimer(StaminaTimerHandle, this, &ABackroomsPlayerCharacter::UpdateStaminaAndMovement, StaminaUpdateInterval, true);
		TM.SetTimer(NoiseTimerHandle, this, &ABackroomsPlayerCharacter::EmitMovementNoise, NoiseReportInterval, true);
		TM.SetTimer(EventCountdownTimerHandle, this, &ABackroomsPlayerCharacter::UpdateEventCountdownHUD, 0.20f, true);
		TM.SetTimer(FearShakeTimerHandle, this, &ABackroomsPlayerCharacter::UpdateFearCameraShake, FearShakeInterval, true);
		TM.SetTimer(HeartbeatTimerHandle, this, &ABackroomsPlayerCharacter::StepDynamicHeartbeat, 0.25f, false);
		// One-shot cleanup for legacy Blueprint widgets (e.g., HealthBar_C spawned by BP_FirstPersonCharacter ReceiveBeginPlay).
		TM.SetTimerForNextTick(this, &ABackroomsPlayerCharacter::RemoveLegacyViewportWidgets);
	}
	ScheduleNextAmbientGlitch();
	UpdateEventCountdownHUD();
}

void ABackroomsPlayerCharacter::RemoveLegacyViewportWidgets()
{
	// Guard against legacy Level BP / Character BP widgets (HealthBar_C, PlayerInGameHUD_C, or unauthorized LOSE_C).
	if (RemainingLives > 0 && !bIsDefeated && UGameplayStatics::IsGamePaused(this))
	{
		UGameplayStatics::SetGamePaused(this, false);
		UE_LOG(LogBackrooms, Warning, TEXT("Unpaused unauthorized legacy pause while RemainingLives=%d"), RemainingLives);
	}

	TArray<UUserWidget*> AllWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, AllWidgets, UUserWidget::StaticClass(), true);
	for (UUserWidget* Widget : AllWidgets)
	{
		if (!IsValid(Widget) || Widget == HUDWidgetInstance)
		{
			continue;
		}
		const FString ClassName = Widget->GetClass() ? Widget->GetClass()->GetName() : FString();
		if (ClassName == TEXT("HealthBar_C") || ClassName == TEXT("PlayerInGameHUD_C") || ClassName == TEXT("LOSE_C"))
		{
			Widget->RemoveFromParent();
			UE_LOG(LogBackrooms, Warning, TEXT("Removed unauthorized legacy HUD/end-game widget: %s (Lives=%d/%d)"),
				*ClassName, RemainingLives, MaxLives);
		}
	}
}

void ABackroomsPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(InteractionTraceTimerHandle);
		TM.ClearTimer(StaminaTimerHandle);
		TM.ClearTimer(NoiseTimerHandle);
		TM.ClearTimer(SlownessTimerHandle);
		TM.ClearTimer(StaminaFreezeTimerHandle);
		TM.ClearTimer(VignetteTimerHandle);
		TM.ClearTimer(EventCountdownTimerHandle);
		TM.ClearTimer(FearShakeTimerHandle);
		TM.ClearTimer(HeartbeatTimerHandle);
		TM.ClearTimer(DeathSequenceTimerHandle);
		TM.ClearTimer(CollapseUpdateTimerHandle);
		TM.ClearTimer(ReconnectGlitchTimerHandle);
		TM.ClearTimer(AmbientGlitchTimerHandle);
		TM.ClearTimer(GlitchEffectTimerHandle);
		TM.ClearTimer(BlackoutStaticTimerHandle);
		TM.ClearTimer(BlackoutGlitchTimerHandle);
	}

	StopFearCameraShake();
	CleanupCollapseProxy();
	SetNoSignalState(0.0f);
	SetBlendableWeight(VHSMID, BaseVHSWeight);
	SetBlendableWeight(OldTVMID, BaseOldTVWeight);
	SetGlitchMaterialBlend(0.0f, 0.25f, 0.85f, 0.08f);
	ClearCollapsePostProcess();
	ClearCamcorderPP();

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->RemoveFromParent();
		HUDWidgetInstance = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void ABackroomsPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (InteractAction)
		{
			EIC->BindAction(InteractAction, ETriggerEvent::Started, this, &ABackroomsPlayerCharacter::TryInteract);
		}
		if (DropAction)
		{
			EIC->BindAction(DropAction, ETriggerEvent::Started, this, &ABackroomsPlayerCharacter::TryDropCarriedPiece);
		}
		if (SprintAction)
		{
			EIC->BindAction(SprintAction, ETriggerEvent::Started, this, &ABackroomsPlayerCharacter::StartSprint);
			EIC->BindAction(SprintAction, ETriggerEvent::Completed, this, &ABackroomsPlayerCharacter::StopSprint);
			EIC->BindAction(SprintAction, ETriggerEvent::Canceled, this, &ABackroomsPlayerCharacter::StopSprint);
		}
	}
}

void ABackroomsPlayerCharacter::SetupPerceptionStimuli()
{
	UAIPerceptionStimuliSourceComponent* Stimuli = FindComponentByClass<UAIPerceptionStimuliSourceComponent>();
	if (!Stimuli)
	{
		// Ensure player is always registered for Sight/Hearing even if Blueprint lacks the component.
		Stimuli = NewObject<UAIPerceptionStimuliSourceComponent>(this, TEXT("BackroomsPerceptionStimuliSource"));
		if (Stimuli)
		{
			Stimuli->RegisterComponent();
		}
	}

	if (!Stimuli)
	{
		return;
	}

	Stimuli->RegisterForSense(UAISense_Sight::StaticClass());
	Stimuli->RegisterForSense(UAISense_Hearing::StaticClass());
	Stimuli->RegisterWithPerceptionSystem();
}

void ABackroomsPlayerCharacter::CreateInteractionHUD()
{
	if (!IsLocallyControlled())
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	TSubclassOf<UBackroomsInteractionHUDWidget> WidgetCls = InteractionHUDClass
		? InteractionHUDClass
		: TSubclassOf<UBackroomsInteractionHUDWidget>(UBackroomsInteractionHUDWidget::StaticClass());

	HUDWidgetInstance = CreateWidget<UBackroomsInteractionHUDWidget>(PC, WidgetCls);
	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->AddToViewport(10);
		HUDWidgetInstance->HideGameOverScreen();
		HUDWidgetInstance->SetHeldPiece(CarryComponent ? CarryComponent->GetCarriedPieceID() : EPhotoPieceID::None);
		HUDWidgetInstance->UpdateStamina(GetStaminaNormalized(), bExhausted, bStaminaFrozen);
		HUDWidgetInstance->UpdateHealth(MaxHealth > 0.0f ? CurrentHealth / MaxHealth : 1.0f);
		HUDWidgetInstance->UpdateLives(RemainingLives, MaxLives);
	}
}

void ABackroomsPlayerCharacter::BindGameManagerEvents()
{
	ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	if (!Manager)
	{
		return;
	}

	Manager->OnPhotoPiecePlaced.AddDynamic(this, &ABackroomsPlayerCharacter::HandlePhotoPiecePlaced);
	Manager->OnExitGateOpened.AddDynamic(this, &ABackroomsPlayerCharacter::HandleExitGateOpened);

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->UpdateObjectiveProgress(
			Manager->GetPlacedPieceCount(),
			Manager->GetTotalRequiredPieces(),
			Manager->IsExitGateOpen());
	}
}

bool ABackroomsPlayerCharacter::PerformInteractionTrace(AActor*& OutInteractable) const
{
	OutInteractable = nullptr;

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FVector Start = GetActorLocation();
	FRotator ViewRot = GetActorRotation();
	if (CachedCamera.IsValid())
	{
		Start = CachedCamera->GetComponentLocation();
		ViewRot = CachedCamera->GetComponentRotation();
	}
	else if (const AController* Ctrl = GetController())
	{
		Ctrl->GetPlayerViewPoint(Start, ViewRot);
	}

	const FVector End = Start + ViewRot.Vector() * InteractionDistance;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BackroomsInteractTrace), false, this);
	if (CarryComponent && CarryComponent->GetCarriedPieceActor())
	{
		Params.AddIgnoredActor(CarryComponent->GetCarriedPieceActor());
	}

	FHitResult Hit;
	bool bHit = false;
	if (InteractionTraceRadius > 0.0f)
	{
		bHit = World->SweepSingleByChannel(
			Hit, Start, End, FQuat::Identity, InteractionTraceChannel,
			FCollisionShape::MakeSphere(InteractionTraceRadius), Params);
	}
	else
	{
		bHit = World->LineTraceSingleByChannel(Hit, Start, End, InteractionTraceChannel, Params);
	}

	if (!bHit)
	{
		return false;
	}

	AActor* HitActor = Hit.GetActor();
	if (IsValid(HitActor) && HitActor->GetClass()->ImplementsInterface(UInteractableInterface::StaticClass()))
	{
		OutInteractable = HitActor;
		return true;
	}

	return false;
}

void ABackroomsPlayerCharacter::UpdateInteractionTrace()
{
	AActor* NewTarget = nullptr;
	PerformInteractionTrace(NewTarget);
	FocusedInteractable = NewTarget;

	if (!HUDWidgetInstance)
	{
		return;
	}

	if (IsValid(NewTarget))
	{
		const FText Prompt = IInteractableInterface::Execute_GetInteractionPrompt(NewTarget, this);
		HUDWidgetInstance->SetInteractionPrompt(Prompt);
	}
	else
	{
		HUDWidgetInstance->SetInteractionPrompt(FText::GetEmpty());
	}
}

void ABackroomsPlayerCharacter::TryInteract()
{
	AActor* Target = FocusedInteractable.Get();
	if (!IsValid(Target))
	{
		PerformInteractionTrace(Target);
		FocusedInteractable = Target;
	}

	if (!IsValid(Target) || !Target->GetClass()->ImplementsInterface(UInteractableInterface::StaticClass()))
	{
		return;
	}

	if (IInteractableInterface::Execute_CanInteract(Target, this))
	{
		IInteractableInterface::Execute_Interact(Target, this);
	}
	else if (HUDWidgetInstance)
	{
		const FText Prompt = IInteractableInterface::Execute_GetInteractionPrompt(Target, this);
		if (!Prompt.IsEmpty())
		{
			HUDWidgetInstance->ShowToastMessage(Prompt, 2.5f);
		}
	}
}

void ABackroomsPlayerCharacter::TryDropCarriedPiece()
{
	if (CarryComponent)
	{
		CarryComponent->DropCarriedPiece();
	}
}

void ABackroomsPlayerCharacter::StartSprint()
{
	bSprintHeld = true;
}

void ABackroomsPlayerCharacter::StopSprint()
{
	bSprintHeld = false;
	if (bIsSprinting)
	{
		bIsSprinting = false;
		RefreshMovementSpeed();
	}
}

void ABackroomsPlayerCharacter::UpdateStaminaAndMovement()
{
	const float Speed2D = GetVelocity().Size2D();
	const bool bMoving = Speed2D > MinMoveSpeedForNoise;
	const bool bWasSprinting = bIsSprinting;

	bIsSprinting = bSprintHeld && bMoving && !bExhausted && CurrentStamina > 0.0f;

	if (bIsSprinting)
	{
		const float CarryMult = CarryComponent ? CarryComponent->GetStaminaDrainMultiplier() : 1.0f;
		CurrentStamina = FMath::Max(0.0f, CurrentStamina - StaminaDrainPerSecond * CarryMult * StaminaUpdateInterval);
		if (CurrentStamina <= 0.0f)
		{
			bExhausted = true;
			bIsSprinting = false;
		}
	}
	else if (!bStaminaFrozen)
	{
		CurrentStamina = FMath::Min(MaxStamina, CurrentStamina + StaminaRegenPerSecond * StaminaUpdateInterval);
		if (bExhausted && CurrentStamina >= ExhaustedRecoveryThreshold)
		{
			bExhausted = false;
		}
	}

	if (bWasSprinting != bIsSprinting)
	{
		RefreshMovementSpeed();
	}

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->UpdateStamina(GetStaminaNormalized(), bExhausted, bStaminaFrozen);
	}
}

void ABackroomsPlayerCharacter::EmitMovementNoise()
{
	const float Speed2D = GetVelocity().Size2D();
	if (Speed2D < MinMoveSpeedForNoise)
	{
		return;
	}

	const float BaseRange = bIsSprinting ? SprintNoiseRange : BaseFootstepNoiseRange;
	const float NoiseMult = CarryComponent ? CarryComponent->GetNoiseRadiusMultiplier() : 1.0f;
	const float EffectiveRange = BaseRange * NoiseMult;
	const float Loudness = bIsSprinting ? 1.0f : 0.45f;

	UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), Loudness, this, EffectiveRange, TEXT("PlayerFootstep"));
}

void ABackroomsPlayerCharacter::UpdateEventCountdownHUD()
{
	// Continuous safety net neutralizing any rogue Level BP LOSE_C spawn or unauthorized SetGamePaused.
	RemoveLegacyViewportWidgets();

	if (!HUDWidgetInstance)
	{
		return;
	}

	const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	const AHorrorEventDirector* Director = Manager ? Cast<AHorrorEventDirector>(Manager->GetActiveEventDirector()) : nullptr;
	if (!Director)
	{
		HUDWidgetInstance->UpdateHorrorEventCountdown(-1.0f, false, FText::GetEmpty());
		return;
	}

	const bool bActive = Director->IsEventCurrentlyActive();
	HUDWidgetInstance->UpdateHorrorEventCountdown(
		Director->GetTimeUntilNextEvent(),
		bActive,
		Director->GetActiveEventDisplayName());
}

void ABackroomsPlayerCharacter::ApplyTemporarySlowness(float SpeedMultiplier, float DurationSeconds)
{
	// Stack-proof: always replace with the clamped multiplier and restart timer cleanly.
	ActiveSlownessMultiplier = FMath::Clamp(SpeedMultiplier, 0.25f, 1.0f);
	RefreshMovementSpeed();
	RefreshDebuffHUD();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SlownessTimerHandle);
		if (DurationSeconds > 0.0f)
		{
			World->GetTimerManager().SetTimer(
				SlownessTimerHandle, this, &ABackroomsPlayerCharacter::ClearTemporarySlowness, DurationSeconds, false);
		}
	}
}

void ABackroomsPlayerCharacter::ClearTemporarySlowness()
{
	ActiveSlownessMultiplier = 1.0f;
	RefreshMovementSpeed();
	RefreshDebuffHUD();
}

void ABackroomsPlayerCharacter::ApplyStaminaFreeze(float DurationSeconds)
{
	bStaminaFrozen = true;
	RefreshDebuffHUD();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StaminaFreezeTimerHandle);
		if (DurationSeconds > 0.0f)
		{
			World->GetTimerManager().SetTimer(
				StaminaFreezeTimerHandle, this, &ABackroomsPlayerCharacter::ClearStaminaFreeze, DurationSeconds, false);
		}
	}
}

void ABackroomsPlayerCharacter::ClearStaminaFreeze()
{
	bStaminaFrozen = false;
	RefreshDebuffHUD();
}

void ABackroomsPlayerCharacter::StartVignetteTimerIfNeeded()
{
	if (UWorld* World = GetWorld())
	{
		if (!World->GetTimerManager().IsTimerActive(VignetteTimerHandle))
		{
			World->GetTimerManager().SetTimer(
				VignetteTimerHandle, this, &ABackroomsPlayerCharacter::StepCameraVignette, 0.03f, true);
		}
	}
}

void ABackroomsPlayerCharacter::SetCameraVignetteTarget(float TargetIntensity, float FadeSpeed)
{
	HeavyAirVignetteIntensity = FMath::Clamp(TargetIntensity, 0.0f, 1.0f);
	VignetteFadeSpeed = FMath::Max(0.25f, FadeSpeed);
	StartVignetteTimerIfNeeded();
}

void ABackroomsPlayerCharacter::StepCameraVignette()
{
	constexpr float StepDelta = 0.03f;
	// Relax heartbeat dread pulse back toward its active floor (0.45 while spotted, 0.0 when safe).
	HeartbeatVignetteIntensity = FMath::FInterpTo(HeartbeatVignetteIntensity, HeartbeatVignetteFloor, StepDelta, 4.5f);
	const float CombinedTarget = FMath::Max(HeavyAirVignetteIntensity, HeartbeatVignetteIntensity);
	CurrentVignetteIntensity = FMath::FInterpTo(CurrentVignetteIntensity, CombinedTarget, StepDelta, FMath::Max(VignetteFadeSpeed, 6.0f));

	if (CachedCamera.IsValid())
	{
		FPostProcessSettings& PP = CachedCamera->PostProcessSettings;
		if (CurrentVignetteIntensity <= 0.01f && CombinedTarget <= 0.01f && HeartbeatVignetteFloor <= 0.01f)
		{
			CurrentVignetteIntensity = 0.0f;
			HeartbeatVignetteIntensity = 0.0f;
			PP.bOverride_VignetteIntensity = false;
			PP.VignetteIntensity = 0.0f;
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().ClearTimer(VignetteTimerHandle);
			}
			return;
		}
		PP.bOverride_VignetteIntensity = true;
		PP.VignetteIntensity = CurrentVignetteIntensity;
	}
	else if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(VignetteTimerHandle);
	}
}

void ABackroomsPlayerCharacter::UpdateFearCameraShake()
{
	if (bIsDefeated || bIsDyingOrRespawning)
	{
		StopFearCameraShake();
		return;
	}

	bool bSees = false;
	float Dist = BIG_NUMBER;
	if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		if (const ABackroomsEnemy* Enemy = Cast<ABackroomsEnemy>(Manager->GetActiveEnemy()))
		{
			bSees = Enemy->IsActivelySeeingPlayer();
			Dist = FVector::Dist(GetActorLocation(), Enemy->GetActorLocation());
		}
	}

	if (bSees)
	{
		const float Prox = FMath::Clamp(1.0f - (Dist - 600.0f) / 3200.0f, 0.0f, 1.0f);
		const float TargetAmp = FMath::Lerp(0.42f, 1.65f, Prox);
		const float TargetFreq = FMath::Lerp(11.0f, 22.0f, Prox);
		CurrentShakeAmp = FMath::FInterpTo(CurrentShakeAmp, TargetAmp, FearShakeInterval, 12.0f);
		CurrentShakeFreq = FMath::FInterpTo(CurrentShakeFreq, TargetFreq, FearShakeInterval, 10.0f);
	}
	else
	{
		// Smooth decay back to zero over ~0.6s once line of sight breaks.
		CurrentShakeAmp = FMath::FInterpTo(CurrentShakeAmp, 0.0f, FearShakeInterval, 6.0f);
		CurrentShakeFreq = FMath::FInterpTo(CurrentShakeFreq, 11.0f, FearShakeInterval, 4.0f);
		if (CurrentShakeAmp <= 0.015f)
		{
			StopFearCameraShake();
			return;
		}
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}

	if (!ActiveFearShake || !ActiveFearShake->IsActive())
	{
		ActiveFearShake = PC->PlayerCameraManager->StartCameraShake(
			UBackroomsFearCameraShake::StaticClass(), 1.0f, ECameraShakePlaySpace::CameraLocal);
	}

	if (ActiveFearShake)
	{
		if (UBackroomsFearShakePattern* Pattern = Cast<UBackroomsFearShakePattern>(ActiveFearShake->GetRootShakePattern()))
		{
			Pattern->IntensityDeg = CurrentShakeAmp;
			Pattern->FrequencyHz = CurrentShakeFreq;
		}
	}
}

void ABackroomsPlayerCharacter::StopFearCameraShake()
{
	CurrentShakeAmp = 0.0f;
	if (ActiveFearShake)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (PC->PlayerCameraManager)
			{
				PC->PlayerCameraManager->StopCameraShake(ActiveFearShake, true);
			}
		}
		ActiveFearShake = nullptr;
	}
}

void ABackroomsPlayerCharacter::StepDynamicHeartbeat()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (bIsDefeated || bIsDyingOrRespawning)
	{
		HeartbeatVignetteFloor = 0.0f;
		World->GetTimerManager().SetTimer(
			HeartbeatTimerHandle, this, &ABackroomsPlayerCharacter::StepDynamicHeartbeat, 0.25f, false);
		return;
	}

	bool bSees = false;
	float Dist = BIG_NUMBER;
	if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		if (const ABackroomsEnemy* Enemy = Cast<ABackroomsEnemy>(Manager->GetActiveEnemy()))
		{
			bSees = Enemy->IsActivelySeeingPlayer();
			Dist = FVector::Dist(GetActorLocation(), Enemy->GetActorLocation());
		}
	}

	if (!bSees && Dist > HeartbeatMaxRange)
	{
		HeartbeatVignetteFloor = 0.0f;
		World->GetTimerManager().SetTimer(
			HeartbeatTimerHandle, this, &ABackroomsPlayerCharacter::StepDynamicHeartbeat, 0.25f, false);
		return;
	}

	float NextInterval = 1.0f;
	float Volume = 0.3f;
	float Pitch = 1.0f;

	if (bSees)
	{
		// Peak panic immediately on sight lock-on regardless of distance (maxes out closer).
		const float CloseBoost = FMath::Clamp((HeartbeatMaxRange - Dist) / 1750.0f, 0.0f, 1.0f);
		NextInterval = FMath::Lerp(0.40f, 0.35f, CloseBoost);
		Volume = 1.00f;
		Pitch = FMath::Lerp(1.12f, 1.18f, CloseBoost);
		HeartbeatVignetteFloor = 0.45f;
		HeartbeatVignetteIntensity = 0.85f;
		StartVignetteTimerIfNeeded();
	}
	else
	{
		// Proximity ramp: 2200 cm (1.05s ~57 BPM, vol 0.18) -> 450 cm (0.50s ~120 BPM, vol 0.78).
		const float T = FMath::Clamp((HeartbeatMaxRange - Dist) / (HeartbeatMaxRange - 450.0f), 0.0f, 1.0f);
		NextInterval = FMath::Lerp(1.05f, 0.50f, T);
		Volume = FMath::Lerp(0.18f, 0.78f, T);
		Pitch = FMath::Lerp(0.95f, 1.08f, T);
		HeartbeatVignetteFloor = FMath::Lerp(0.0f, 0.12f, T);
		HeartbeatVignetteIntensity = FMath::Max(HeartbeatVignetteIntensity, FMath::Lerp(0.06f, 0.34f, T));
		StartVignetteTimerIfNeeded();
	}

	if (HeartbeatBeatSound)
	{
		UGameplayStatics::PlaySound2D(this, HeartbeatBeatSound, Volume, Pitch);
	}

	World->GetTimerManager().SetTimer(
		HeartbeatTimerHandle, this, &ABackroomsPlayerCharacter::StepDynamicHeartbeat, NextInterval, false);
}

float ABackroomsPlayerCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// Bypass Super::TakeDamage so legacy BP_FirstPersonCharacter ReceiveAnyDamage/Die (K2_DestroyActor/OpenLevel) cannot hijack C++ defeat flow.
	RemoveLegacyViewportWidgets();
	if (bIsDefeated || bIsDyingOrRespawning || !CanBeDamaged() || !ShouldTakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser) || DamageAmount <= 0.0f)
	{
		return 0.0f;
	}

	const float Applied = bOneHitKill ? MaxHealth : DamageAmount;
	CurrentHealth = bOneHitKill ? 0.0f : FMath::Max(0.0f, CurrentHealth - Applied);
	UE_LOG(LogBackrooms, Log, TEXT("Player took %.1f damage (OneHitKill=%d, Health=%.1f/%.1f, Lives=%d/%d)"),
		DamageAmount, bOneHitKill ? 1 : 0, CurrentHealth, MaxHealth, RemainingLives, MaxLives);

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->UpdateHealth(MaxHealth > 0.0f ? CurrentHealth / MaxHealth : 0.0f);
		HUDWidgetInstance->TriggerDamageFlash(bOneHitKill ? 0.52f : 0.42f);
		if (CurrentHealth > 0.0f)
		{
			HUDWidgetInstance->ShowToastMessage(
				FText::FromString(FString::Printf(TEXT("HIT!  Health: %d%%"), FMath::RoundToInt((CurrentHealth / FMath::Max(1.0f, MaxHealth)) * 100.0f))),
				1.5f);
		}
	}

	if (CurrentHealth <= 0.0f)
	{
		BeginDeathSequence(DamageCauser);
	}

	return Applied;
}

USkeletalMeshComponent* ABackroomsPlayerCharacter::FindFirstPersonArmsMesh() const
{
	TArray<USkeletalMeshComponent*> SkelComps;
	GetComponents<USkeletalMeshComponent>(SkelComps);
	for (USkeletalMeshComponent* Comp : SkelComps)
	{
		if (Comp && Comp != GetMesh() && Comp->GetSkeletalMeshAsset())
		{
			return Comp;
		}
	}
	return nullptr;
}

void ABackroomsPlayerCharacter::CloseOpenModalsForDeath()
{
	if (UKeypadWidget* ActiveKeypad = UKeypadWidget::GetActiveKeypad(this))
	{
		ActiveKeypad->CloseKeypad();
	}

	TArray<UUserWidget*> HintWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, HintWidgets, UHintInspectWidget::StaticClass(), false);
	for (UUserWidget* Widget : HintWidgets)
	{
		if (UHintInspectWidget* HintInspect = Cast<UHintInspectWidget>(Widget))
		{
			HintInspect->CloseInspect();
		}
	}
}

void ABackroomsPlayerCharacter::BeginDeathSequence(AActor* DamageCauser)
{
	if (bIsDefeated || bIsDyingOrRespawning)
	{
		return;
	}

	bIsDyingOrRespawning = true;
	StopSprint();
	bSprintHeld = false;
	RemainingLives = FMath::Max(0, RemainingLives - 1);

	UE_LOG(LogBackrooms, Log, TEXT("Player downed! RemainingLives=%d/%d"), RemainingLives, MaxLives);

	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(InteractionTraceTimerHandle);
		TM.ClearTimer(StaminaTimerHandle);
		TM.ClearTimer(NoiseTimerHandle);
		TM.ClearTimer(SlownessTimerHandle);
		TM.ClearTimer(StaminaFreezeTimerHandle);
		TM.ClearTimer(EventCountdownTimerHandle);
		TM.ClearTimer(FearShakeTimerHandle);
		TM.ClearTimer(HeartbeatTimerHandle);
		TM.ClearTimer(DeathSequenceTimerHandle);
		TM.ClearTimer(ReconnectGlitchTimerHandle);
		TM.ClearTimer(AmbientGlitchTimerHandle);
		TM.ClearTimer(GlitchEffectTimerHandle);
		TM.ClearTimer(BlackoutStaticTimerHandle);
	}

	StopFearCameraShake();
	HeartbeatVignetteFloor = 0.0f;
	HeartbeatVignetteIntensity = 0.0f;
	HeavyAirVignetteIntensity = 0.0f;
	ClearTemporarySlowness();
	ClearStaminaFreeze();
	SetCameraVignetteTarget(0.0f, 8.0f);
	CloseOpenModalsForDeath();

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		DisableInput(PC);
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		PC->bShowMouseCursor = false;
		FInputModeGameOnly GameMode;
		PC->SetInputMode(GameMode);

		// Snap look toward monster's head for the 0.18s kill-scare punch.
		if (IsValid(DamageCauser) && CachedCamera.IsValid())
		{
			const FVector HeadPos = DamageCauser->GetActorLocation() + FVector(0.0f, 0.0f, 55.0f);
			const FRotator LookAtRot = (HeadPos - CachedCamera->GetComponentLocation()).Rotation();
			PC->SetControlRotation(LookAtRot);
		}
	}

	// Freeze the attacking enemy in PostKillLoom so he stands right over the fallen player until blackout respawn.
	if (ABackroomsEnemy* Killer = Cast<ABackroomsEnemy>(DamageCauser))
	{
		if (ABackroomsEnemyController* KillerCtrl = Cast<ABackroomsEnemyController>(Killer->GetController()))
		{
			KillerCtrl->EnterPostKillStand(GetActorLocation());
		}
	}

	if (KillScareSound)
	{
		UGameplayStatics::PlaySound2D(this, KillScareSound, 1.0f);
	}
	// Instant slip-out-of-hand GPU glitch flash.
	TriggerGlitchBurst(0.14f, 0.72f, 0.45f, 3.0f, 0.40f);

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->UpdateLives(RemainingLives, MaxLives);
		HUDWidgetInstance->SetInteractionPrompt(FText::GetEmpty());
		HUDWidgetInstance->ShowToastMessage(FText::GetEmpty(), 0.0f);
	}

	// Safe drop so carried photo piece is never lost or destroyed on death.
	if (CarryComponent && CarryComponent->IsCarrying())
	{
		CarryComponent->DropCarriedPiece();
	}

	PendingCollapseCauser = DamageCauser;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			DeathSequenceTimerHandle, this, &ABackroomsPlayerCharacter::BeginCollapseAfterKillScare, KillScarePunchDuration, false);
	}
}

void ABackroomsPlayerCharacter::BeginCollapseAfterKillScare()
{
	StartPhysicsCollapse(PendingCollapseCauser.Get());
	PendingCollapseCauser.Reset();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			DeathSequenceTimerHandle, this, &ABackroomsPlayerCharacter::BeginSignalCutSequence, CollapseTotalDuration, false);
	}
}

void ABackroomsPlayerCharacter::StartPhysicsCollapse(AActor* DamageCauser)
{
	CleanupCollapseProxy();

	UWorld* World = GetWorld();
	if (!World || !CachedCamera.IsValid())
	{
		CollapseTotalDuration = 0.60f;
		return;
	}

	if (!CachedArmsMesh.IsValid())
	{
		CachedArmsMesh = FindFirstPersonArmsMesh();
	}
	if (CachedArmsMesh.IsValid())
	{
		bSavedArmsHidden = CachedArmsMesh->bHiddenInGame;
		CachedArmsMesh->SetHiddenInGame(true);
	}

	CollapseStartLoc = CachedCamera->GetComponentLocation();
	const FRotator PostPunchRot = CachedCamera->GetComponentRotation();
	CollapseStartPitch = PostPunchRot.Pitch;
	CollapseStartYaw = PostPunchRot.Yaw;
	CollapseStartRoll = PostPunchRot.Roll;

	bSavedUseCtrlRotPitch = bUseControllerRotationPitch;
	bSavedUseCtrlRotYaw = bUseControllerRotationYaw;
	bSavedUseCtrlRotRoll = bUseControllerRotationRoll;
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	CachedCamera->bUsePawnControlRotation = false;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BackroomsCollapseTrace), false, this);
	if (IsValid(DamageCauser))
	{
		Params.AddIgnoredActor(DamageCauser);
	}

	// 1. Exact floor height trace straight down (ECC_WorldStatic). Lens rests at GroundZ + 11.5 cm (clears 10 cm near clip).
	CollapseGroundZ = GetActorLocation().Z - 88.0f;
	{
		FHitResult FloorHit;
		const FVector TraceStart = GetActorLocation() + FVector(0.0f, 0.0f, 20.0f);
		const FVector TraceEnd = GetActorLocation() - FVector(0.0f, 0.0f, 300.0f);
		if (World->LineTraceSingleByChannel(FloorHit, TraceStart, TraceEnd, ECC_WorldStatic, Params))
		{
			CollapseGroundZ = FloorHit.ImpactPoint.Z;
		}
	}

	// 2. Straight heavy gravity drop time (Z = StartZ - 0.5 * g * t^2, g = 1450 cm/s^2 -> ~0.44s).
	const float RestZ = CollapseGroundZ + CollapseRestEyeHeight;
	const float DropDist = FMath::Max(10.0f, CollapseStartLoc.Z - RestZ);
	CollapseAirDuration = FMath::Sqrt(2.0f * DropDist / CollapseGravity);
	CollapseTotalDuration = CollapseAirDuration + CollapseBounceDuration + CollapseRockDuration + CollapseLoomHoldDuration;

	// 3. 55 cm Left / Right / Forward clearance traces for small natural 18-28 cm slip away from walls.
	auto MeasureClearance = [&](const FVector& Dir) -> float
	{
		constexpr float TraceDist = 55.0f;
		const FVector MidOrigin(CollapseStartLoc.X, CollapseStartLoc.Y, CollapseStartLoc.Z - 20.0f);
		const FVector LowOrigin(CollapseStartLoc.X, CollapseStartLoc.Y, CollapseGroundZ + 20.0f);
		float Clear = TraceDist;
		FHitResult HitMid, HitLow;
		if (World->LineTraceSingleByChannel(HitMid, MidOrigin, MidOrigin + Dir * TraceDist, ECC_WorldStatic, Params))
		{
			Clear = FMath::Min(Clear, FVector::Dist2D(MidOrigin, HitMid.ImpactPoint));
		}
		if (World->LineTraceSingleByChannel(HitLow, LowOrigin, LowOrigin + Dir * TraceDist, ECC_WorldStatic, Params))
		{
			Clear = FMath::Min(Clear, FVector::Dist2D(LowOrigin, HitLow.ImpactPoint));
		}
		return Clear;
	};

	const FVector Right2D = CachedCamera->GetRightVector().GetSafeNormal2D();
	const FVector Fwd2D = CachedCamera->GetForwardVector().GetSafeNormal2D();
	const float LeftClear = MeasureClearance(-Right2D);
	const float RightClear = MeasureClearance(Right2D);
	const float FwdClear = MeasureClearance(Fwd2D);

	if (FwdClear > LeftClear + 8.0f && FwdClear > RightClear + 8.0f)
	{
		CollapseSlideDir = Fwd2D;
		CollapseRollSign = (RightClear >= LeftClear) ? 1.0f : -1.0f;
	}
	else if (FMath::Abs(RightClear - LeftClear) > 6.0f)
	{
		CollapseRollSign = (RightClear >= LeftClear) ? 1.0f : -1.0f;
		CollapseSlideDir = Right2D * CollapseRollSign;
	}
	else
	{
		CollapseRollSign = FMath::RandBool() ? 1.0f : -1.0f;
		CollapseSlideDir = Right2D * CollapseRollSign;
	}

	const float ChosenClear = CollapseSlideDir.Equals(Fwd2D, 0.01f)
		? FwdClear
		: ((CollapseRollSign > 0.0f) ? RightClear : LeftClear);
	const float MaxSafeSlide = FMath::Max(0.0f, ChosenClear - 12.0f);
	const float DesiredSlide = FMath::FRandRange(18.0f, 28.0f);
	const float TotalSlide = FMath::Min(DesiredSlide, MaxSafeSlide);
	const float DropSlide = TotalSlide * 0.70f;
	const float BounceSlide = TotalSlide - DropSlide;

	CollapseImpactLoc = FVector(
		CollapseStartLoc.X + CollapseSlideDir.X * DropSlide,
		CollapseStartLoc.Y + CollapseSlideDir.Y * DropSlide,
		RestZ);
	CollapseRestLoc = FVector(
		CollapseImpactLoc.X + CollapseSlideDir.X * BounceSlide,
		CollapseImpactLoc.Y + CollapseSlideDir.Y * BounceSlide,
		RestZ);

	// 4. Rigid dropped-object tilt (NO violent spin): 20-32 deg roll on drop, tipping onto side at +/-58-64 deg on bounce.
	CollapseDropRoll = CollapseStartRoll + CollapseRollSign * FMath::FRandRange(20.0f, 32.0f);
	CollapseDropPitch = FMath::FRandRange(-18.0f, -12.0f);
	CollapseRestRoll = CollapseStartRoll + CollapseRollSign * FMath::FRandRange(58.0f, 64.0f);

	float BaseYaw = PostPunchRot.Yaw;
	if (IsValid(DamageCauser))
	{
		const FVector ToEnemy = DamageCauser->GetActorLocation() - CollapseRestLoc;
		if (!ToEnemy.IsNearlyZero())
		{
			BaseYaw = ToEnemy.Rotation().Yaw;
		}
	}
	CollapseTargetYaw = BaseYaw + FMath::FRandRange(-8.0f, 8.0f);
	CollapseYawDelta = FMath::FindDeltaAngleDegrees(CollapseStartYaw, CollapseTargetYaw);
	CollapseTargetPitch = FMath::FRandRange(10.0f, 16.0f);

	// 5. Measure exact distance to close foreground carpet patch (-12 deg downward ray from resting lens pose).
	CollapseCarpetFocusDist = 22.0f;
	{
		const FVector RayDir = FRotator(CollapseTargetPitch - 12.0f, CollapseTargetYaw, 0.0f).Vector();
		FHitResult CarpetHit;
		if (World->LineTraceSingleByChannel(
			CarpetHit, CollapseRestLoc + RayDir * 10.0f, CollapseRestLoc + RayDir * 90.0f, ECC_WorldStatic, Params))
		{
			CollapseCarpetFocusDist = FMath::Clamp(FVector::Dist(CollapseRestLoc, CarpetHit.ImpactPoint), 16.0f, 34.0f);
		}
	}

	// Cache active unbound PostProcessVolume bloom so transitions have zero brightness pop.
	CollapseBaseBloom = 0.675f;
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (IsValid(*It) && It->bUnbound && It->Settings.bOverride_BloomIntensity)
		{
			CollapseBaseBloom = It->Settings.BloomIntensity;
			break;
		}
	}

	CollapseElapsed = 0.0f;
	bCollapseImpact1Played = false;
	bCollapseImpact2Played = false;

	UE_LOG(LogBackrooms, Log,
		TEXT("Dropped-camera fall: Drop=%.2fs Slide=%.1fcm DropRoll=%.1f RestRoll=%.1f TargetPitch=%.1f CarpetFocus=%.1fcm"),
		CollapseAirDuration, TotalSlide, CollapseDropRoll, CollapseRestRoll, CollapseTargetPitch, CollapseCarpetFocusDist);

	World->GetTimerManager().SetTimer(
		CollapseUpdateTimerHandle, this, &ABackroomsPlayerCharacter::StepPhysicsCollapse, CollapseStepInterval, true);
}

void ABackroomsPlayerCharacter::StepPhysicsCollapse()
{
	if (!CachedCamera.IsValid())
	{
		CleanupCollapseProxy();
		return;
	}

	CollapseElapsed += CollapseStepInterval;
	const float RestZ = CollapseGroundZ + CollapseRestEyeHeight;

	// Stage B: Straight heavy gravity drop (pure 0.5*g*t^2, rigid 20-32 deg tilt)
	if (CollapseElapsed < CollapseAirDuration)
	{
		const float t = CollapseElapsed;
		const float Alpha = FMath::Clamp(t / CollapseAirDuration, 0.0f, 1.0f);
		const float DropZ = FMath::Max(RestZ, CollapseStartLoc.Z - 0.5f * CollapseGravity * t * t);
		const float X = FMath::Lerp(CollapseStartLoc.X, CollapseImpactLoc.X, Alpha);
		const float Y = FMath::Lerp(CollapseStartLoc.Y, CollapseImpactLoc.Y, Alpha);

		const float TiltAlpha = FMath::InterpEaseIn(0.0f, 1.0f, Alpha, 1.35f);
		const float CurRoll = FMath::Lerp(CollapseStartRoll, CollapseDropRoll, TiltAlpha);
		const float CurPitch = FMath::Lerp(CollapseStartPitch, CollapseDropPitch, TiltAlpha);
		const float CurYaw = CollapseStartYaw + CollapseYawDelta * Alpha * 0.65f;

		CachedCamera->SetWorldLocationAndRotation(FVector(X, Y, DropZ), FRotator(CurPitch, CurYaw, CurRoll).Quaternion());
		ApplyCollapsePostProcess(
			FMath::Lerp(450.0f, CollapseCarpetFocusDist, Alpha),
			FMath::Lerp(16.0f, 2.0f, Alpha),
			1.4f,
			FMath::Lerp(24.0f, 36.0f, Alpha),
			FMath::Lerp(CollapseBaseBloom, 1.80f, Alpha),
			0.45f);
		return;
	}

	// Stage C1: Solid Impact #1 + stiff +6.5 cm tip-bounce onto side (+/-58-64 deg roll, +10-16 deg pitch)
	if (!bCollapseImpact1Played)
	{
		bCollapseImpact1Played = true;
		if (BodyThudSound)
		{
			UGameplayStatics::PlaySound2D(this, BodyThudSound, 1.0f, 0.58f);
		}
		TriggerGlitchBurst(0.12f, 0.68f, 0.42f, 2.8f, 0.45f);
		UE_LOG(LogBackrooms, Log, TEXT("Dropped-camera Impact #1! RestZ=%.1f CarpetFocus=%.1fcm"), RestZ, CollapseCarpetFocusDist);
	}

	const float AfterAir = CollapseElapsed - CollapseAirDuration;
	if (AfterAir < CollapseBounceDuration)
	{
		const float T = FMath::Clamp(AfterAir / CollapseBounceDuration, 0.0f, 1.0f);
		const float Ease = FMath::InterpEaseOut(0.0f, 1.0f, T, 1.8f);
		const float BounceZ = RestZ + 6.5f * FMath::Sin(T * PI);
		const FVector Pos(
			FMath::Lerp(CollapseImpactLoc.X, CollapseRestLoc.X, Ease),
			FMath::Lerp(CollapseImpactLoc.Y, CollapseRestLoc.Y, Ease),
			BounceZ);
		const float CurRoll = FMath::Lerp(CollapseDropRoll, CollapseRestRoll, Ease);
		const float CurPitch = FMath::Lerp(CollapseDropPitch, CollapseTargetPitch, Ease);
		const float CurYaw = CollapseStartYaw + CollapseYawDelta * FMath::Lerp(0.65f, 1.0f, Ease);

		CachedCamera->SetWorldLocationAndRotation(Pos, FRotator(CurPitch, CurYaw, CurRoll).Quaternion());
		ApplyCollapsePostProcess(CollapseCarpetFocusDist, 2.0f, 1.4f, 36.0f, 1.80f, 0.0f);
		return;
	}

	// Stage C2: Secondary clunk + +1.8 cm micro-hop & +/-2.5 deg rigid damped rock
	if (!bCollapseImpact2Played)
	{
		bCollapseImpact2Played = true;
		if (BodyThudSound)
		{
			UGameplayStatics::PlaySound2D(this, BodyThudSound, 0.42f, 0.72f);
		}
		UE_LOG(LogBackrooms, Log, TEXT("Dropped-camera Impact #2! Settling dead stop."));
	}

	const float RockElapsed = AfterAir - CollapseBounceDuration;
	if (RockElapsed < CollapseRockDuration)
	{
		const float T = FMath::Clamp(RockElapsed / CollapseRockDuration, 0.0f, 1.0f);
		const float MicroHopZ = 1.8f * FMath::Sin(T * PI) * (1.0f - T);
		const float RockRoll = CollapseRollSign * 2.5f * FMath::Sin(T * TWO_PI) * (1.0f - T);
		CachedCamera->SetWorldLocationAndRotation(
			CollapseRestLoc + FVector(0.0f, 0.0f, MicroHopZ),
			FRotator(CollapseTargetPitch, CollapseTargetYaw, CollapseRestRoll + RockRoll).Quaternion());
		ApplyCollapsePostProcess(CollapseCarpetFocusDist, 2.0f, 1.4f, 36.0f, 1.80f, 0.0f);
		return;
	}

	// Stage D: Sharp close-carpet macro hold (0.65s) with blurry glowing ceiling panels & looming enemy
	CachedCamera->SetWorldLocationAndRotation(
		CollapseRestLoc, FRotator(CollapseTargetPitch, CollapseTargetYaw, CollapseRestRoll).Quaternion());
	ApplyCollapsePostProcess(CollapseCarpetFocusDist, 2.0f, 1.4f, 36.0f, 1.80f, 0.0f);

	if (CollapseElapsed >= CollapseTotalDuration)
	{
		CleanupCollapseProxy();
	}
}

void ABackroomsPlayerCharacter::ApplyCollapsePostProcess(float FocalDist, float Fstop, float MinFstop, float SensorWidth, float BloomIntensity, float MotionBlurAmount)
{
	if (!CachedCamera.IsValid())
	{
		return;
	}
	FPostProcessSettings& PP = CachedCamera->PostProcessSettings;
	PP.bOverride_DepthOfFieldFocalDistance = true;
	PP.DepthOfFieldFocalDistance = FocalDist;
	PP.bOverride_DepthOfFieldFstop = true;
	PP.DepthOfFieldFstop = Fstop;
	PP.bOverride_DepthOfFieldMinFstop = true;
	PP.DepthOfFieldMinFstop = MinFstop;
	PP.bOverride_DepthOfFieldSensorWidth = true;
	PP.DepthOfFieldSensorWidth = SensorWidth;
	PP.bOverride_BloomIntensity = true;
	PP.BloomIntensity = BloomIntensity;
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = MotionBlurAmount;
}

void ABackroomsPlayerCharacter::ClearCollapsePostProcess()
{
	if (!CachedCamera.IsValid())
	{
		return;
	}
	FPostProcessSettings& PP = CachedCamera->PostProcessSettings;
	PP.bOverride_DepthOfFieldFocalDistance = false;
	PP.bOverride_DepthOfFieldFstop = false;
	PP.bOverride_DepthOfFieldMinFstop = false;
	PP.bOverride_DepthOfFieldSensorWidth = false;
	PP.bOverride_BloomIntensity = false;
	PP.bOverride_MotionBlurAmount = false;
}

void ABackroomsPlayerCharacter::SetupCamcorderPostProcessMaterials()
{
	if (!CachedCamera.IsValid())
	{
		return;
	}

	FPostProcessSettings& PP = CachedCamera->PostProcessSettings;
	auto RemoveExisting = [&](UMaterialInterface* BaseMat, UMaterialInstanceDynamic* OldMID)
	{
		if (!BaseMat && !OldMID)
		{
			return;
		}
		PP.WeightedBlendables.Array.RemoveAll([&](const FWeightedBlendable& Entry)
		{
			if (!Entry.Object)
			{
				return true;
			}
			if (OldMID && Entry.Object == OldMID)
			{
				return true;
			}
			if (BaseMat)
			{
				if (Entry.Object == BaseMat)
				{
					return true;
				}
				if (const UMaterialInstanceDynamic* Dyn = Cast<UMaterialInstanceDynamic>(Entry.Object))
				{
					if (Dyn->Parent == BaseMat)
					{
						return true;
					}
				}
			}
			return false;
		});
	};

	RemoveExisting(NoSignalPostProcessMaterial, NoSignalMID);
	RemoveExisting(VHSPostProcessMaterial, VHSMID);
	RemoveExisting(OldTVPostProcessMaterial, OldTVMID);
	RemoveExisting(GlitchPostProcessMaterial, GlitchMID);

	NoSignalMID = nullptr;
	VHSMID = nullptr;
	OldTVMID = nullptr;
	GlitchMID = nullptr;

	// Order in WeightedBlendables + ascending BlendablePriority (-10 -> 0 -> 5 -> 10) guarantees NoSignal feeds VHS -> OldTV -> Glitch.
	if (NoSignalPostProcessMaterial)
	{
		NoSignalMID = UMaterialInstanceDynamic::Create(NoSignalPostProcessMaterial, this);
		if (NoSignalMID)
		{
			NoSignalMID->SetScalarParameterValue(TEXT("NoSignalAmount"), 0.0f);
			PP.WeightedBlendables.Array.Add(FWeightedBlendable(0.0f, NoSignalMID));
		}
	}
	if (VHSPostProcessMaterial && BaseVHSWeight > 0.0f)
	{
		VHSMID = UMaterialInstanceDynamic::Create(VHSPostProcessMaterial, this);
		if (VHSMID)
		{
			PP.WeightedBlendables.Array.Add(FWeightedBlendable(BaseVHSWeight, VHSMID));
		}
	}
	if (OldTVPostProcessMaterial && BaseOldTVWeight > 0.0f)
	{
		OldTVMID = UMaterialInstanceDynamic::Create(OldTVPostProcessMaterial, this);
		if (OldTVMID)
		{
			PP.WeightedBlendables.Array.Add(FWeightedBlendable(BaseOldTVWeight, OldTVMID));
		}
	}
	if (GlitchPostProcessMaterial)
	{
		GlitchMID = UMaterialInstanceDynamic::Create(GlitchPostProcessMaterial, this);
		if (GlitchMID)
		{
			PP.WeightedBlendables.Array.Add(FWeightedBlendable(0.0f, GlitchMID));
		}
	}

	UE_LOG(LogBackrooms, Log, TEXT("Camcorder PP blendables registered: NoSignal=%s(0.00) VHS=%s(%.2f) OldTV=%s(%.2f) Glitch=%s(0.00)"),
		NoSignalMID ? TEXT("OK") : TEXT("None"),
		VHSMID ? TEXT("OK") : TEXT("None"), BaseVHSWeight,
		OldTVMID ? TEXT("OK") : TEXT("None"), BaseOldTVWeight,
		GlitchMID ? TEXT("OK") : TEXT("None"));
}

void ABackroomsPlayerCharacter::SetBlendableWeight(UMaterialInstanceDynamic* MID, float Weight01)
{
	if (!CachedCamera.IsValid() || !MID)
	{
		return;
	}
	const float ClampedW = FMath::Clamp(Weight01, 0.0f, 1.0f);
	for (FWeightedBlendable& Entry : CachedCamera->PostProcessSettings.WeightedBlendables.Array)
	{
		if (Entry.Object == MID)
		{
			Entry.Weight = ClampedW;
			return;
		}
	}
}

void ABackroomsPlayerCharacter::SetNoSignalState(float Amount01)
{
	const float Clamped = FMath::Clamp(Amount01, 0.0f, 1.0f);
	SetBlendableWeight(NoSignalMID, Clamped);
	if (NoSignalMID)
	{
		NoSignalMID->SetScalarParameterValue(TEXT("NoSignalAmount"), Clamped);
	}
}

void ABackroomsPlayerCharacter::SetGlitchMaterialBlend(float Weight01, float SpeedVal, float SpanVal, float MoireMaxVal)
{
	if (!GlitchMID)
	{
		return;
	}
	SetBlendableWeight(GlitchMID, Weight01);
	GlitchMID->SetScalarParameterValue(TEXT("Speed"), SpeedVal);
	GlitchMID->SetScalarParameterValue(TEXT("Span"), SpanVal);
	GlitchMID->SetScalarParameterValue(TEXT("MoireMax"), MoireMaxVal);
}

void ABackroomsPlayerCharacter::ApplyBaseCamcorderPP()
{
	ApplyGlitchPP(BaseFilmGrainIntensity, BaseChromaticAberration);
}

void ABackroomsPlayerCharacter::ApplyGlitchPP(float GrainIntensity, float FringeIntensity)
{
	if (!CachedCamera.IsValid())
	{
		return;
	}
	FPostProcessSettings& PP = CachedCamera->PostProcessSettings;
	PP.bOverride_FilmGrainIntensity = (GrainIntensity > 0.001f);
	PP.FilmGrainIntensity = GrainIntensity;
	PP.bOverride_SceneFringeIntensity = (FringeIntensity > 0.001f);
	PP.SceneFringeIntensity = FringeIntensity;
}

void ABackroomsPlayerCharacter::ClearCamcorderPP()
{
	if (!CachedCamera.IsValid())
	{
		return;
	}
	FPostProcessSettings& PP = CachedCamera->PostProcessSettings;
	PP.bOverride_FilmGrainIntensity = false;
	PP.bOverride_SceneFringeIntensity = false;
}

void ABackroomsPlayerCharacter::ScheduleNextAmbientGlitch()
{
	UWorld* World = GetWorld();
	if (!World || bIsDefeated || bIsDyingOrRespawning)
	{
		return;
	}

	const float MinI = FMath::Max(2.0f, MinAmbientGlitchInterval);
	const float MaxI = FMath::Max(MinI + 0.5f, MaxAmbientGlitchInterval);
	float Delay = FMath::FRandRange(MinI, MaxI);

	if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		if (const ABackroomsEnemy* Enemy = Cast<ABackroomsEnemy>(Manager->GetActiveEnemy()))
		{
			const float Dist = FVector::Dist2D(GetActorLocation(), Enemy->GetActorLocation());
			if (Enemy->IsActivelySeeingPlayer())
			{
				Delay *= 0.50f;
			}
			else if (Dist < 1500.0f)
			{
				Delay *= 0.65f;
			}
		}
	}
	Delay = FMath::Max(4.0f, Delay);

	World->GetTimerManager().SetTimer(
		AmbientGlitchTimerHandle, this, &ABackroomsPlayerCharacter::TriggerAmbientGlitch, Delay, false);
}

void ABackroomsPlayerCharacter::TriggerAmbientGlitch()
{
	if (bIsDefeated || bIsDyingOrRespawning)
	{
		return;
	}
	const float Dur = FMath::FRandRange(0.16f, 0.32f);
	const float PeakW = FMath::FRandRange(0.45f, FMath::Max(0.45f, MaxAmbientGlitchWeight));
	bGlitchBurstIsAmbient = true;
	TriggerGlitchBurst(Dur, PeakW, 0.32f, 2.2f, 0.25f);
}

void ABackroomsPlayerCharacter::TriggerGlitchBurst(float DurationSec, float PeakWeight, float PeakGrain, float PeakFringe, float SoundVolume)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	GlitchBurstElapsed = 0.0f;
	GlitchBurstDuration = FMath::Max(0.06f, DurationSec);
	GlitchBurstPeakWeight = FMath::Clamp(PeakWeight, 0.0f, 1.0f);
	GlitchBurstPeakGrain = PeakGrain;
	GlitchBurstPeakFringe = PeakFringe;

	if (CameraGlitchSound && SoundVolume > 0.01f)
	{
		UGameplayStatics::PlaySound2D(this, CameraGlitchSound, SoundVolume, FMath::FRandRange(0.88f, 1.18f));
	}

	StepGlitchBurst();
	World->GetTimerManager().SetTimer(
		GlitchEffectTimerHandle, this, &ABackroomsPlayerCharacter::StepGlitchBurst, GlitchStepInterval, true);
}

void ABackroomsPlayerCharacter::StepGlitchBurst()
{
	GlitchBurstElapsed += GlitchStepInterval;
	if (GlitchBurstElapsed >= GlitchBurstDuration)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(GlitchEffectTimerHandle);
		}
		SetGlitchMaterialBlend(0.0f, 0.25f, 0.85f, 0.08f);
		ApplyBaseCamcorderPP();
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetRecDotOpacity(1.0f);
		}
		if (bGlitchBurstIsAmbient)
		{
			bGlitchBurstIsAmbient = false;
			ScheduleNextAmbientGlitch();
		}
		return;
	}

	const float T = GlitchBurstElapsed / GlitchBurstDuration;
	const float Intensity = FMath::Sin(T * PI);
	SetGlitchMaterialBlend(
		GlitchBurstPeakWeight * Intensity,
		FMath::Lerp(0.18f, 0.68f, Intensity),
		FMath::Lerp(0.75f, 1.55f, Intensity),
		FMath::Lerp(0.06f, 0.18f, Intensity));
	ApplyGlitchPP(
		FMath::Lerp(BaseFilmGrainIntensity, GlitchBurstPeakGrain, Intensity),
		FMath::Lerp(BaseChromaticAberration, GlitchBurstPeakFringe, Intensity));
	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetRecDotOpacity(FMath::FRand() < 0.45f ? 0.08f : 1.0f);
	}
}

void ABackroomsPlayerCharacter::CleanupCollapseProxy()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CollapseUpdateTimerHandle);
	}
}

void ABackroomsPlayerCharacter::BeginSignalCutSequence()
{
	CleanupCollapseProxy();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GlitchEffectTimerHandle);
	}
	bGlitchBurstIsAmbient = false;
	SignalCutElapsed = 0.0f;

	if (CameraGlitchSound)
	{
		UGameplayStatics::PlaySound2D(this, CameraGlitchSound, 0.80f, 0.92f);
	}

	UE_LOG(LogBackrooms, Log, TEXT("Death GPU signal cut started (%.2fs -> blackout)."), SignalCutDuration);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			DeathSequenceTimerHandle, this, &ABackroomsPlayerCharacter::StepSignalCut, GlitchStepInterval, true);
	}
}

void ABackroomsPlayerCharacter::StepSignalCut()
{
	SignalCutElapsed += GlitchStepInterval;
	const float T = FMath::Clamp(SignalCutElapsed / SignalCutDuration, 0.0f, 1.0f);
	const float NoSignalVal = FMath::InterpEaseIn(0.0f, 1.0f, T, 1.6f);

	SetNoSignalState(NoSignalVal);
	SetBlendableWeight(VHSMID, FMath::Lerp(BaseVHSWeight, 0.90f, T));
	SetBlendableWeight(OldTVMID, FMath::Lerp(BaseOldTVWeight, 0.95f, T));
	SetGlitchMaterialBlend(
		FMath::Lerp(0.0f, DeathGlitchWeight, T),
		FMath::Lerp(0.30f, 1.40f, T),
		FMath::Lerp(1.00f, 2.20f, T),
		FMath::Lerp(0.08f, 0.26f, T));
	ApplyGlitchPP(
		FMath::Lerp(BaseFilmGrainIntensity, 0.45f, T),
		FMath::Lerp(BaseChromaticAberration, 3.8f, T));

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetGameplayHUDVisible(NoSignalVal < 0.85f);
		HUDWidgetInstance->SetRecDotOpacity(FMath::FRand() < 0.45f ? 0.08f : 1.0f);
		const FText Status = (T > 0.45f)
			? FText::FromString((FMath::RandBool()) ? TEXT("NO SIGNAL") : TEXT("TAPE CORRUPTED"))
			: FText::GetEmpty();
		HUDWidgetInstance->SetSignalBlackout(NoSignalVal, Status, (T > 0.45f) ? FMath::FRandRange(0.35f, 0.90f) : 0.0f);
	}

	if (SignalCutElapsed >= SignalCutDuration)
	{
		BeginSignalBlackoutHold();
	}
}

void ABackroomsPlayerCharacter::BeginSignalBlackoutHold()
{
	const float HoldBlack = (RemainingLives > 0)
		? FMath::Max(4.0f, RespawnBlackoutDelay)
		: FinalDeathHoldBlackDuration;

	UE_LOG(LogBackrooms, Log, TEXT("Holding live GPU VHS dead-tape blackout (%.2fs, RemainingLives=%d)"), HoldBlack, RemainingLives);

	SetNoSignalState(1.0f);
	SetBlendableWeight(VHSMID, 0.90f);
	SetBlendableWeight(OldTVMID, 0.95f);
	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetGameplayHUDVisible(false);
	}

	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(DeathSequenceTimerHandle);
		TM.SetTimer(BlackoutStaticTimerHandle, this, &ABackroomsPlayerCharacter::StepBlackoutStatic, 0.12f, true);
		TM.SetTimer(DeathSequenceTimerHandle, this, &ABackroomsPlayerCharacter::FinishSignalBlackoutHold, HoldBlack, false);
	}
	StepBlackoutStatic();
	StepBlackoutGlitchPulse();
}

void ABackroomsPlayerCharacter::StepBlackoutStatic()
{
	bBlackoutTextAlt = !bBlackoutTextAlt;
	if (HUDWidgetInstance)
	{
		const FText Label = FText::FromString(bBlackoutTextAlt ? TEXT("NO SIGNAL") : TEXT("TAPE CORRUPTED"));
		HUDWidgetInstance->SetSignalBlackout(1.0f, Label, FMath::FRandRange(0.32f, 0.85f));
	}
}

void ABackroomsPlayerCharacter::StepBlackoutGlitchPulse()
{
	// Keep GPU dead-tape screen alive with intermittent tracking/RGB-split pulses (0.25-0.75 every ~0.18-0.35s).
	const float PulseW = bIsDefeated ? FMath::FRandRange(0.18f, 0.48f) : FMath::FRandRange(0.25f, 0.75f);
	SetGlitchMaterialBlend(
		PulseW,
		FMath::FRandRange(0.28f, 1.25f),
		FMath::FRandRange(0.85f, 2.00f),
		FMath::FRandRange(0.08f, 0.24f));

	if (UWorld* World = GetWorld())
	{
		const float NextDelay = FMath::FRandRange(0.18f, 0.35f);
		World->GetTimerManager().SetTimer(
			BlackoutGlitchTimerHandle, this, &ABackroomsPlayerCharacter::StepBlackoutGlitchPulse, NextDelay, false);
	}
}

void ABackroomsPlayerCharacter::FinishSignalBlackoutHold()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BlackoutStaticTimerHandle);
	}

	if (RemainingLives > 0)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(BlackoutGlitchTimerHandle);
		}
		CompleteRespawn();
	}
	else
	{
		// Keep NoSignal + VHS + OldTV + subtle glitch pulses running live behind translucent SIGNAL LOST screen.
		SetNoSignalState(1.0f);
		SetBlendableWeight(VHSMID, 0.90f);
		SetBlendableWeight(OldTVMID, 0.95f);
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetRecDotOpacity(1.0f);
			HUDWidgetInstance->HideSignalBlackout();
		}
		HandlePlayerDefeated();
	}
}

void ABackroomsPlayerCharacter::CompleteRespawn()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Prefer PlayerStart_2, then any APlayerStart, falling back to BeginPlay InitialSpawnTransform.
	FTransform RespawnTransform = InitialSpawnTransform;
	bool bFoundAnyStart = false;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (!IsValid(*It))
		{
			continue;
		}
		if (!bFoundAnyStart)
		{
			RespawnTransform = It->GetActorTransform();
			bFoundAnyStart = true;
		}
		if (It->GetName().Contains(TEXT("PlayerStart_2")))
		{
			RespawnTransform = It->GetActorTransform();
			break;
		}
	}

	const FVector SpawnLoc = RespawnTransform.GetLocation();
	const float SpawnYaw = RespawnTransform.Rotator().Yaw;

	SetActorLocationAndRotation(SpawnLoc, FRotator(0.0f, SpawnYaw, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetControlRotation(FRotator(0.0f, SpawnYaw, 0.0f));
	}

	if (CachedArmsMesh.IsValid())
	{
		CachedArmsMesh->SetHiddenInGame(bSavedArmsHidden);
	}

	// Reset vitals only — GameManager state, cages, photo pieces, hints, and lighting remain 100% intact.
	CurrentHealth = MaxHealth;
	CurrentStamina = MaxStamina;
	bExhausted = false;
	bSprintHeld = false;
	bIsSprinting = false;
	RefreshMovementSpeed();

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->UpdateHealth(1.0f);
		HUDWidgetInstance->UpdateStamina(1.0f, false, false);
		HUDWidgetInstance->UpdateLives(RemainingLives, MaxLives);
	}

	// Anti-spawn-camp protection: reset enemy chase state and relocate safely if within 2500 cm of PlayerStart.
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		if (ABackroomsEnemy* Enemy = Cast<ABackroomsEnemy>(Manager->GetActiveEnemy()))
		{
			const float DistToSpawn = FVector::Dist2D(Enemy->GetActorLocation(), SpawnLoc);
			if (DistToSpawn < AntiSpawnCampRadius)
			{
				const FTransform SafeEnemySpawn = Enemy->GetInitialSpawnTransform();
				Enemy->SetActorTransform(SafeEnemySpawn, false, nullptr, ETeleportType::TeleportPhysics);
				if (UCharacterMovementComponent* EnemyMove = Enemy->GetCharacterMovement())
				{
					EnemyMove->StopMovementImmediately();
				}
				UE_LOG(LogBackrooms, Log, TEXT("Anti-spawn-camp: relocated %s from Dist2D=%.0f cm back to %s"),
					*Enemy->GetName(), DistToSpawn, *SafeEnemySpawn.GetLocation().ToCompactString());
			}
			if (ABackroomsEnemyController* EnemyCtrl = Cast<ABackroomsEnemyController>(Enemy->GetController()))
			{
				EnemyCtrl->ResetForPlayerRespawn();
			}
			else
			{
				Enemy->ResetAttackAndLungeState();
			}
		}
	}

	// Snap camera straight into spawn view (no eyelids or drowsy tilt) through a 0.95s VHS reconnect glitch.
	if (CachedCamera.IsValid())
	{
		CachedCamera->SetRelativeLocationAndRotation(SavedCameraRelLoc, SavedCameraRelRot);
		CachedCamera->bUsePawnControlRotation = bSavedUsePawnControlRot;
	}
	bUseControllerRotationPitch = bSavedUseCtrlRotPitch;
	bUseControllerRotationYaw = bSavedUseCtrlRotYaw;
	bUseControllerRotationRoll = bSavedUseCtrlRotRoll;

	BeginRespawnReconnectGlitch();
}

void ABackroomsPlayerCharacter::BeginRespawnReconnectGlitch()
{
	ReconnectElapsed = 0.0f;
	if (CameraGlitchSound)
	{
		UGameplayStatics::PlaySound2D(this, CameraGlitchSound, 0.55f, 1.05f);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ReconnectGlitchTimerHandle, this, &ABackroomsPlayerCharacter::StepRespawnReconnect, GlitchStepInterval, true);
	}
	StepRespawnReconnect();
}

void ABackroomsPlayerCharacter::StepRespawnReconnect()
{
	ReconnectElapsed += GlitchStepInterval;
	const float T = FMath::Clamp(ReconnectElapsed / ReconnectGlitchDuration, 0.0f, 1.0f);
	const float Ease = FMath::InterpEaseOut(0.0f, 1.0f, T, 1.6f);
	const float NoSignalAmt = 1.0f - Ease;

	SetNoSignalState(NoSignalAmt);
	SetBlendableWeight(VHSMID, FMath::Lerp(0.90f, BaseVHSWeight, Ease));
	SetBlendableWeight(OldTVMID, FMath::Lerp(0.95f, BaseOldTVWeight, Ease));
	SetGlitchMaterialBlend(
		FMath::Lerp(0.95f, 0.0f, Ease),
		FMath::Lerp(1.10f, 0.25f, Ease),
		FMath::Lerp(1.90f, 0.85f, Ease),
		FMath::Lerp(0.22f, 0.08f, Ease));
	ApplyGlitchPP(
		FMath::Lerp(0.42f, BaseFilmGrainIntensity, Ease),
		FMath::Lerp(3.5f, BaseChromaticAberration, Ease));
	ApplyCollapsePostProcess(
		FMath::Lerp(60.0f, 450.0f, Ease),
		FMath::Lerp(2.0f, 16.0f, Ease),
		1.4f,
		FMath::Lerp(36.0f, 24.0f, Ease),
		FMath::Lerp(1.50f, CollapseBaseBloom, Ease),
		0.0f);

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetGameplayHUDVisible(NoSignalAmt < 0.85f);
		if (ReconnectElapsed < 0.40f)
		{
			HUDWidgetInstance->SetSignalBlackout(NoSignalAmt, FText::FromString(TEXT("RECONNECTING...")), 0.78f);
		}
		else
		{
			HUDWidgetInstance->HideSignalBlackout();
		}
		HUDWidgetInstance->SetRecDotOpacity(FMath::FRand() < 0.40f ? 0.12f : 1.0f);
	}

	if (ReconnectElapsed >= ReconnectGlitchDuration)
	{
		FinishRespawnReconnect();
	}
}

void ABackroomsPlayerCharacter::FinishRespawnReconnect()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(ReconnectGlitchTimerHandle);
		TM.SetTimer(InteractionTraceTimerHandle, this, &ABackroomsPlayerCharacter::UpdateInteractionTrace, InteractionTraceInterval, true);
		TM.SetTimer(StaminaTimerHandle, this, &ABackroomsPlayerCharacter::UpdateStaminaAndMovement, StaminaUpdateInterval, true);
		TM.SetTimer(NoiseTimerHandle, this, &ABackroomsPlayerCharacter::EmitMovementNoise, NoiseReportInterval, true);
		TM.SetTimer(EventCountdownTimerHandle, this, &ABackroomsPlayerCharacter::UpdateEventCountdownHUD, 0.20f, true);
		TM.SetTimer(FearShakeTimerHandle, this, &ABackroomsPlayerCharacter::UpdateFearCameraShake, FearShakeInterval, true);
		TM.SetTimer(HeartbeatTimerHandle, this, &ABackroomsPlayerCharacter::StepDynamicHeartbeat, 0.25f, false);
	}

	ClearCollapsePostProcess();
	SetNoSignalState(0.0f);
	SetBlendableWeight(VHSMID, BaseVHSWeight);
	SetBlendableWeight(OldTVMID, BaseOldTVWeight);
	SetGlitchMaterialBlend(0.0f, 0.25f, 0.85f, 0.08f);
	ApplyBaseCamcorderPP();
	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->HideSignalBlackout();
		HUDWidgetInstance->SetGameplayHUDVisible(true);
		HUDWidgetInstance->SetRecDotOpacity(1.0f);
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		EnableInput(PC);
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
		PC->bShowMouseCursor = false;
		FInputModeGameOnly GameMode;
		PC->SetInputMode(GameMode);
	}

	bIsDyingOrRespawning = false;
	PendingCollapseCauser.Reset();
	ScheduleNextAmbientGlitch();
	UpdateEventCountdownHUD();
	UE_LOG(LogBackrooms, Log, TEXT("Player reconnected at respawn point (Lives=%d/%d). Progress preserved."), RemainingLives, MaxLives);
}

void ABackroomsPlayerCharacter::HandlePlayerDefeated()
{
	if (bIsDefeated)
	{
		return;
	}
	bIsDefeated = true;
	bIsDyingOrRespawning = false;
	StopSprint();
	CleanupCollapseProxy();

	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(InteractionTraceTimerHandle);
		TM.ClearTimer(StaminaTimerHandle);
		TM.ClearTimer(NoiseTimerHandle);
		TM.ClearTimer(EventCountdownTimerHandle);
		TM.ClearTimer(DeathSequenceTimerHandle);
		TM.ClearTimer(ReconnectGlitchTimerHandle);
		TM.ClearTimer(AmbientGlitchTimerHandle);
		TM.ClearTimer(GlitchEffectTimerHandle);
		TM.ClearTimer(BlackoutStaticTimerHandle);
	}

	RemoveLegacyViewportWidgets();

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->ShowGameOverScreen();
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		DisableInput(PC);
		FInputModeUIOnly Mode;
		if (HUDWidgetInstance)
		{
			Mode.SetWidgetToFocus(HUDWidgetInstance->TakeWidget());
		}
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}

	UE_LOG(LogBackrooms, Log, TEXT("Player defeated — SIGNAL LOST overlay displayed (0/%d lives remaining)."), MaxLives);
	OnPlayerDefeated.Broadcast();
	OnPlayerDefeatedBP();
}

void ABackroomsPlayerCharacter::Backrooms_PrintCodes()
{
#if !UE_BUILD_SHIPPING
	const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	if (!Manager)
	{
		UE_LOG(LogBackrooms, Warning, TEXT("Backrooms_PrintCodes: no ABackroomsGameManager found."));
		return;
	}

	const FString Header = FString::Printf(TEXT("[QA] Seed=%d | Unlocked=%d | Placed=%d/%d | Tier=%d"),
		Manager->GetActiveSeed(), Manager->GetUnlockedCageCount(), Manager->GetPlacedPieceCount(),
		Manager->GetTotalRequiredPieces(), Manager->GetCurrentThreatTier());
	UE_LOG(LogBackrooms, Log, TEXT("%s"), *Header);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 12.0f, FColor::Yellow, Header);
	}

	const ECageID Order[4] = { ECageID::Cage1, ECageID::Cage2, ECageID::Cage3, ECageID::Cage4 };
	for (const ECageID CID : Order)
	{
		FCageRunAssignment A;
		FHintData H;
		Manager->GetCageAssignment(CID, A);
		Manager->GetHintForCage(CID, H);
		const AActor* Anchor = Manager->GetRegisteredHintSpawnPoint(H.AssignedSpawnPointIndex);
		const FString AnchorStr = Anchor ? Anchor->GetActorLocation().ToCompactString() : TEXT("Unassigned");
		const FString Line = FString::Printf(TEXT("  %s: Code=%s | Piece=%d | Unlocked=%d | HintSlot=%d @ %s"),
			*H.CageIdentifier.ToString(), *A.NumericCode, static_cast<int32>(A.AssignedPiece),
			A.bIsUnlocked ? 1 : 0, H.AssignedSpawnPointIndex, *AnchorStr);
		UE_LOG(LogBackrooms, Log, TEXT("%s"), *Line);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 12.0f, FColor::Green, Line);
		}
	}
#endif
}

void ABackroomsPlayerCharacter::Backrooms_UnlockNextCage()
{
#if !UE_BUILD_SHIPPING
	ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	if (!Manager)
	{
		UE_LOG(LogBackrooms, Warning, TEXT("Backrooms_UnlockNextCage: no ABackroomsGameManager found."));
		return;
	}

	const ECageID Order[4] = { ECageID::Cage1, ECageID::Cage2, ECageID::Cage3, ECageID::Cage4 };
	for (const ECageID CID : Order)
	{
		if (!Manager->IsCageUnlocked(CID))
		{
			if (ALockedCage* Cage = Cast<ALockedCage>(Manager->GetRegisteredCageActor(CID)))
			{
				Cage->OpenCage();
			}
			else
			{
				Manager->UnlockCage(CID);
			}
			const FString Msg = FString::Printf(TEXT("[QA] Unlocked Cage %d -> Tier %d"),
				static_cast<int32>(CID), Manager->GetCurrentThreatTier());
			UE_LOG(LogBackrooms, Log, TEXT("%s"), *Msg);
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 6.0f, FColor::Cyan, Msg);
			}
			return;
		}
	}

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Silver, TEXT("[QA] All 4 cages already unlocked."));
	}
#endif
}

void ABackroomsPlayerCharacter::Backrooms_TriggerEvent(int32 EventIndex)
{
#if !UE_BUILD_SHIPPING
	static const EHorrorEventType EventOrder[7] = {
		EHorrorEventType::GlobalLightFlicker,
		EHorrorEventType::LocalizedZoneBlackout,
		EHorrorEventType::PlayerSlowness,
		EHorrorEventType::StaminaFreeze,
		EHorrorEventType::SpatialAudioDecoy,
		EHorrorEventType::PhantomSilhouette,
		EHorrorEventType::KeypadStaticInterference
	};

	if (EventIndex < 0 || EventIndex >= 7)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 6.0f, FColor::Red, TEXT("[QA] EventIndex must be 0..6"));
		}
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AHorrorEventDirector> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			const bool bFired = It->TriggerEventByType(EventOrder[EventIndex]);
			const FString Msg = FString::Printf(TEXT("[QA] TriggerEvent(%d) -> %s"),
				EventIndex, bFired ? TEXT("FIRED") : TEXT("REROLLED/BLOCKED (Fairness Guardrail)"));
			UE_LOG(LogBackrooms, Log, TEXT("%s"), *Msg);
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 6.0f, FColor::Orange, Msg);
			}
			return;
		}
	}

	UE_LOG(LogBackrooms, Warning, TEXT("Backrooms_TriggerEvent: no AHorrorEventDirector found in world."));
#else
	(void)EventIndex;
#endif
}

void ABackroomsPlayerCharacter::Backrooms_TestDamage(float Amount)
{
#if !UE_BUILD_SHIPPING
	const float Applied = UGameplayStatics::ApplyDamage(this, Amount, GetController(), nullptr, nullptr);
	const FString Msg = FString::Printf(TEXT("[QA] TestDamage(%.1f) -> Applied=%.1f | HP=%.1f/%.1f | Lives=%d/%d | Dying=%d | Defeated=%d"),
		Amount, Applied, CurrentHealth, MaxHealth, RemainingLives, MaxLives, bIsDyingOrRespawning ? 1 : 0, bIsDefeated ? 1 : 0);
	UE_LOG(LogBackrooms, Log, TEXT("%s"), *Msg);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Red, Msg);
	}
#else
	(void)Amount;
#endif
}

void ABackroomsPlayerCharacter::Backrooms_TestStamina(float NewStaminaPercent)
{
#if !UE_BUILD_SHIPPING
	const float Clamped = FMath::Clamp(NewStaminaPercent, 0.0f, 1.0f);
	CurrentStamina = MaxStamina * Clamped;
	if (CurrentStamina <= 0.0f)
	{
		bExhausted = true;
		bIsSprinting = false;
	}
	else if (CurrentStamina >= ExhaustedRecoveryThreshold)
	{
		bExhausted = false;
	}
	RefreshMovementSpeed();
	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->UpdateStamina(GetStaminaNormalized(), bExhausted, bStaminaFrozen);
	}
	const float CurMaxSpeed = GetCharacterMovement() ? GetCharacterMovement()->MaxWalkSpeed : 0.0f;
	const FString Msg = FString::Printf(TEXT("[QA] TestStamina(%.0f%%) -> %.1f/%.1f | Exhausted=%d | Frozen=%d | MaxSpeed=%.0f"),
		Clamped * 100.0f, CurrentStamina, MaxStamina, bExhausted ? 1 : 0, bStaminaFrozen ? 1 : 0, CurMaxSpeed);
	UE_LOG(LogBackrooms, Log, TEXT("%s"), *Msg);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Yellow, Msg);
	}
#else
	(void)NewStaminaPercent;
#endif
}

void ABackroomsPlayerCharacter::Backrooms_DebugAI()
{
#if !UE_BUILD_SHIPPING
	const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	ABackroomsEnemy* Enemy = Manager ? Cast<ABackroomsEnemy>(Manager->GetActiveEnemy()) : nullptr;
	if (!Enemy)
	{
		const FString Msg = TEXT("[AI] No active enemy registered.");
		UE_LOG(LogBackrooms, Warning, TEXT("%s"), *Msg);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 6.0f, FColor::Red, Msg);
		}
		return;
	}

	ABackroomsEnemyController* Ctrl = Cast<ABackroomsEnemyController>(Enemy->GetController());
	const TCHAR* StateStr = TEXT("NoCtrl");
	const TCHAR* MoveStr = TEXT("NoCtrl");
	bool bSees = false;
	bool bDirectLOS = false;
	float Dist2D = FVector::Dist2D(Enemy->GetActorLocation(), GetActorLocation());
	float AngleDeg = -1.0f;

	if (Ctrl)
	{
		switch (Ctrl->GetEnemyState())
		{
		case EBackroomsEnemyState::Patrol: StateStr = TEXT("Patrol"); break;
		case EBackroomsEnemyState::Investigate: StateStr = TEXT("Investigate"); break;
		case EBackroomsEnemyState::PredictiveSearch: StateStr = TEXT("PredictiveSearch"); break;
		case EBackroomsEnemyState::Chase: StateStr = TEXT("Chase"); break;
		case EBackroomsEnemyState::Attack: StateStr = TEXT("Attack"); break;
		case EBackroomsEnemyState::PostKillLoom: StateStr = TEXT("PostKillLoom"); break;
		default: StateStr = TEXT("Unknown"); break;
		}
		switch (Ctrl->GetMoveStatus())
		{
		case EPathFollowingStatus::Idle: MoveStr = TEXT("Idle"); break;
		case EPathFollowingStatus::Waiting: MoveStr = TEXT("Waiting"); break;
		case EPathFollowingStatus::Paused: MoveStr = TEXT("Paused"); break;
		case EPathFollowingStatus::Moving: MoveStr = TEXT("Moving"); break;
		default: MoveStr = TEXT("Unknown"); break;
		}
		bSees = Ctrl->IsActivelySeeingPlayer();
		bDirectLOS = Ctrl->CheckDirectLineOfSight(this, Dist2D, AngleDeg);
	}

	const float CurSpeed = Enemy->GetVelocity().Size2D();
	const FString Msg = FString::Printf(
		TEXT("[AI] State=%s | Sees=%d | DirectLOS=%d | Dist=%.0f | Angle=%.1f | Move=%s | Speed=%.0f"),
		StateStr, bSees ? 1 : 0, bDirectLOS ? 1 : 0, Dist2D, AngleDeg, MoveStr, CurSpeed);
	UE_LOG(LogBackrooms, Log, TEXT("%s"), *Msg);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 8.0f, bDirectLOS ? FColor::Green : FColor::Cyan, Msg);
	}
#endif
}

void ABackroomsPlayerCharacter::Backrooms_TestGlitch(float Duration, float Strength)
{
#if !UE_BUILD_SHIPPING
	const float ClampedDur = FMath::Clamp(Duration, 0.08f, 5.0f);
	const float ClampedStr = FMath::Clamp(Strength, 0.0f, 1.0f);
	bGlitchBurstIsAmbient = false;
	TriggerGlitchBurst(ClampedDur, ClampedStr, FMath::Lerp(BaseFilmGrainIntensity, 0.50f, ClampedStr), FMath::Lerp(BaseChromaticAberration, 4.0f, ClampedStr), 0.45f);
	const FString Msg = FString::Printf(TEXT("[QA] TestGlitch(Dur=%.2fs, Strength=%.2f) -> GlitchMID=%s"),
		ClampedDur, ClampedStr, GlitchMID ? TEXT("ACTIVE") : TEXT("NULL"));
	UE_LOG(LogBackrooms, Log, TEXT("%s"), *Msg);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Magenta, Msg);
	}
#else
	(void)Duration;
	(void)Strength;
#endif
}

void ABackroomsPlayerCharacter::RefreshMovementSpeed()
{
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	const float TargetBase = bIsSprinting ? SprintSpeed : BaseWalkSpeed;
	const float CarryMult = CarryComponent ? CarryComponent->GetMoveSpeedMultiplier() : 1.0f;
	MoveComp->MaxWalkSpeed = TargetBase * CarryMult * ActiveSlownessMultiplier;
}

void ABackroomsPlayerCharacter::RefreshDebuffHUD()
{
	if (!HUDWidgetInstance)
	{
		return;
	}

	if (IsSlowed() && bStaminaFrozen)
	{
		HUDWidgetInstance->SetActiveDebuffText(FText::FromString(TEXT("SLOWED  •  HEAVY AIR")));
	}
	else if (IsSlowed())
	{
		HUDWidgetInstance->SetActiveDebuffText(FText::FromString(TEXT("SLOWED")));
	}
	else if (bStaminaFrozen)
	{
		HUDWidgetInstance->SetActiveDebuffText(FText::FromString(TEXT("HEAVY AIR")));
	}
	else
	{
		HUDWidgetInstance->SetActiveDebuffText(FText::GetEmpty());
	}
}

void ABackroomsPlayerCharacter::HandleCarriedPieceChanged(AActor* /*PieceActor*/, EPhotoPieceID PieceID)
{
	RefreshMovementSpeed();
	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetHeldPiece(PieceID);
	}
}

void ABackroomsPlayerCharacter::HandleCarryFeedback(const FText& Message)
{
	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->ShowToastMessage(Message, 3.0f);
	}
}

void ABackroomsPlayerCharacter::HandlePhotoPiecePlaced(EPhotoPieceID /*PieceID*/, int32 PlacedCount, int32 TotalCount)
{
	if (HUDWidgetInstance)
	{
		const bool bGateOpen = PlacedCount >= TotalCount;
		HUDWidgetInstance->UpdateObjectiveProgress(PlacedCount, TotalCount, bGateOpen);
	}
}

void ABackroomsPlayerCharacter::HandleExitGateOpened()
{
	if (HUDWidgetInstance)
	{
		int32 Placed = 4;
		int32 Total = 4;
		if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
		{
			Placed = Manager->GetPlacedPieceCount();
			Total = Manager->GetTotalRequiredPieces();
		}
		HUDWidgetInstance->UpdateObjectiveProgress(Placed, Total, true);
		HUDWidgetInstance->ShowToastMessage(FText::FromString(TEXT("Exit Gate Opened!")), 4.0f);
	}
}
