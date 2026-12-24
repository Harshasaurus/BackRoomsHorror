#include "BackroomsPlayerCharacter.h"
#include "Async/Async.h"
#include "BackroomsDefeatWidget.h"
#include "BackroomsEnemy.h"
#include "BackroomsEnemyController.h"
#include "BackroomsGameInstance.h"
#include "BackroomsGameManager.h"
#include "BackroomsInteractionHUDWidget.h"
#include "BackroomsPauseMenuWidget.h"
#include "BackroomsStartMenuWidget.h"
#include "BackroomsUserSettingsSave.h"
#include "BackroomsWinWidget.h"
#include "CarryComponent.h"
#include "EscapeHintNote.h"
#include "HintActor.h"
#include "PhotoFrameHub.h"
#include "HorrorEventDirector.h"
#include "InteractableInterface.h"
#include "KeypadWidget.h"
#include "LockedCage.h"
#include "MyProject2.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "MoviePlayer.h"
#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavMesh/RecastNavMesh.h"
#include "AI/NavDataGenerator.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "Sound/SoundClass.h"
#include "ExitGate.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Sound/SoundMix.h"
#include "TimerManager.h"
#include "UnrealClient.h"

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
	EquippedNoteMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EquippedNoteMesh"));
	if (EquippedNoteMesh)
	{
		EquippedNoteMesh->SetupAttachment(RootComponent);
		EquippedNoteMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		EquippedNoteMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		EquippedNoteMesh->SetGenerateOverlapEvents(false);
		EquippedNoteMesh->SetCastShadow(false);
		EquippedNoteMesh->SetRelativeScale3D(NoteEquippedScale);
		EquippedNoteMesh->SetRelativeLocationAndRotation(NoteStowedRelLoc, NoteStowedRelRot);
		EquippedNoteMesh->SetVisibility(false);
		EquippedNoteMesh->SetHiddenInGame(true);
	}
	InteractionHUDClass = UBackroomsInteractionHUDWidget::StaticClass();
	PauseMenuClass = UBackroomsPauseMenuWidget::StaticClass();
	StartMenuClass = UBackroomsStartMenuWidget::StaticClass();
	DefeatWidgetClass = UBackroomsDefeatWidget::StaticClass();
	WinWidgetClass = UBackroomsWinWidget::StaticClass();
	CrouchedEyeHeight = 64.0f;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->MaxWalkSpeed = BaseWalkSpeed;
		MoveComp->GetNavAgentPropertiesRef().bCanCrouch = true;
		MoveComp->SetCrouchedHalfHeight(CrouchCapsuleHalfHeight);
		MoveComp->MaxWalkSpeedCrouched = CrouchWalkSpeed;
		MoveComp->bCanWalkOffLedgesWhenCrouching = true;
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
	bIsPaused = false;
	bIsInStartMenu = false;
	bHasEscaped = false;
	bHoldCrouchActive = false;
	bWantsToUncrouch = false;
	bHasEscapeNote = false;
	bIsInspectingEscapeNote = false;
	bNoteHintToastShown = false;
	bNoteMeshRaised = false;
	LastNoiseEmitTime = -10.0;
	CurrentMusicDuckMultiplier = 1.0f;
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

	if (UCapsuleComponent* Cap = GetCapsuleComponent())
	{
		StandingCapsuleHalfHeight = Cap->GetUnscaledCapsuleHalfHeight();
	}
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->PrimaryComponentTick.bCanEverTick = true;
		MoveComp->SetComponentTickEnabled(true);
		MoveComp->GetNavAgentPropertiesRef().bCanCrouch = true;
		MoveComp->SetCrouchedHalfHeight(CrouchCapsuleHalfHeight);
		MoveComp->MaxWalkSpeedCrouched = CrouchWalkSpeed;
		MoveComp->bCanWalkOffLedgesWhenCrouching = true;
		if (MoveComp->MovementMode == MOVE_None)
		{
			MoveComp->SetMovementMode(MOVE_Walking);
		}
	}
	// Standing (96+60=156) -> Crouched (54+64=118), exact -38 cm eye drop matching camera interp.
	CrouchedEyeHeight = (StandingCapsuleHalfHeight + 60.0f - CrouchCameraDropZ) - CrouchCapsuleHalfHeight;

	CachedCamera = FindComponentByClass<UCameraComponent>();
	if (CachedCamera.IsValid())
	{
		SavedCameraRelLoc = CachedCamera->GetRelativeLocation();
		SavedCameraRelRot = CachedCamera->GetRelativeRotation();
		TargetCrouchCamRelZ = SavedCameraRelLoc.Z;
		bSavedUsePawnControlRot = CachedCamera->bUsePawnControlRotation;
		SetupCamcorderPostProcessMaterials();
		ApplyBaseCamcorderPP();
		AttachEquippedNoteToCamera();
	}
	CachedArmsMesh = FindFirstPersonArmsMesh();
	SetupPerceptionStimuli();

	if (CarryComponent)
	{
		CarryComponent->OnCarriedPieceChanged.RemoveAll(this);
		CarryComponent->OnCarryFeedback.RemoveAll(this);
		CarryComponent->OnCarriedPieceChanged.AddDynamic(this, &ABackroomsPlayerCharacter::HandleCarriedPieceChanged);
		CarryComponent->OnCarryFeedback.AddDynamic(this, &ABackroomsPlayerCharacter::HandleCarryFeedback);
	}

	EnsureInputMappingContextActive();

	CreateInteractionHUD();
	SetupAudioMixAndSettings();
	BindGameManagerEvents();
	RefreshMovementSpeed();

	if (UWorld* World = GetWorld())
	{
		// One-shot cleanup for any stray legacy Blueprint widgets.
		World->GetTimerManager().SetTimerForNextTick(this, &ABackroomsPlayerCharacter::RemoveLegacyViewportWidgets);
#if !UE_BUILD_SHIPPING
		World->GetTimerManager().SetTimer(NavAuditTimerHandle, this, &ABackroomsPlayerCharacter::Backrooms_AuditNavMesh, 3.5f, false);
#endif
	}

	// Flow handoff: skip Start Menu only once when RESTART / PLAY AGAIN was clicked.
	UBackroomsGameInstance* GI = Cast<UBackroomsGameInstance>(GetGameInstance());
	if (GI && GI->ConsumeSkipStartMenuOnce())
	{
		BeginGameplayRun();
		return;
	}

	// If MoviePlayer startup intro is currently playing, wait strictly until it finishes or is skipped.
	IGameMoviePlayer* MoviePlayer = GetMoviePlayer();
	if (MoviePlayer && MoviePlayer->IsMovieCurrentlyPlaying())
	{
		PreparePreGameplayFreeze();
		MovieFinishedDelegateHandle = MoviePlayer->OnMoviePlaybackFinished().AddLambda([WeakThis = TWeakObjectPtr<ABackroomsPlayerCharacter>(this)]()
		{
			AsyncTask(ENamedThreads::GameThread, [WeakThis]()
			{
				if (WeakThis.IsValid())
				{
					WeakThis->OpenStartMenu(true);
				}
			});
		});
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(IntroWaitTimerHandle, this, &ABackroomsPlayerCharacter::PollIntroMovieFinished, 0.05f, true);
		}
		return;
	}

	OpenStartMenu(false);
}

void ABackroomsPlayerCharacter::RemoveLegacyViewportWidgets()
{
	// Guard against legacy Level BP / Character BP widgets (HealthBar_C, PlayerInGameHUD_C, or unauthorized LOSE_C).
	if (RemainingLives > 0 && !bIsDefeated && !bIsPaused && UGameplayStatics::IsGamePaused(this))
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
		TM.ClearTimer(NavAuditTimerHandle);
		TM.ClearTimer(IntroWaitTimerHandle);
		TM.ClearTimer(CrouchCamTimerHandle);
		TM.ClearTimer(UncrouchRetryTimerHandle);
		TM.ClearTimer(NoteAnimTimerHandle);
#if !UE_BUILD_SHIPPING
		for (FTimerHandle& Handle : MenuShotTimerHandles)
		{
			TM.ClearTimer(Handle);
		}
		for (FTimerHandle& Handle : ItchShotTimerHandles)
		{
			TM.ClearTimer(Handle);
		}
#endif
	}

	if (CarryComponent)
	{
		CarryComponent->OnCarriedPieceChanged.RemoveAll(this);
		CarryComponent->OnCarryFeedback.RemoveAll(this);
	}
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->OnPhotoPiecePlaced.RemoveAll(this);
		Manager->OnExitGateOpened.RemoveAll(this);
	}

	if (MovieFinishedDelegateHandle.IsValid())
	{
		if (IGameMoviePlayer* MoviePlayer = GetMoviePlayer())
		{
			MoviePlayer->OnMoviePlaybackFinished().Remove(MovieFinishedDelegateHandle);
		}
		MovieFinishedDelegateHandle.Reset();
	}

	if (ActiveStartMenuCamera.IsValid())
	{
		RemoveCamcorderPPFromCamera(ActiveStartMenuCamera->GetCameraComponent());
		ActiveStartMenuCamera.Reset();
	}

	StopFearCameraShake();
	CleanupCollapseProxy();
	SetNoSignalState(0.0f);
	SetBlendableWeight(VHSMID, BaseVHSWeight);
	SetBlendableWeight(OldTVMID, BaseOldTVWeight);
	SetGlitchMaterialBlend(0.0f, 0.25f, 0.85f, 0.08f);
	ClearCollapsePostProcess();
	ClearCamcorderPP();

	if (StartMenuWidgetInstance)
	{
		StartMenuWidgetInstance->RemoveFromParent();
		StartMenuWidgetInstance = nullptr;
	}
	if (DefeatWidgetInstance)
	{
		DefeatWidgetInstance->RemoveFromParent();
		DefeatWidgetInstance = nullptr;
	}
	if (WinWidgetInstance)
	{
		WinWidgetInstance->RemoveFromParent();
		WinWidgetInstance = nullptr;
	}
	if (PauseMenuWidgetInstance)
	{
		PauseMenuWidgetInstance->RemoveFromParent();
		PauseMenuWidgetInstance = nullptr;
	}
	if (EscapeNoteWidgetInstance)
	{
		EscapeNoteWidgetInstance->RemoveFromParent();
		EscapeNoteWidgetInstance = nullptr;
	}

	if (MasterSoundMix && GetWorld())
	{
		UGameplayStatics::PopSoundMixModifier(GetWorld(), MasterSoundMix);
	}

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->RemoveFromParent();
		HUDWidgetInstance = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void ABackroomsPlayerCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	EnsureInputMappingContextActive();
}

void ABackroomsPlayerCharacter::EnsureInputMappingContextActive()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !PC->GetLocalPlayer())
	{
		return;
	}
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = PC->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		if (BackroomsMappingContext && !Subsystem->HasMappingContext(BackroomsMappingContext))
		{
			Subsystem->AddMappingContext(BackroomsMappingContext, 1);
			UE_LOG(LogBackrooms, Log, TEXT("Enhanced Input mapping context registered: %s"), *BackroomsMappingContext->GetName());
		}
	}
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

	// Pause toggle: Esc (standalone .exe) & P (Editor PIE), active even while paused.
	if (PlayerInputComponent)
	{
		FInputKeyBinding& EscBinding = PlayerInputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ABackroomsPlayerCharacter::TogglePauseMenu);
		EscBinding.bExecuteWhenPaused = true;

		FInputKeyBinding& PBinding = PlayerInputComponent->BindKey(EKeys::P, IE_Pressed, this, &ABackroomsPlayerCharacter::TogglePauseMenu);
		PBinding.bExecuteWhenPaused = true;

		// Grounded Crouch & Stealth Cover: C (toggle) and Left Ctrl (hold).
		PlayerInputComponent->BindKey(EKeys::C, IE_Pressed, this, &ABackroomsPlayerCharacter::ToggleCrouch);
		PlayerInputComponent->BindKey(EKeys::LeftControl, IE_Pressed, this, &ABackroomsPlayerCharacter::StartHoldCrouch);
		PlayerInputComponent->BindKey(EKeys::LeftControl, IE_Released, this, &ABackroomsPlayerCharacter::StopHoldCrouch);

		// Escape Hint Note equip / inspect toggle (N).
		PlayerInputComponent->BindKey(EKeys::N, IE_Pressed, this, &ABackroomsPlayerCharacter::ToggleEscapeNote);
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
		HUDWidgetInstance->HideSignalBlackout();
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

	Manager->OnPhotoPiecePlaced.RemoveAll(this);
	Manager->OnExitGateOpened.RemoveAll(this);
	Manager->OnPhotoPiecePlaced.AddDynamic(this, &ABackroomsPlayerCharacter::HandlePhotoPiecePlaced);
	Manager->OnExitGateOpened.AddDynamic(this, &ABackroomsPlayerCharacter::HandleExitGateOpened);

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->UpdateFrameProgress(
			Manager->GetPlacedPieceCount(),
			Manager->GetFilledQuadrantMask(),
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
	if (UKeypadWidget::GetActiveKeypad(this))
	{
		FocusedInteractable = nullptr;
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetInteractionPrompt(FText::GetEmpty());
		}
		return;
	}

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
	if (bIsInspectingEscapeNote)
	{
		CloseEscapeNoteInspect(false);
		return;
	}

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
	if (bIsInStartMenu || bHasEscaped || bIsDefeated || bIsDyingOrRespawning)
	{
		return;
	}
	if (bIsCrouched)
	{
		if (!CanStandUp())
		{
			bWantsToUncrouch = true;
			return;
		}
		bHoldCrouchActive = false;
		TryRequestUncrouch(false);
	}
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

	bIsSprinting = bSprintHeld && bMoving && !bExhausted && !bIsCrouched && CurrentStamina > 0.0f;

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
	if (bIsInStartMenu || bHasEscaped || bIsDefeated || bIsDyingOrRespawning)
	{
		return;
	}
	const float Speed2D = GetVelocity().Size2D();
	if (Speed2D < MinMoveSpeedForNoise)
	{
		return;
	}

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const float MinCadence = bIsCrouched ? 0.68f : 0.0f;
	if (MinCadence > 0.0f && (Now - LastNoiseEmitTime) < static_cast<double>(MinCadence))
	{
		return;
	}
	LastNoiseEmitTime = Now;

	const float BaseRange = bIsSprinting ? SprintNoiseRange : (BaseFootstepNoiseRange * (bIsCrouched ? CrouchNoiseMultiplier : 1.0f));
	const float NoiseMult = CarryComponent ? CarryComponent->GetNoiseRadiusMultiplier() : 1.0f;
	const float EffectiveRange = BaseRange * NoiseMult;
	const float Loudness = bIsSprinting ? 1.0f : (bIsCrouched ? (0.45f * CrouchNoiseMultiplier) : 0.45f);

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
	if (bIsInStartMenu || bHasEscaped || bIsDefeated || bIsDyingOrRespawning)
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

	if (bIsInStartMenu || bHasEscaped || bIsDefeated || bIsDyingOrRespawning)
	{
		HeartbeatVignetteFloor = 0.0f;
		if (CurrentMusicDuckMultiplier < 0.999f)
		{
			CurrentMusicDuckMultiplier = FMath::FInterpTo(CurrentMusicDuckMultiplier, 1.0f, 0.25f, 2.2f);
			if (CurrentMusicDuckMultiplier > 0.99f)
			{
				CurrentMusicDuckMultiplier = 1.0f;
			}
			ApplyMusicVolumeOverride(0.15f);
		}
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
		// Smoothly recover music volume back to 1.0x over ~1.5s once safe.
		if (CurrentMusicDuckMultiplier < 0.999f)
		{
			CurrentMusicDuckMultiplier = FMath::FInterpTo(CurrentMusicDuckMultiplier, 1.0f, 0.25f, 2.2f);
			if (CurrentMusicDuckMultiplier > 0.99f)
			{
				CurrentMusicDuckMultiplier = 1.0f;
			}
			ApplyMusicVolumeOverride(0.15f);
		}
		World->GetTimerManager().SetTimer(
			HeartbeatTimerHandle, this, &ABackroomsPlayerCharacter::StepDynamicHeartbeat, 0.25f, false);
		return;
	}

	float NextInterval = 1.0f;
	float Volume = 0.35f;
	float Pitch = 1.0f;
	float TargetMusicDuck = 1.0f;

	if (bSees)
	{
		// Peak panic immediately on sight lock-on regardless of distance; music ducks hard to 0.18x.
		const float CloseBoost = FMath::Clamp((HeartbeatMaxRange - Dist) / 1750.0f, 0.0f, 1.0f);
		NextInterval = FMath::Lerp(0.40f, 0.35f, CloseBoost);
		Volume = 1.45f;
		Pitch = FMath::Lerp(1.12f, 1.18f, CloseBoost);
		TargetMusicDuck = 0.18f;
		HeartbeatVignetteFloor = 0.45f;
		HeartbeatVignetteIntensity = 0.85f;
		StartVignetteTimerIfNeeded();
	}
	else
	{
		// Proximity ramp: 2200 cm (1.05s ~57 BPM, vol 0.35, duck 0.35..1.0) -> 450 cm (0.50s ~120 BPM, vol 1.15, duck 0.35).
		const float T = FMath::Clamp((HeartbeatMaxRange - Dist) / (HeartbeatMaxRange - 450.0f), 0.0f, 1.0f);
		NextInterval = FMath::Lerp(1.05f, 0.50f, T);
		Volume = FMath::Lerp(0.35f, 1.15f, T);
		Pitch = FMath::Lerp(0.95f, 1.08f, T);
		TargetMusicDuck = FMath::Lerp(0.65f, 0.35f, T);
		HeartbeatVignetteFloor = FMath::Lerp(0.0f, 0.12f, T);
		HeartbeatVignetteIntensity = FMath::Max(HeartbeatVignetteIntensity, FMath::Lerp(0.06f, 0.34f, T));
		StartVignetteTimerIfNeeded();
	}

	CurrentMusicDuckMultiplier = FMath::FInterpTo(CurrentMusicDuckMultiplier, TargetMusicDuck, NextInterval, bSees ? 10.0f : 4.5f);
	ApplyMusicVolumeOverride(0.15f);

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
	if (bIsInStartMenu || bHasEscaped || bIsDefeated || bIsDyingOrRespawning || !CanBeDamaged() || !ShouldTakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser) || !FMath::IsFinite(DamageAmount) || DamageAmount <= 0.0f)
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
	if (bIsPaused)
	{
		SetGamePausedState(false);
	}
	CloseAnyOpenGameplayModal();
}

bool ABackroomsPlayerCharacter::CloseAnyOpenGameplayModal()
{
	bool bClosedAny = false;
	if (bIsInspectingEscapeNote || EscapeNoteWidgetInstance)
	{
		CloseEscapeNoteInspect(false);
		bClosedAny = true;
	}
	if (UKeypadWidget* ActiveKeypad = UKeypadWidget::GetActiveKeypad(this))
	{
		ActiveKeypad->CloseKeypad();
		bClosedAny = true;
	}

	TArray<UUserWidget*> HintWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), HintWidgets, UHintInspectWidget::StaticClass(), false);
	for (UUserWidget* Widget : HintWidgets)
	{
		if (UHintInspectWidget* HintInspect = Cast<UHintInspectWidget>(Widget))
		{
			HintInspect->CloseInspect();
			bClosedAny = true;
		}
	}
	return bClosedAny;
}

void ABackroomsPlayerCharacter::SetupAudioMixAndSettings()
{
	if (!MasterSoundMix)
	{
		MasterSoundMix = LoadObject<USoundMix>(nullptr, TEXT("/Game/Sound/Mix/SM_BackroomsMaster.SM_BackroomsMaster"));
	}
	if (!SFXSoundClass)
	{
		SFXSoundClass = LoadObject<USoundClass>(nullptr, TEXT("/Game/Sound/Mix/SC_SFX.SC_SFX"));
	}
	if (!MusicSoundClass)
	{
		MusicSoundClass = LoadObject<USoundClass>(nullptr, TEXT("/Game/Sound/Mix/SC_Music.SC_Music"));
	}
	if (!PauseUIClickSound && CameraGlitchSound)
	{
		PauseUIClickSound = CameraGlitchSound;
	}

	LoadUserSettings();

	if (MasterSoundMix && GetWorld())
	{
		UGameplayStatics::PushSoundMixModifier(GetWorld(), MasterSoundMix);
	}
	ApplySFXVolumeOverride(0.05f);
	ApplyMusicVolumeOverride(0.05f);
	ApplyGraphicsPreset(CurrentGraphicsPreset, false);
}

void ABackroomsPlayerCharacter::LoadUserSettings()
{
	UserSFXVolume = 0.85f;
	UserMusicVolume = 0.65f;
	CurrentGraphicsPreset = 2;

	if (UGameplayStatics::DoesSaveGameExist(UBackroomsUserSettingsSave::DefaultSlotName, UBackroomsUserSettingsSave::DefaultUserIndex))
	{
		if (const UBackroomsUserSettingsSave* Save = Cast<UBackroomsUserSettingsSave>(
			UGameplayStatics::LoadGameFromSlot(UBackroomsUserSettingsSave::DefaultSlotName, UBackroomsUserSettingsSave::DefaultUserIndex)))
		{
			UserSFXVolume = FMath::Clamp(Save->SFXVolume, 0.0f, 1.0f);
			UserMusicVolume = FMath::Clamp(Save->MusicVolume, 0.0f, 1.0f);
			CurrentGraphicsPreset = FMath::Clamp(Save->GraphicsPresetIndex, 0, 2);
		}
	}
	else if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		const int32 Overall = Settings->GetOverallScalabilityLevel();
		if (Overall == 0)
		{
			CurrentGraphicsPreset = 0;
		}
		else if (Overall == 1)
		{
			CurrentGraphicsPreset = 1;
		}
		else
		{
			CurrentGraphicsPreset = 2;
		}
	}
}

void ABackroomsPlayerCharacter::SaveUserSettings() const
{
	if (UBackroomsUserSettingsSave* Save = Cast<UBackroomsUserSettingsSave>(
		UGameplayStatics::CreateSaveGameObject(UBackroomsUserSettingsSave::StaticClass())))
	{
		Save->SFXVolume = UserSFXVolume;
		Save->MusicVolume = UserMusicVolume;
		Save->GraphicsPresetIndex = CurrentGraphicsPreset;
		UGameplayStatics::SaveGameToSlot(Save, UBackroomsUserSettingsSave::DefaultSlotName, UBackroomsUserSettingsSave::DefaultUserIndex);
	}
}

void ABackroomsPlayerCharacter::ApplySFXVolumeOverride(float FadeTime)
{
	if (MasterSoundMix && SFXSoundClass && GetWorld())
	{
		const float Vol = (UserSFXVolume <= 0.001f) ? 0.0f : FMath::Clamp(UserSFXVolume, 0.0f, 1.0f);
		UGameplayStatics::SetSoundMixClassOverride(GetWorld(), MasterSoundMix, SFXSoundClass, Vol, 1.0f, FadeTime, true);
	}
}

void ABackroomsPlayerCharacter::ApplyMusicVolumeOverride(float FadeTime)
{
	if (MasterSoundMix && MusicSoundClass && GetWorld())
	{
		const float EffectiveVol = (UserMusicVolume <= 0.001f)
			? 0.0f
			: FMath::Clamp(UserMusicVolume * CurrentMusicDuckMultiplier, 0.0f, 1.0f);
		UGameplayStatics::SetSoundMixClassOverride(GetWorld(), MasterSoundMix, MusicSoundClass, EffectiveVol, 1.0f, FadeTime, true);
	}
}

void ABackroomsPlayerCharacter::ApplySFXVolume(float NewVolume01, bool bSave)
{
	UserSFXVolume = FMath::Clamp(NewVolume01, 0.0f, 1.0f);
	ApplySFXVolumeOverride(0.05f);
	if (bSave)
	{
		SaveUserSettings();
	}
}

void ABackroomsPlayerCharacter::ApplyMusicVolume(float NewVolume01, bool bSave)
{
	UserMusicVolume = FMath::Clamp(NewVolume01, 0.0f, 1.0f);
	ApplyMusicVolumeOverride(0.05f);
	if (bSave)
	{
		SaveUserSettings();
	}
}

void ABackroomsPlayerCharacter::ApplyGraphicsPreset(int32 PresetIndex, bool bSave)
{
	CurrentGraphicsPreset = FMath::Clamp(PresetIndex, 0, 2);

	int32 DownsampleFactor = 16;
	int32 AllowLumenReflections = 1;

	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		if (CurrentGraphicsPreset == 0)
		{
			// LOW: keep GI=2 (Lumen emissive bounce stays ON!) and PP=2 (exposure, bloom, fringe & all 4 VHS shaders stay intact).
			Settings->SetOverallScalabilityLevel(0);
			Settings->SetGlobalIlluminationQuality(2);
			Settings->SetPostProcessingQuality(2);
			Settings->SetReflectionQuality(0);
			Settings->SetShadowQuality(0);
			Settings->SetAntiAliasingQuality(0);
			Settings->SetTextureQuality(0);
			Settings->SetVisualEffectQuality(0);
			Settings->SetShadingQuality(0);
			Settings->SetViewDistanceQuality(0);
			Settings->SetResolutionScaleNormalized(0.70f);
			DownsampleFactor = 48;
			AllowLumenReflections = 0;
		}
		else if (CurrentGraphicsPreset == 1)
		{
			// MEDIUM: keep GI=2 + PP=2 so walls/carpet stay lit and VHS shaders match HIGH.
			Settings->SetOverallScalabilityLevel(1);
			Settings->SetGlobalIlluminationQuality(2);
			Settings->SetPostProcessingQuality(2);
			Settings->SetReflectionQuality(1);
			Settings->SetShadowQuality(1);
			Settings->SetAntiAliasingQuality(1);
			Settings->SetTextureQuality(1);
			Settings->SetVisualEffectQuality(1);
			Settings->SetShadingQuality(1);
			Settings->SetViewDistanceQuality(1);
			Settings->SetResolutionScaleNormalized(0.85f);
			DownsampleFactor = 32;
			AllowLumenReflections = 0;
		}
		else
		{
			// HIGH: full Lumen GI + reflections + PP=3.
			Settings->SetOverallScalabilityLevel(2);
			Settings->SetGlobalIlluminationQuality(2);
			Settings->SetReflectionQuality(2);
			Settings->SetShadowQuality(2);
			Settings->SetPostProcessingQuality(3);
			Settings->SetAntiAliasingQuality(2);
			Settings->SetTextureQuality(2);
			Settings->SetVisualEffectQuality(2);
			Settings->SetShadingQuality(2);
			Settings->SetViewDistanceQuality(2);
			Settings->SetResolutionScaleNormalized(1.0f);
			DownsampleFactor = 16;
			AllowLumenReflections = 1;
		}

		Settings->ApplySettings(false);
		Settings->ApplyNonResolutionSettings();
		Settings->ApplyResolutionSettings(false);
		if (bSave)
		{
			Settings->SaveSettings();
		}
	}

	// Apply Lumen density & reflections overrides AFTER scalability so they take effect immediately even while paused.
	if (IConsoleVariable* DownsampleCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.ScreenProbeGather.DownsampleFactor")))
	{
		DownsampleCVar->Set(DownsampleFactor, ECVF_SetByConsole);
	}
	if (IConsoleVariable* ReflCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.Reflections.Allow")))
	{
		ReflCVar->Set(AllowLumenReflections, ECVF_SetByConsole);
	}

	if (bSave)
	{
		SaveUserSettings();
	}
	UE_LOG(LogBackrooms, Log, TEXT("Graphics preset applied: %d (GI=2, PP=%d, Downsample=%d, LumenRefl=%d)"),
		CurrentGraphicsPreset, (CurrentGraphicsPreset == 2) ? 3 : 2, DownsampleFactor, AllowLumenReflections);
}

void ABackroomsPlayerCharacter::EnsurePauseMenuCreated()
{
	if (PauseMenuWidgetInstance || !IsLocallyControlled())
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}
	TSubclassOf<UBackroomsPauseMenuWidget> Cls = PauseMenuClass
		? PauseMenuClass
		: TSubclassOf<UBackroomsPauseMenuWidget>(UBackroomsPauseMenuWidget::StaticClass());
	PauseMenuWidgetInstance = CreateWidget<UBackroomsPauseMenuWidget>(PC, Cls);
	if (PauseMenuWidgetInstance)
	{
		PauseMenuWidgetInstance->SetUIClickSound(PauseUIClickSound);
		PauseMenuWidgetInstance->OnResumeRequested.AddDynamic(this, &ABackroomsPlayerCharacter::HandlePauseResumeRequested);
		PauseMenuWidgetInstance->OnQuitRequested.AddDynamic(this, &ABackroomsPlayerCharacter::HandlePauseQuitRequested);
		PauseMenuWidgetInstance->OnSFXVolumeChanged.AddDynamic(this, &ABackroomsPlayerCharacter::HandlePauseSFXChanged);
		PauseMenuWidgetInstance->OnMusicVolumeChanged.AddDynamic(this, &ABackroomsPlayerCharacter::HandlePauseMusicChanged);
		PauseMenuWidgetInstance->OnGraphicsPresetChanged.AddDynamic(this, &ABackroomsPlayerCharacter::HandlePauseGraphicsChanged);
		PauseMenuWidgetInstance->AddToViewport(115);
		PauseMenuWidgetInstance->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ABackroomsPlayerCharacter::TogglePauseMenu()
{
	const double Now = FPlatformTime::Seconds();
	if (Now - LastPauseToggleRealTime < 0.15)
	{
		return;
	}
	LastPauseToggleRealTime = Now;

	if (bIsPaused)
	{
		SetGamePausedState(false);
		return;
	}

	if (bIsInStartMenu || bHasEscaped || bIsDyingOrRespawning || bIsDefeated)
	{
		return;
	}

	// Close keypad or hint inspect modal first instead of stacking Pause on top.
	if (CloseAnyOpenGameplayModal())
	{
		return;
	}

	SetGamePausedState(true);
}

void ABackroomsPlayerCharacter::SetGamePausedState(bool bPause)
{
	UWorld* World = GetWorld();
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!World || !PC)
	{
		return;
	}

	if (bPause && (bIsInStartMenu || bHasEscaped || bIsDyingOrRespawning || bIsDefeated))
	{
		return;
	}

	bIsPaused = bPause;
	LastPauseToggleRealTime = FPlatformTime::Seconds();

	if (bIsPaused)
	{
		CloseEscapeNoteInspect(true);
		StopSprint();
		EnsurePauseMenuCreated();
		if (PauseMenuWidgetInstance)
		{
			PauseMenuWidgetInstance->SyncState(UserSFXVolume, UserMusicVolume, CurrentGraphicsPreset);
			PauseMenuWidgetInstance->SetVisibility(ESlateVisibility::Visible);
		}
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetGameplayHUDVisible(false);
		}
		UGameplayStatics::SetGamePaused(World, true);

		FInputModeGameAndUI Mode;
		if (PauseMenuWidgetInstance)
		{
			Mode.SetWidgetToFocus(PauseMenuWidgetInstance->TakeWidget());
		}
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
	else
	{
		if (PauseMenuWidgetInstance)
		{
			PauseMenuWidgetInstance->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (HUDWidgetInstance && !bIsDyingOrRespawning && !bIsDefeated)
		{
			HUDWidgetInstance->SetGameplayHUDVisible(true);
		}
		UGameplayStatics::SetGamePaused(World, false);

		FInputModeGameOnly Mode;
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = false;
	}
}

void ABackroomsPlayerCharacter::HandlePauseResumeRequested()
{
	SetGamePausedState(false);
}

void ABackroomsPlayerCharacter::HandlePauseQuitRequested()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
	}
}

void ABackroomsPlayerCharacter::HandlePauseSFXChanged(float NewVolume)
{
	ApplySFXVolume(NewVolume, true);
}

void ABackroomsPlayerCharacter::HandlePauseMusicChanged(float NewVolume)
{
	ApplyMusicVolume(NewVolume, true);
}

void ABackroomsPlayerCharacter::HandlePauseGraphicsChanged(int32 PresetIndex)
{
	ApplyGraphicsPreset(PresetIndex, true);
}

void ABackroomsPlayerCharacter::BeginDeathSequence(AActor* DamageCauser)
{
	if (bIsDefeated || bIsDyingOrRespawning)
	{
		return;
	}

	bIsDyingOrRespawning = true;
	CloseEscapeNoteInspect(true);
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
		TM.ClearTimer(CrouchCamTimerHandle);
		TM.ClearTimer(UncrouchRetryTimerHandle);
		TM.ClearTimer(NoteAnimTimerHandle);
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

		// Snap look toward monster's head for the 0.10s kill-scare punch.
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
	if (!MID)
	{
		return;
	}
	const float ClampedW = FMath::Clamp(Weight01, 0.0f, 1.0f);
	auto UpdateCam = [&](UCameraComponent* Cam)
	{
		if (!Cam)
		{
			return;
		}
		for (FWeightedBlendable& Entry : Cam->PostProcessSettings.WeightedBlendables.Array)
		{
			if (Entry.Object == MID)
			{
				Entry.Weight = ClampedW;
				return;
			}
		}
	};
	UpdateCam(CachedCamera.Get());
	if (ActiveStartMenuCamera.IsValid())
	{
		UpdateCam(ActiveStartMenuCamera->GetCameraComponent());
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
	auto ApplyTo = [&](UCameraComponent* Cam)
	{
		if (!Cam)
		{
			return;
		}
		FPostProcessSettings& PP = Cam->PostProcessSettings;
		PP.bOverride_FilmGrainIntensity = (GrainIntensity > 0.001f);
		PP.FilmGrainIntensity = GrainIntensity;
		PP.bOverride_SceneFringeIntensity = (FringeIntensity > 0.001f);
		PP.SceneFringeIntensity = FringeIntensity;
	};
	ApplyTo(CachedCamera.Get());
	if (ActiveStartMenuCamera.IsValid())
	{
		ApplyTo(ActiveStartMenuCamera->GetCameraComponent());
	}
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

	// Reset vitals & force uncrouch cleanly — GameManager state, cages, photo pieces, hints, and lighting remain 100% intact.
	TryRequestUncrouch(true);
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
		PC->ResetIgnoreMoveInput();
		PC->ResetIgnoreLookInput();
		EnableInput(PC);
		EnsureInputMappingContextActive();
		PC->bShowMouseCursor = false;
		FInputModeGameOnly GameMode;
		GameMode.SetConsumeCaptureMouseDown(false);
		PC->SetInputMode(GameMode);
	}
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->PrimaryComponentTick.bCanEverTick = true;
		MoveComp->SetComponentTickEnabled(true);
		if (MoveComp->MovementMode == MOVE_None)
		{
			MoveComp->SetMovementMode(MOVE_Walking);
		}
		RefreshMovementSpeed();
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
	CloseEscapeNoteInspect(true);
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
		TM.ClearTimer(FearShakeTimerHandle);
		TM.ClearTimer(HeartbeatTimerHandle);
		TM.ClearTimer(CrouchCamTimerHandle);
		TM.ClearTimer(UncrouchRetryTimerHandle);
		TM.ClearTimer(NoteAnimTimerHandle);
	}

	RemoveLegacyViewportWidgets();

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetGameplayHUDVisible(false);
		HUDWidgetInstance->HideSignalBlackout();
	}

	float ElapsedSec = 0.0f;
	int32 Placed = 0;
	int32 Total = 4;
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->FreezeRunTimer();
		ElapsedSec = Manager->GetRunElapsedSeconds();
		Placed = Manager->GetPlacedPieceCount();
		Total = Manager->GetTotalRequiredPieces();
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		DisableInput(PC);
		TSubclassOf<UBackroomsDefeatWidget> Cls = DefeatWidgetClass
			? DefeatWidgetClass
			: TSubclassOf<UBackroomsDefeatWidget>(UBackroomsDefeatWidget::StaticClass());
		DefeatWidgetInstance = CreateWidget<UBackroomsDefeatWidget>(PC, Cls);
		if (DefeatWidgetInstance)
		{
			DefeatWidgetInstance->SetUIClickSound(PauseUIClickSound);
			DefeatWidgetInstance->SetRunStats(ElapsedSec, Placed, Total);
			DefeatWidgetInstance->AddToViewport(120);
		}
		FInputModeUIOnly Mode;
		if (DefeatWidgetInstance)
		{
			Mode.SetWidgetToFocus(DefeatWidgetInstance->TakeWidget());
		}
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}

	UE_LOG(LogBackrooms, Log, TEXT("Player defeated — VCR SIGNAL LOST screen displayed (0/%d lives, TIME=%.1fs, FRAME=%d/%d)."),
		MaxLives, ElapsedSec, Placed, Total);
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
	const FString Msg = Ctrl
		? Ctrl->BuildDiagnosticSnapshot(this)
		: FString::Printf(TEXT("[AI] Ctrl=0 | Enemy=%s | Speed=%.0f | Dist=%.0f"),
			*Enemy->GetName(), Enemy->GetVelocity().Size2D(), FVector::Dist2D(Enemy->GetActorLocation(), GetActorLocation()));
	UE_LOG(LogBackrooms, Log, TEXT("%s"), *Msg);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 8.0f, Ctrl ? FColor::Green : FColor::Red, Msg);
	}
#endif
}

void ABackroomsPlayerCharacter::Backrooms_AuditNavMesh()
{
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	if (!NavSys)
	{
		UE_LOG(LogBackrooms, Warning, TEXT("[NAVAUDIT] No UNavigationSystemV1!"));
		return;
	}

	const bool bBuilding = NavSys->IsNavigationBeingBuilt(World);
	++NavAuditAttempts;
	const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	const ABackroomsEnemy* Enemy = Manager ? Cast<ABackroomsEnemy>(Manager->GetActiveEnemy()) : nullptr;
	const FNavAgentProperties Props = Enemy ? Enemy->GetNavAgentPropertiesRef() : FNavAgentProperties::DefaultProperties;
	const ANavigationData* NavData = NavSys->GetNavDataForProps(Props);
	const int32 DirtyAreas = NavSys->GetNumDirtyAreas();
	int32 RunningTasks = -1;
	int32 RemainingTasks = -1;
	if (NavData && NavData->GetGenerator())
	{
		RunningTasks = NavData->GetGenerator()->GetNumRunningBuildTasks();
		RemainingTasks = NavData->GetGenerator()->GetNumRemaningBuildTasks();
	}

	int32 NegOn = 0, NegTot = 0, PosOn = 0, PosTot = 0;
	for (int32 X = -3600; X <= 3600; X += 600)
	{
		for (int32 Y = -3600; Y <= 3600; Y += 600)
		{
			FNavLocation Out;
			const bool bOk = NavSys->ProjectPointToNavigation(FVector(static_cast<float>(X), static_cast<float>(Y), 13.22f), Out, FVector(150.0f, 150.0f, 200.0f), NavData);
			if (X < 0) { ++NegTot; if (bOk) ++NegOn; }
			else { ++PosTot; if (bOk) ++PosOn; }
		}
	}

	UE_LOG(LogBackrooms, Log, TEXT("[NAVAUDIT] Attempt=%d Building=%d Dirty=%d Running=%d Remaining=%d NavData=%s Props=(R=%.1f,H=%.1f,S=%.1f) GridNeg=%d/%d GridPos=%d/%d"),
		NavAuditAttempts, bBuilding ? 1 : 0, DirtyAreas, RunningTasks, RemainingTasks, NavData ? *NavData->GetName() : TEXT("NULL"),
		Props.AgentRadius, Props.AgentHeight, Props.AgentStepHeight, NegOn, NegTot, PosOn, PosTot);

	if (bBuilding && NavAuditAttempts < 8)
	{
		World->GetTimerManager().SetTimer(NavAuditTimerHandle, this, &ABackroomsPlayerCharacter::Backrooms_AuditNavMesh, 2.5f, false);
		return;
	}

	if (NavData)
	{
		TArray<FBox> NavBounds;
		NavSys->GetNavigationBoundsForNavData(*NavData, NavBounds);
		for (int32 i = 0; i < NavBounds.Num(); ++i)
		{
			UE_LOG(LogBackrooms, Log, TEXT("[NAVAUDIT] Bound[%d]=%s"), i, *NavBounds[i].ToString());
		}
		if (const ARecastNavMesh* Recast = Cast<ARecastNavMesh>(NavData))
		{
			const int32 TileCount = Recast->GetNavMeshTilesCount();
			int32 ValidTiles = 0;
			FBox TileUnion(ForceInit);
			for (int32 i = 0; i < TileCount; ++i)
			{
				const FBox TB = Recast->GetNavMeshTileBounds(i);
				if (TB.IsValid)
				{
					++ValidTiles;
					TileUnion += TB;
				}
			}
			UE_LOG(LogBackrooms, Log, TEXT("[NAVAUDIT] RecastTiles=%d Valid=%d FixedPool=%d PoolSize=%d TileSize=%.0f MaxJobs=%d FullyAsync=%d Union=%s"),
				TileCount, ValidTiles, Recast->bFixedTilePoolSize ? 1 : 0, Recast->TilePoolSize, Recast->TileSizeUU,
				Recast->MaxSimultaneousTileGenerationJobsCount, Recast->bDoFullyAsyncNavDataGathering ? 1 : 0,
				ValidTiles > 0 ? *TileUnion.ToString() : TEXT("EMPTY"));
		}
	}

	UE_LOG(LogBackrooms, Log, TEXT("[NAVAUDIT] Grid Map (rows Y=+3600..-3600, cols X=-3600..+3600 step 600):"));
	for (int32 Y = 3600; Y >= -3600; Y -= 600)
	{
		FString Row;
		for (int32 X = -3600; X <= 3600; X += 600)
		{
			FNavLocation Out;
			const bool bOk = NavSys->ProjectPointToNavigation(FVector(static_cast<float>(X), static_cast<float>(Y), 13.22f), Out, FVector(150.0f, 150.0f, 200.0f), NavData);
			Row += bOk ? TEXT("#") : TEXT(".");
		}
		UE_LOG(LogBackrooms, Log, TEXT("[NAVAUDIT] Y=%+5d | %s"), Y, *Row);
	}

	struct FSpot { const TCHAR* Name; FVector Pos; };
	const FSpot Spots[] = {
		{ TEXT("PlayerStart_2"), FVector(-3460.58f, 3441.46f, 13.22f) },
		{ TEXT("BP_Following_C_1"), FVector(572.64f, 384.38f, 13.22f) },
		{ TEXT("BP_PhotoFrameHub"), FVector(-3233.98f, 2320.02f, 13.22f) },
		{ TEXT("Cage_0"), FVector(1100.0f, -2900.0f, 13.22f) },
		{ TEXT("Cage_1"), FVector(3300.0f, 2400.0f, 13.22f) },
		{ TEXT("Cage_2"), FVector(-1700.0f, 3400.0f, 13.22f) },
		{ TEXT("Cage_3"), FVector(-2400.0f, -1500.0f, 13.22f) },
		{ TEXT("ExitGate"), FVector(3321.12f, -4605.21f, 12.13f) },
		{ TEXT("West_XNeg1733"), FVector(-1733.93f, 1528.19f, 13.22f) },
		{ TEXT("East_XPos1892"), FVector(1892.65f, 30.27f, 13.22f) },
		{ TEXT("Corner_NW"), FVector(-3500.0f, 3500.0f, 13.22f) },
		{ TEXT("Corner_SW"), FVector(-3500.0f, -3500.0f, 13.22f) },
		{ TEXT("Corner_NE"), FVector(3500.0f, 3500.0f, 13.22f) },
		{ TEXT("Corner_SE"), FVector(3500.0f, -3500.0f, 13.22f) },
	};
	for (const FSpot& S : Spots)
	{
		FNavLocation Out;
		const bool bOk = NavSys->ProjectPointToNavigation(S.Pos, Out, FVector(220.0f, 220.0f, 200.0f), NavData);
		UE_LOG(LogBackrooms, Log, TEXT("[NAVAUDIT]   %-18s onNav=%d proj=%s"), S.Name, bOk ? 1 : 0, bOk ? *Out.Location.ToCompactString() : TEXT("NONE"));
	}
	if (Enemy)
	{
		if (const ABackroomsEnemyController* Ctrl = Cast<ABackroomsEnemyController>(Enemy->GetController()))
		{
			UE_LOG(LogBackrooms, Log, TEXT("[NAVAUDIT] %s"), *Ctrl->BuildDiagnosticSnapshot(this));
		}
	}
	NavAuditAttempts = 0;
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
		HUDWidgetInstance->SetActiveDebuffText(FText::FromString(TEXT("SLOWED  |  HEAVY AIR")));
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
	if (PieceID != EPhotoPieceID::None && bNoteMeshRaised)
	{
		// Stow note mesh cleanly out of hand so it never overlaps/blocks carried photo pieces.
		StartNoteMeshAnimation(false);
	}
	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetHeldPiece(PieceID);
	}
}

// =====================================================================
// Escape Hint Note (Equip, Toggle Inspect & Self-Clearing Animation)
// =====================================================================

void ABackroomsPlayerCharacter::AttachEquippedNoteToCamera()
{
	if (!EquippedNoteMesh || !CachedCamera.IsValid())
	{
		return;
	}
	EquippedNoteMesh->AttachToComponent(CachedCamera.Get(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	EquippedNoteMesh->SetRelativeLocationAndRotation(NoteStowedRelLoc, NoteStowedRelRot);
	EquippedNoteMesh->SetRelativeScale3D(NoteEquippedScale);
	EquippedNoteMesh->SetVisibility(false);
	EquippedNoteMesh->SetHiddenInGame(true);
	bNoteMeshRaised = false;
}

bool ABackroomsPlayerCharacter::CanOpenEscapeNote() const
{
	if (!bHasEscapeNote || bIsInStartMenu || bIsPaused || bIsDyingOrRespawning || bIsDefeated || bHasEscaped)
	{
		return false;
	}
	if (UKeypadWidget::GetActiveKeypad(this) != nullptr)
	{
		return false;
	}
	TArray<UUserWidget*> HintWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), HintWidgets, UHintInspectWidget::StaticClass(), false);
	for (UUserWidget* Widget : HintWidgets)
	{
		if (const UHintInspectWidget* HintInspect = Cast<UHintInspectWidget>(Widget))
		{
			if (!HintInspect->IsEscapeNoteMode())
			{
				return false;
			}
		}
	}
	return true;
}

void ABackroomsPlayerCharacter::PickupEscapeNote(UStaticMesh* NoteStaticMesh)
{
	bHasEscapeNote = true;
	if (EquippedNoteMesh && NoteStaticMesh)
	{
		EquippedNoteMesh->SetStaticMesh(NoteStaticMesh);
		AttachEquippedNoteToCamera();
	}
	OpenEscapeNoteInspect();
}

void ABackroomsPlayerCharacter::ToggleEscapeNote()
{
	if (!bHasEscapeNote)
	{
		return;
	}
	if (bIsInspectingEscapeNote)
	{
		CloseEscapeNoteInspect(false);
		return;
	}
	if (CanOpenEscapeNote())
	{
		OpenEscapeNoteInspect();
	}
}

void ABackroomsPlayerCharacter::OpenEscapeNoteInspect()
{
	if (!CanOpenEscapeNote())
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	bIsInspectingEscapeNote = true;
	if (EquippedNoteMesh && (!CarryComponent || !CarryComponent->IsCarrying()))
	{
		StartNoteMeshAnimation(true);
	}

	if (!EscapeNoteWidgetInstance)
	{
		EscapeNoteWidgetInstance = CreateWidget<UHintInspectWidget>(PC, UHintInspectWidget::StaticClass());
		if (EscapeNoteWidgetInstance)
		{
			EscapeNoteWidgetInstance->ShowEscapeNoteMode();
			EscapeNoteWidgetInstance->AddToViewport(15);
		}
	}
}

void ABackroomsPlayerCharacter::CloseEscapeNoteInspect(bool bInstantStow)
{
	const bool bWasInspecting = bIsInspectingEscapeNote || (EscapeNoteWidgetInstance != nullptr);
	bIsInspectingEscapeNote = false;

	if (EscapeNoteWidgetInstance)
	{
		UHintInspectWidget* ToClose = EscapeNoteWidgetInstance.Get();
		EscapeNoteWidgetInstance = nullptr;
		ToClose->CloseInspect();
	}

	if (bInstantStow)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(NoteAnimTimerHandle);
		}
		bNoteMeshRaised = false;
		if (EquippedNoteMesh)
		{
			EquippedNoteMesh->SetRelativeLocationAndRotation(NoteStowedRelLoc, NoteStowedRelRot);
			EquippedNoteMesh->SetVisibility(false);
			EquippedNoteMesh->SetHiddenInGame(true);
		}
	}
	else if (bNoteMeshRaised)
	{
		StartNoteMeshAnimation(false);
	}

	if (bWasInspecting && !bInstantStow && !bNoteHintToastShown &&
		!bIsPaused && !bIsDyingOrRespawning && !bIsDefeated && !bHasEscaped && !bIsInStartMenu)
	{
		bNoteHintToastShown = true;
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->ShowToastMessage(FText::FromString(TEXT("PRESS [N] TO READ NOTE")), 3.5f);
		}
	}
}

void ABackroomsPlayerCharacter::NotifyEscapeNoteOverlayClosed()
{
	if (!bIsInspectingEscapeNote)
	{
		return;
	}
	EscapeNoteWidgetInstance = nullptr;
	CloseEscapeNoteInspect(false);
}

void ABackroomsPlayerCharacter::StartNoteMeshAnimation(bool bRaise)
{
	bNoteMeshRaised = bRaise;
	if (!EquippedNoteMesh)
	{
		return;
	}
	if (bRaise)
	{
		EquippedNoteMesh->SetVisibility(true);
		EquippedNoteMesh->SetHiddenInGame(false);
	}
	if (UWorld* World = GetWorld())
	{
		if (!World->GetTimerManager().IsTimerActive(NoteAnimTimerHandle))
		{
			World->GetTimerManager().SetTimer(
				NoteAnimTimerHandle, this, &ABackroomsPlayerCharacter::StepEscapeNoteAnimation, 0.016f, true);
		}
	}
}

void ABackroomsPlayerCharacter::StepEscapeNoteAnimation()
{
	if (!EquippedNoteMesh)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(NoteAnimTimerHandle);
		}
		return;
	}

	constexpr float StepDelta = 0.016f;
	const FVector GoalLoc = bNoteMeshRaised ? NoteRaisedRelLoc : NoteStowedRelLoc;
	const FRotator GoalRot = bNoteMeshRaised ? NoteRaisedRelRot : NoteStowedRelRot;
	const FVector NextLoc = FMath::VInterpTo(EquippedNoteMesh->GetRelativeLocation(), GoalLoc, StepDelta, NoteInterpSpeed);
	const FRotator NextRot = FMath::RInterpTo(EquippedNoteMesh->GetRelativeRotation(), GoalRot, StepDelta, NoteInterpSpeed);
	EquippedNoteMesh->SetRelativeLocationAndRotation(NextLoc, NextRot);

	if (NextLoc.Equals(GoalLoc, 0.25f) && NextRot.Equals(GoalRot, 0.5f))
	{
		EquippedNoteMesh->SetRelativeLocationAndRotation(GoalLoc, GoalRot);
		if (!bNoteMeshRaised)
		{
			EquippedNoteMesh->SetVisibility(false);
			EquippedNoteMesh->SetHiddenInGame(true);
		}
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(NoteAnimTimerHandle);
		}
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
		uint8 Mask = 0;
		if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
		{
			Mask = Manager->GetFilledQuadrantMask();
		}
		HUDWidgetInstance->UpdateFrameProgress(PlacedCount, Mask, TotalCount, bGateOpen);
	}
}

void ABackroomsPlayerCharacter::HandleExitGateOpened()
{
	if (HUDWidgetInstance)
	{
		int32 Placed = 4;
		int32 Total = 4;
		uint8 Mask = 0x0F;
		if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
		{
			Placed = Manager->GetPlacedPieceCount();
			Total = Manager->GetTotalRequiredPieces();
			Mask = Manager->GetFilledQuadrantMask();
		}
		HUDWidgetInstance->UpdateFrameProgress(Placed, Mask, Total, true);
		HUDWidgetInstance->ShowToastMessage(FText::FromString(TEXT("Exit Gate Opened!")), 4.0f);
	}
}

// =====================================================================
// Start Menu ("TAPE 01"), MoviePlayer Intro Handoff & Win ("END OF TAPE")
// =====================================================================

void ABackroomsPlayerCharacter::AttachCamcorderPPToCamera(UCameraComponent* TargetCam)
{
	if (!TargetCam)
	{
		return;
	}
	RemoveCamcorderPPFromCamera(TargetCam);
	FPostProcessSettings& PP = TargetCam->PostProcessSettings;
	if (VHSMID && BaseVHSWeight > 0.0f)
	{
		PP.WeightedBlendables.Array.Add(FWeightedBlendable(BaseVHSWeight, VHSMID));
	}
	if (OldTVMID && BaseOldTVWeight > 0.0f)
	{
		PP.WeightedBlendables.Array.Add(FWeightedBlendable(BaseOldTVWeight, OldTVMID));
	}
	if (GlitchMID)
	{
		PP.WeightedBlendables.Array.Add(FWeightedBlendable(0.0f, GlitchMID));
	}
	PP.bOverride_FilmGrainIntensity = (BaseFilmGrainIntensity > 0.001f);
	PP.FilmGrainIntensity = BaseFilmGrainIntensity;
	PP.bOverride_SceneFringeIntensity = (BaseChromaticAberration > 0.001f);
	PP.SceneFringeIntensity = BaseChromaticAberration;
}

void ABackroomsPlayerCharacter::RemoveCamcorderPPFromCamera(UCameraComponent* TargetCam)
{
	if (!TargetCam)
	{
		return;
	}
	FPostProcessSettings& PP = TargetCam->PostProcessSettings;
	PP.WeightedBlendables.Array.RemoveAll([&](const FWeightedBlendable& Entry)
	{
		return !Entry.Object || Entry.Object == VHSMID || Entry.Object == OldTVMID || Entry.Object == GlitchMID || Entry.Object == NoSignalMID;
	});
	PP.bOverride_FilmGrainIntensity = false;
	PP.bOverride_SceneFringeIntensity = false;
}

void ABackroomsPlayerCharacter::SetEnemyMenuFrozen(bool bFrozen)
{
	if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		if (ABackroomsEnemy* Enemy = Cast<ABackroomsEnemy>(Manager->GetActiveEnemy()))
		{
			if (ABackroomsEnemyController* EnemyCtrl = Cast<ABackroomsEnemyController>(Enemy->GetController()))
			{
				EnemyCtrl->SetMenuFrozen(bFrozen);
			}
		}
	}
}

void ABackroomsPlayerCharacter::PreparePreGameplayFreeze()
{
	bIsInStartMenu = true;
	StopSprint();
	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetGameplayHUDVisible(false);
		HUDWidgetInstance->UpdateHorrorEventCountdown(0.0f, false, FText::GetEmpty());
	}
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		// Reset counters before locking so calling PreparePreGameplayFreeze during MoviePlayer AND OpenStartMenu never stacks ignore count > 1.
		PC->ResetIgnoreMoveInput();
		PC->ResetIgnoreLookInput();
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
	}
	if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		if (AHorrorEventDirector* Director = Cast<AHorrorEventDirector>(Manager->GetActiveEventDirector()))
		{
			Director->StopDirector();
		}
	}
	SetEnemyMenuFrozen(true);
}

void ABackroomsPlayerCharacter::PollIntroMovieFinished()
{
	IGameMoviePlayer* MoviePlayer = GetMoviePlayer();
	if (!MoviePlayer || !MoviePlayer->IsMovieCurrentlyPlaying())
	{
		OpenStartMenu(true);
	}
}

void ABackroomsPlayerCharacter::OpenStartMenu(bool bWithSnapGlitch)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(IntroWaitTimerHandle);
	}
	if (MovieFinishedDelegateHandle.IsValid())
	{
		if (IGameMoviePlayer* MoviePlayer = GetMoviePlayer())
		{
			MoviePlayer->OnMoviePlaybackFinished().Remove(MovieFinishedDelegateHandle);
		}
		MovieFinishedDelegateHandle.Reset();
	}
	if (StartMenuWidgetInstance)
	{
		return;
	}

	PreparePreGameplayFreeze();

	// Locate dedicated atmospheric StartMenuCamera in /Game/Backrooms.
	ActiveStartMenuCamera.Reset();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ACameraActor> It(World); It; ++It)
		{
			if (!IsValid(*It))
			{
				continue;
			}
			bool bMatches = It->ActorHasTag(TEXT("StartMenuCamera")) || It->GetName().Contains(TEXT("StartMenuCamera"));
#if WITH_EDITOR
			bMatches = bMatches || It->GetActorLabel().Contains(TEXT("StartMenuCamera"));
#endif
			if (bMatches)
			{
				ActiveStartMenuCamera = *It;
				break;
			}
		}
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (ActiveStartMenuCamera.IsValid())
	{
		AttachCamcorderPPToCamera(ActiveStartMenuCamera->GetCameraComponent());
		if (PC)
		{
			PC->SetViewTarget(ActiveStartMenuCamera.Get());
		}
	}

	if (PC)
	{
		TSubclassOf<UBackroomsStartMenuWidget> Cls = StartMenuClass
			? StartMenuClass
			: TSubclassOf<UBackroomsStartMenuWidget>(UBackroomsStartMenuWidget::StaticClass());
		StartMenuWidgetInstance = CreateWidget<UBackroomsStartMenuWidget>(PC, Cls);
		if (StartMenuWidgetInstance)
		{
			StartMenuWidgetInstance->SetUIClickSound(PauseUIClickSound);
			StartMenuWidgetInstance->SyncSettingsState(UserSFXVolume, UserMusicVolume, CurrentGraphicsPreset);
			StartMenuWidgetInstance->OnPlayRequested.AddDynamic(this, &ABackroomsPlayerCharacter::HandleStartMenuPlayRequested);
			StartMenuWidgetInstance->OnQuitRequested.AddDynamic(this, &ABackroomsPlayerCharacter::HandleStartMenuQuitRequested);
			StartMenuWidgetInstance->OnSFXVolumeChanged.AddDynamic(this, &ABackroomsPlayerCharacter::HandlePauseSFXChanged);
			StartMenuWidgetInstance->OnMusicVolumeChanged.AddDynamic(this, &ABackroomsPlayerCharacter::HandlePauseMusicChanged);
			StartMenuWidgetInstance->OnGraphicsPresetChanged.AddDynamic(this, &ABackroomsPlayerCharacter::HandlePauseGraphicsChanged);
			StartMenuWidgetInstance->AddToViewport(100);
		}
		FInputModeUIOnly Mode;
		if (StartMenuWidgetInstance)
		{
			Mode.SetWidgetToFocus(StartMenuWidgetInstance->TakeWidget());
		}
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}

	if (bWithSnapGlitch)
	{
		TriggerGlitchBurst(0.35f, 0.85f, 0.45f, 3.2f, 0.65f);
	}
	else
	{
		ScheduleNextAmbientGlitch();
	}
	UE_LOG(LogBackrooms, Log, TEXT("Start Menu (TAPE 01) opened (Camera=%s, SnapGlitch=%d)."),
		ActiveStartMenuCamera.IsValid() ? *ActiveStartMenuCamera->GetName() : TEXT("PlayerView"),
		bWithSnapGlitch ? 1 : 0);
}

void ABackroomsPlayerCharacter::HandleStartMenuPlayRequested()
{
	if (StartMenuWidgetInstance)
	{
		StartMenuWidgetInstance->RemoveFromParent();
		StartMenuWidgetInstance = nullptr;
	}
	if (ActiveStartMenuCamera.IsValid())
	{
		RemoveCamcorderPPFromCamera(ActiveStartMenuCamera->GetCameraComponent());
		ActiveStartMenuCamera.Reset();
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetViewTarget(this);
	}

	TriggerGlitchBurst(0.25f, 0.80f, 0.42f, 2.8f, 0.60f);
	BeginGameplayRun();
}

void ABackroomsPlayerCharacter::HandleStartMenuQuitRequested()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
	}
}

void ABackroomsPlayerCharacter::BeginGameplayRun()
{
	bIsInStartMenu = false;
	bHasEscaped = false;
	bIsPaused = false;
	bIsDyingOrRespawning = false;
	bIsDefeated = false;

	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(World, false);
		FTimerManager& TM = World->GetTimerManager();
		TM.SetTimer(InteractionTraceTimerHandle, this, &ABackroomsPlayerCharacter::UpdateInteractionTrace, InteractionTraceInterval, true);
		TM.SetTimer(StaminaTimerHandle, this, &ABackroomsPlayerCharacter::UpdateStaminaAndMovement, StaminaUpdateInterval, true);
		TM.SetTimer(NoiseTimerHandle, this, &ABackroomsPlayerCharacter::EmitMovementNoise, NoiseReportInterval, true);
		TM.SetTimer(EventCountdownTimerHandle, this, &ABackroomsPlayerCharacter::UpdateEventCountdownHUD, 0.20f, true);
		TM.SetTimer(FearShakeTimerHandle, this, &ABackroomsPlayerCharacter::UpdateFearCameraShake, FearShakeInterval, true);
		TM.SetTimer(HeartbeatTimerHandle, this, &ABackroomsPlayerCharacter::StepDynamicHeartbeat, 0.25f, false);
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->PrimaryComponentTick.bCanEverTick = true;
		MoveComp->SetComponentTickEnabled(true);
		MoveComp->SetMovementMode(MOVE_Walking);
		RefreshMovementSpeed();
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->GetPawn() != this)
		{
			PC->Possess(this);
		}
		PC->SetViewTarget(this);
		PC->ResetIgnoreMoveInput();
		PC->ResetIgnoreLookInput();
		EnableInput(PC);
		EnsureInputMappingContextActive();
		PC->bShowMouseCursor = false;
		FInputModeGameOnly Mode;
		Mode.SetConsumeCaptureMouseDown(false);
		PC->SetInputMode(Mode);
	}
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetGameplayHUDVisible(true);
	}

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->StartGameplayRun();
		if (AHorrorEventDirector* Director = Cast<AHorrorEventDirector>(Manager->GetActiveEventDirector()))
		{
			Director->StartDirector();
		}
	}

	SetEnemyMenuFrozen(false);
	ScheduleNextAmbientGlitch();
	UpdateEventCountdownHUD();
	UE_LOG(LogBackrooms, Log, TEXT("Gameplay run started — timers, Event Director, and Enemy AI active."));
}

void ABackroomsPlayerCharacter::HandlePlayerEscaped()
{
	if (bHasEscaped || bIsDefeated)
	{
		return;
	}
	bHasEscaped = true;
	CloseEscapeNoteInspect(true);
	StopSprint();
	bSprintHeld = false;
	StopFearCameraShake();

	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(InteractionTraceTimerHandle);
		TM.ClearTimer(StaminaTimerHandle);
		TM.ClearTimer(NoiseTimerHandle);
		TM.ClearTimer(EventCountdownTimerHandle);
		TM.ClearTimer(FearShakeTimerHandle);
		TM.ClearTimer(HeartbeatTimerHandle);
		TM.ClearTimer(AmbientGlitchTimerHandle);
		TM.ClearTimer(SlownessTimerHandle);
		TM.ClearTimer(StaminaFreezeTimerHandle);
		TM.ClearTimer(DeathSequenceTimerHandle);
		TM.ClearTimer(ReconnectGlitchTimerHandle);
		TM.ClearTimer(BlackoutStaticTimerHandle);
		TM.ClearTimer(BlackoutGlitchTimerHandle);
		TM.ClearTimer(CrouchCamTimerHandle);
		TM.ClearTimer(UncrouchRetryTimerHandle);
		TM.ClearTimer(NoteAnimTimerHandle);
	}

	// Silence chase/heartbeat ducking cleanly and stop enemy + director.
	CurrentMusicDuckMultiplier = 1.0f;
	ApplyMusicVolumeOverride(0.25f);
	SetEnemyMenuFrozen(true);

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
	}

	float ElapsedSec = 0.0f;
	int32 Placed = 4;
	int32 Total = 4;
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->FreezeRunTimer();
		ElapsedSec = Manager->GetRunElapsedSeconds();
		Placed = Manager->GetPlacedPieceCount();
		Total = Manager->GetTotalRequiredPieces();
		if (AHorrorEventDirector* Director = Cast<AHorrorEventDirector>(Manager->GetActiveEventDirector()))
		{
			Director->StopDirector();
		}
	}

	// Short 0.35s pitched-down tape-stop glitch sound routed to SC_SFX.
	if (CameraGlitchSound)
	{
		if (SFXSoundClass && CameraGlitchSound->SoundClassObject != SFXSoundClass)
		{
			CameraGlitchSound->SoundClassObject = SFXSoundClass;
		}
		UGameplayStatics::PlaySound2D(this, CameraGlitchSound, 0.78f, 0.55f, 0.0f, nullptr, nullptr, true);
	}
	TriggerGlitchBurst(0.35f, 0.65f, 0.35f, 2.4f, 0.0f);

	// Keep live VHS + OldTV feed looking through exit doorway with zero dead-tape blackout.
	SetNoSignalState(0.0f);
	SetBlendableWeight(VHSMID, BaseVHSWeight);
	SetBlendableWeight(OldTVMID, BaseOldTVWeight);

	if (HUDWidgetInstance)
	{
		HUDWidgetInstance->SetGameplayHUDVisible(false);
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		DisableInput(PC);
		TSubclassOf<UBackroomsWinWidget> Cls = WinWidgetClass
			? WinWidgetClass
			: TSubclassOf<UBackroomsWinWidget>(UBackroomsWinWidget::StaticClass());
		WinWidgetInstance = CreateWidget<UBackroomsWinWidget>(PC, Cls);
		if (WinWidgetInstance)
		{
			WinWidgetInstance->SetUIClickSound(PauseUIClickSound);
			WinWidgetInstance->SetRunStats(ElapsedSec, Placed, Total, RemainingLives, MaxLives);
			WinWidgetInstance->AddToViewport(120);
		}
		FInputModeUIOnly Mode;
		if (WinWidgetInstance)
		{
			Mode.SetWidgetToFocus(WinWidgetInstance->TakeWidget());
		}
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}

	UE_LOG(LogBackrooms, Log, TEXT("Player escaped — END OF TAPE screen shown (TIME=%.1fs, FRAME=%d/%d, LIVES=%d/%d)."),
		ElapsedSec, Placed, Total, RemainingLives, MaxLives);
}

void ABackroomsPlayerCharacter::Backrooms_CaptureMenuShots()
{
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FString ShotDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/UIPreview"));
	IFileManager::Get().MakeDirectory(*ShotDir, true);

	// 1. Capture live Start Menu (TAPE 01 / BACKROOMS) over StartMenuCamera + GPU VHS/OldTV
	if (!StartMenuWidgetInstance)
	{
		OpenStartMenu(false);
	}
	const FString StartPath = ShotDir / TEXT("01_StartMenu.png");
	const FString DefeatPath = ShotDir / TEXT("02_Defeat.png");
	const FString WinPath = ShotDir / TEXT("03_Win.png");

	FTimerManager& TM = World->GetTimerManager();
	for (FTimerHandle& Handle : MenuShotTimerHandles)
	{
		TM.ClearTimer(Handle);
	}
	TM.SetTimer(MenuShotTimerHandles[0], FTimerDelegate::CreateWeakLambda(this, [StartPath]()
	{
		FScreenshotRequest::RequestScreenshot(StartPath, true, false);
	}), 0.8f, false);

	// 2. Switch to Defeat Screen (NO SIGNAL / SIGNAL LOST) over live GPU dead-tape shader
	TM.SetTimer(MenuShotTimerHandles[1], FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (StartMenuWidgetInstance)
		{
			StartMenuWidgetInstance->RemoveFromParent();
			StartMenuWidgetInstance = nullptr;
		}
		if (ActiveStartMenuCamera.IsValid())
		{
			RemoveCamcorderPPFromCamera(ActiveStartMenuCamera->GetCameraComponent());
			ActiveStartMenuCamera.Reset();
		}
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			PC->SetViewTarget(this);
		}
		SetNoSignalState(1.0f);
		SetBlendableWeight(VHSMID, 0.90f);
		SetBlendableWeight(OldTVMID, 0.95f);
		SetGlitchMaterialBlend(0.32f, 0.65f, 1.35f, 0.16f);
		bIsDefeated = false;
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetGameplayHUDVisible(false);
		}
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			DefeatWidgetInstance = CreateWidget<UBackroomsDefeatWidget>(PC, UBackroomsDefeatWidget::StaticClass());
			if (DefeatWidgetInstance)
			{
				DefeatWidgetInstance->SetRunStats(222.0f, 2, 4);
				DefeatWidgetInstance->AddToViewport(120);
			}
		}
	}), 1.7f, false);

	TM.SetTimer(MenuShotTimerHandles[2], FTimerDelegate::CreateWeakLambda(this, [DefeatPath]()
	{
		FScreenshotRequest::RequestScreenshot(DefeatPath, true, false);
	}), 2.5f, false);

	// 3. Switch to Win Screen (END OF TAPE / TAPE RECOVERED) looking at live exit doorway
	TM.SetTimer(MenuShotTimerHandles[3], FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (DefeatWidgetInstance)
		{
			DefeatWidgetInstance->RemoveFromParent();
			DefeatWidgetInstance = nullptr;
		}
		SetNoSignalState(0.0f);
		SetBlendableWeight(VHSMID, BaseVHSWeight);
		SetBlendableWeight(OldTVMID, BaseOldTVWeight);
		SetGlitchMaterialBlend(0.0f, 0.25f, 0.85f, 0.08f);
		if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
		{
			if (AExitGate* Gate = Cast<AExitGate>(Manager->GetRegisteredExitGateActor()))
			{
				Gate->OpenGate();
				const FVector CamPos = Gate->GetActorLocation() - Gate->GetActorForwardVector() * 240.0f + FVector(0.0f, 0.0f, 130.0f);
				const FRotator LookRot = ((Gate->GetActorLocation() + FVector(0.0f, 0.0f, 125.0f)) - CamPos).Rotation();
				SetActorLocation(CamPos, false, nullptr, ETeleportType::TeleportPhysics);
				if (APlayerController* PC = Cast<APlayerController>(GetController()))
				{
					PC->SetControlRotation(LookRot);
				}
			}
		}
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			WinWidgetInstance = CreateWidget<UBackroomsWinWidget>(PC, UBackroomsWinWidget::StaticClass());
			if (WinWidgetInstance)
			{
				WinWidgetInstance->SetRunStats(314.0f, 4, 4, 2, 3);
				WinWidgetInstance->AddToViewport(120);
			}
		}
	}), 3.4f, false);

	TM.SetTimer(MenuShotTimerHandles[4], FTimerDelegate::CreateWeakLambda(this, [WinPath]()
	{
		FScreenshotRequest::RequestScreenshot(WinPath, true, false);
	}), 4.3f, false);

	TM.SetTimer(MenuShotTimerHandles[5], FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(GetController()), EQuitPreference::Quit, false);
	}), 5.2f, false);
#endif
}

void ABackroomsPlayerCharacter::Backrooms_CaptureItchShots()
{
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FString ShotDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/ItchShowcase"));
	IFileManager::Get().MakeDirectory(*ShotDir, true);

	FTimerManager& TM = World->GetTimerManager();
	for (FTimerHandle& Handle : MenuShotTimerHandles)
	{
		TM.ClearTimer(Handle);
	}
	for (FTimerHandle& Handle : ItchShotTimerHandles)
	{
		TM.ClearTimer(Handle);
	}

	auto CaptureAt = [this, &TM](int32 Slot, float Delay, const FString& Path)
	{
		TM.SetTimer(ItchShotTimerHandles[Slot], FTimerDelegate::CreateWeakLambda(this, [Path]()
		{
			FScreenshotRequest::RequestScreenshot(Path, true, false);
		}), Delay, false);
	};

	auto ScheduleStep = [this, &TM](int32 Slot, float Delay, TFunction<void()> Fn)
	{
		TM.SetTimer(ItchShotTimerHandles[Slot], FTimerDelegate::CreateWeakLambda(this, MoveTemp(Fn)), Delay, false);
	};

	auto PlaceCameraLookingAt = [this](const FVector& DesiredEyePos, const FVector& LookTarget)
	{
		const float EyeOffsetZ = CachedCamera.IsValid() ? CachedCamera->GetRelativeLocation().Z : 60.0f;
		const FVector ActorPos(DesiredEyePos.X, DesiredEyePos.Y, DesiredEyePos.Z - EyeOffsetZ);
		SetActorLocation(ActorPos, false, nullptr, ETeleportType::TeleportPhysics);
		const FRotator LookRot = (LookTarget - DesiredEyePos).Rotation();
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			PC->SetViewTarget(this);
			PC->SetControlRotation(LookRot);
		}
	};

	auto FindClearEyePos = [this, World](const FVector& TargetCenter, const FVector& PreferredDir, float MinDist, float MaxDist, float EyeZ, const AActor* IgnoreA) -> FVector
	{
		const FVector BaseDir = FVector(PreferredDir.X, PreferredDir.Y, 0.0f).GetSafeNormal();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ItchShotLOS), false, this);
		if (IgnoreA)
		{
			Params.AddIgnoredActor(IgnoreA);
		}
		// Sample rings prioritizing preferred facing direction first.
		const float AnglesDeg[] = { 0, 20, -20, 40, -40, 65, -65, 90, -90, 120, -120, 150, -150, 180 };
		const float Dists[] = { MaxDist, (MinDist + MaxDist) * 0.5f, MinDist };
		for (float Dist : Dists)
		{
			for (float Deg : AnglesDeg)
			{
				const FVector Dir = BaseDir.RotateAngleAxis(Deg, FVector::UpVector);
				const FVector CandEye(TargetCenter.X + Dir.X * Dist, TargetCenter.Y + Dir.Y * Dist, EyeZ);
				FHitResult Hit;
				const bool bBlocked = World->LineTraceSingleByChannel(Hit, CandEye, TargetCenter, ECC_Visibility, Params);
				if (!bBlocked)
				{
					// Also make sure camera is not jammed right behind a wall.
					FHitResult BackHit;
					if (!World->LineTraceSingleByChannel(BackHit, CandEye, CandEye + Dir * 30.0f, ECC_Visibility, Params))
					{
						return CandEye;
					}
				}
			}
		}
		return FVector(TargetCenter.X + BaseDir.X * MinDist, TargetCenter.Y + BaseDir.Y * MinDist, EyeZ);
	};

	TSharedPtr<TWeakObjectPtr<UKeypadWidget>> ActiveShotKeypad = MakeShared<TWeakObjectPtr<UKeypadWidget>>();

	// 1. Start Menu (TAPE 01 / BACKROOMS)
	if (!StartMenuWidgetInstance)
	{
		OpenStartMenu(false);
	}
	CaptureAt(0, 0.9f, ShotDir / TEXT("01_StartMenu.png"));

	// 2. Fallen Survivor Note on carpet near PlayerStart_2 (live camcorder HUD + prompt)
	ScheduleStep(1, 1.5f, [this, PlaceCameraLookingAt]()
	{
		if (StartMenuWidgetInstance)
		{
			StartMenuWidgetInstance->RemoveFromParent();
			StartMenuWidgetInstance = nullptr;
		}
		if (ActiveStartMenuCamera.IsValid())
		{
			RemoveCamcorderPPFromCamera(ActiveStartMenuCamera->GetCameraComponent());
			ActiveStartMenuCamera.Reset();
		}
		BeginGameplayRun();
		if (UWorld* W = GetWorld())
		{
			W->GetTimerManager().ClearTimer(InteractionTraceTimerHandle);
			W->GetTimerManager().ClearTimer(EventCountdownTimerHandle);
			W->GetTimerManager().ClearTimer(AmbientGlitchTimerHandle);
			W->GetTimerManager().ClearTimer(GlitchEffectTimerHandle);
			W->GetTimerManager().ClearTimer(HeartbeatTimerHandle);
			W->GetTimerManager().ClearTimer(FearShakeTimerHandle);
		}
		if (const ABackroomsGameManager* Mgr = ABackroomsGameManager::Get(this))
		{
			if (AHorrorEventDirector* Dir = Cast<AHorrorEventDirector>(Mgr->GetActiveEventDirector()))
			{
				Dir->StopDirector();
			}
		}
		SetEnemyMenuFrozen(true);
		StopFearCameraShake();
		SetNoSignalState(0.0f);
		SetBlendableWeight(VHSMID, BaseVHSWeight);
		SetBlendableWeight(OldTVMID, BaseOldTVWeight);
		SetGlitchMaterialBlend(0.0f, 0.25f, 0.85f, 0.08f);
		ApplyBaseCamcorderPP();
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetGameplayHUDVisible(true);
			HUDWidgetInstance->UpdateHorrorEventCountdown(42.0f, false, FText::GetEmpty());
			HUDWidgetInstance->SetInteractionPrompt(FText::FromString(TEXT("[E] PICK UP NOTE")));
		}
		for (TActorIterator<AEscapeHintNote> It(GetWorld()); It; ++It)
		{
			if (IsValid(*It))
			{
				const FVector NoteLoc = It->GetActorLocation();
				const FVector EyePos(NoteLoc.X - 210.0f, NoteLoc.Y + 45.0f, NoteLoc.Z + 118.0f);
				PlaceCameraLookingAt(EyePos, NoteLoc + FVector(35.0f, 0.0f, 18.0f));
				break;
			}
		}
	});
	CaptureAt(2, 2.2f, ShotDir / TEXT("02_FallenNote_Spawn.png"));

	// 3. Reading Survivor Note overlay
	ScheduleStep(3, 2.8f, [this]()
	{
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetInteractionPrompt(FText::GetEmpty());
		}
		for (TActorIterator<AEscapeHintNote> It(GetWorld()); It; ++It)
		{
			if (IsValid(*It))
			{
				PickupEscapeNote(It->EquippedNoteMeshAsset ? It->EquippedNoteMeshAsset.Get() : nullptr);
				It->SetActorHiddenInGame(true);
				break;
			}
		}
	});
	CaptureAt(4, 3.6f, ShotDir / TEXT("03_SurvivorNote_Read.png"));

	// 4. Scratched Wall Hint (gouged drywall passcode)
	ScheduleStep(5, 4.2f, [this, PlaceCameraLookingAt]()
	{
		CloseEscapeNoteInspect(true);
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetGameplayHUDVisible(true);
			HUDWidgetInstance->UpdateHorrorEventCountdown(39.0f, false, FText::GetEmpty());
			HUDWidgetInstance->SetInteractionPrompt(FText::FromString(TEXT("[E] Inspect Wall Scratches")));
		}
		for (TActorIterator<AHintActor> It(GetWorld()); It; ++It)
		{
			if (IsValid(*It) && !It->HintData.NumericCode.IsEmpty())
			{
				const FVector HLoc = It->GetActorLocation();
				const FVector HFwd = It->GetActorForwardVector().GetSafeNormal2D();
				const FVector EyePos = HLoc + HFwd * 155.0f + FVector(0.0f, 0.0f, 8.0f);
				PlaceCameraLookingAt(EyePos, HLoc);
				break;
			}
		}
	});
	CaptureAt(6, 4.9f, ShotDir / TEXT("04_WallHint_Scratched.png"));

	// 5. Locked Cage (clear 3/4 view showing barred cage + keypad)
	ScheduleStep(7, 5.5f, [this, PlaceCameraLookingAt, FindClearEyePos]()
	{
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetInteractionPrompt(FText::FromString(TEXT("[E] Enter Passcode")));
			HUDWidgetInstance->UpdateHorrorEventCountdown(35.0f, false, FText::GetEmpty());
		}
		ALockedCage* BestCage = nullptr;
		for (TActorIterator<ALockedCage> It(GetWorld()); It; ++It)
		{
			if (IsValid(*It))
			{
				if (It->CageID == ECageID::Cage3)
				{
					BestCage = *It;
					break;
				}
				if (!BestCage)
				{
					BestCage = *It;
				}
			}
		}
		if (BestCage)
		{
			const FVector CageCenter = BestCage->GetActorLocation() + FVector(0.0f, 0.0f, 95.0f);
			const FVector PrefDir = BestCage->KeypadMesh
				? (BestCage->KeypadMesh->GetComponentLocation() - BestCage->GetActorLocation()).GetSafeNormal2D()
				: BestCage->GetActorForwardVector().GetSafeNormal2D();
			const FVector EyePos = FindClearEyePos(CageCenter, PrefDir, 220.0f, 310.0f, BestCage->GetActorLocation().Z + 145.0f, BestCage);
			PlaceCameraLookingAt(EyePos, CageCenter - FVector(0.0f, 0.0f, 15.0f));
		}
	});
	CaptureAt(8, 6.2f, ShotDir / TEXT("05_LockedCage.png"));

	// 6. LOCK ACCESS VCR Keypad over the locked cage
	ScheduleStep(9, 6.8f, [this, ActiveShotKeypad]()
	{
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetInteractionPrompt(FText::GetEmpty());
			HUDWidgetInstance->SetGameplayHUDVisible(false);
		}
		ALockedCage* BestCage = nullptr;
		for (TActorIterator<ALockedCage> It(GetWorld()); It; ++It)
		{
			if (IsValid(*It))
			{
				if (It->CageID == ECageID::Cage3) { BestCage = *It; break; }
				if (!BestCage) { BestCage = *It; }
			}
		}
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (UKeypadWidget* KP = CreateWidget<UKeypadWidget>(PC, UKeypadWidget::StaticClass()))
			{
				KP->AddToViewport(15);
				if (BestCage)
				{
					KP->InitializeForCage(BestCage);
				}
				KP->AppendDigit(TEXT("6"));
				KP->AppendDigit(TEXT("2"));
				*ActiveShotKeypad = KP;
			}
		}
	});
	CaptureAt(10, 7.5f, ShotDir / TEXT("06_Keypad_LockAccess.png"));

	// 7. Wall-mounted 2x2 Photo Frame Hub (2/4 pieces placed!)
	ScheduleStep(11, 8.1f, [this, ActiveShotKeypad, PlaceCameraLookingAt]()
	{
		if (ActiveShotKeypad->IsValid())
		{
			ActiveShotKeypad->Get()->CloseKeypad();
			ActiveShotKeypad->Reset();
		}
		if (ABackroomsGameManager* Mgr = ABackroomsGameManager::Get(this))
		{
			Mgr->RegisterPhotoPiecePlaced(EPhotoPieceID::Piece1);
			Mgr->RegisterPhotoPiecePlaced(EPhotoPieceID::Piece2);
			if (APhotoFrameHub* Hub = Cast<APhotoFrameHub>(Mgr->GetRegisteredHubActor()))
			{
				Hub->RefreshSlotMaterials();
				if (Hub->Slot1Mesh) { Hub->Slot1Mesh->SetVisibility(true); Hub->Slot1Mesh->SetHiddenInGame(false); }
				if (Hub->Slot2Mesh) { Hub->Slot2Mesh->SetVisibility(true); Hub->Slot2Mesh->SetHiddenInGame(false); }
				if (Hub->Guide1Mesh) { Hub->Guide1Mesh->SetVisibility(false); Hub->Guide1Mesh->SetHiddenInGame(true); }
				if (Hub->Guide2Mesh) { Hub->Guide2Mesh->SetVisibility(false); Hub->Guide2Mesh->SetHiddenInGame(true); }
				const FVector Target = Hub->FrameMesh ? Hub->FrameMesh->GetComponentLocation() : (Hub->GetActorLocation() + FVector(0.0f, 0.0f, 115.0f));
				const FVector HFwd = Hub->GetActorForwardVector().GetSafeNormal2D();
				const FVector EyePos = Target + HFwd * 225.0f;
				PlaceCameraLookingAt(EyePos, Target);
			}
		}
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetGameplayHUDVisible(true);
			HUDWidgetInstance->UpdateHorrorEventCountdown(28.0f, false, FText::GetEmpty());
			HUDWidgetInstance->SetInteractionPrompt(FText::FromString(TEXT("FRAME  2 / 4  -  FIND REMAINING PIECES")));
		}
	});
	CaptureAt(12, 8.8f, ShotDir / TEXT("07_PhotoFrameHub.png"));

	// 8. Backrooms Entity looming down corridor
	ScheduleStep(13, 9.4f, [this, PlaceCameraLookingAt, FindClearEyePos]()
	{
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetInteractionPrompt(FText::GetEmpty());
			HUDWidgetInstance->UpdateHorrorEventCountdown(14.0f, false, FText::GetEmpty());
		}
		if (const ABackroomsGameManager* Mgr = ABackroomsGameManager::Get(this))
		{
			if (AActor* Enemy = Mgr->GetActiveEnemy())
			{
				const FVector EL = Enemy->GetActorLocation();
				const FVector EFwd = Enemy->GetActorForwardVector().GetSafeNormal2D();
				const FVector AimPos = EL + FVector(0.0f, 0.0f, 35.0f);
				const FVector EyePos = FindClearEyePos(AimPos, EFwd, 340.0f, 520.0f, EL.Z + 12.0f, Enemy);
				PlaceCameraLookingAt(EyePos, AimPos);
			}
		}
	});
	CaptureAt(14, 10.2f, ShotDir / TEXT("08_EntityEncounter.png"));

	// 9. Locked Exit Door with NEW Red Indicator Light Fixture
	ScheduleStep(15, 10.8f, [this, PlaceCameraLookingAt]()
	{
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetInteractionPrompt(FText::GetEmpty());
			HUDWidgetInstance->UpdateHorrorEventCountdown(21.0f, false, FText::GetEmpty());
		}
		if (const ABackroomsGameManager* Mgr = ABackroomsGameManager::Get(this))
		{
			if (AExitGate* Gate = Cast<AExitGate>(Mgr->GetRegisteredExitGateActor()))
			{
				Gate->UpdateIndicatorLightState(false);
				const FVector GL = Gate->GetActorLocation();
				const FVector GFwd = Gate->GetActorForwardVector().GetSafeNormal2D();
				const FVector EyePos = GL - GFwd * 285.0f + FVector(0.0f, 0.0f, 158.0f);
				PlaceCameraLookingAt(EyePos, GL + FVector(0.0f, 0.0f, 168.0f));
			}
		}
	});
	CaptureAt(16, 11.6f, ShotDir / TEXT("09_ExitDoor_RedLight.png"));

	// 10. Win Screen (END OF TAPE / TAPE RECOVERED) with NEW Green Indicator Light above open door
	ScheduleStep(17, 12.2f, [this, PlaceCameraLookingAt]()
	{
		if (HUDWidgetInstance)
		{
			HUDWidgetInstance->SetGameplayHUDVisible(false);
		}
		if (const ABackroomsGameManager* Mgr = ABackroomsGameManager::Get(this))
		{
			if (AExitGate* Gate = Cast<AExitGate>(Mgr->GetRegisteredExitGateActor()))
			{
				Gate->OpenGate();
				const FVector GL = Gate->GetActorLocation();
				const FVector GFwd = Gate->GetActorForwardVector().GetSafeNormal2D();
				const FVector EyePos = GL - GFwd * 285.0f + FVector(0.0f, 0.0f, 158.0f);
				PlaceCameraLookingAt(EyePos, GL + FVector(0.0f, 0.0f, 168.0f));
			}
		}
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			WinWidgetInstance = CreateWidget<UBackroomsWinWidget>(PC, UBackroomsWinWidget::StaticClass());
			if (WinWidgetInstance)
			{
				WinWidgetInstance->SetRunStats(314.0f, 4, 4, 2, 3);
				WinWidgetInstance->AddToViewport(120);
			}
		}
	});
	CaptureAt(18, 13.4f, ShotDir / TEXT("10_Win_TapeRecovered.png"));

	// 11. Defeat Screen (NO SIGNAL / SIGNAL LOST)
	ScheduleStep(19, 14.0f, [this]()
	{
		if (WinWidgetInstance)
		{
			WinWidgetInstance->RemoveFromParent();
			WinWidgetInstance = nullptr;
		}
		SetNoSignalState(1.0f);
		SetBlendableWeight(VHSMID, 0.90f);
		SetBlendableWeight(OldTVMID, 0.95f);
		SetGlitchMaterialBlend(0.32f, 0.65f, 1.35f, 0.16f);
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			DefeatWidgetInstance = CreateWidget<UBackroomsDefeatWidget>(PC, UBackroomsDefeatWidget::StaticClass());
			if (DefeatWidgetInstance)
			{
				DefeatWidgetInstance->SetRunStats(222.0f, 2, 4);
				DefeatWidgetInstance->AddToViewport(120);
			}
		}
	});
	CaptureAt(20, 14.8f, ShotDir / TEXT("11_Defeat_SignalLost.png"));

	ScheduleStep(21, 15.6f, [this]()
	{
		UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(GetController()), EQuitPreference::Quit, false);
	});
#endif
}

// =====================================================================
// Grounded Crouch & Stealth Cover (Zero Tick)
// =====================================================================

FVector ABackroomsPlayerCharacter::GetPawnViewLocation() const
{
	if (CachedCamera.IsValid())
	{
		return CachedCamera->GetComponentLocation();
	}
	return Super::GetPawnViewLocation();
}

bool ABackroomsPlayerCharacter::CanStandUp() const
{
	UWorld* World = GetWorld();
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!World || !Cap || !MoveComp)
	{
		return true;
	}
	if (!bIsCrouched)
	{
		return true;
	}

	const float CurrentHH = Cap->GetScaledCapsuleHalfHeight();
	const float StandHH = StandingCapsuleHalfHeight * Cap->GetShapeScale();
	const float Radius = Cap->GetScaledCapsuleRadius() * 0.96f;
	const float HeightDelta = FMath::Max(0.0f, StandHH - CurrentHH);
	if (HeightDelta <= 0.5f)
	{
		return true;
	}

	// Test full standing capsule shifted upward so feet stay clear of the floor (+2 cm margin).
	const FVector StandCenter = GetActorLocation() + FVector(0.0f, 0.0f, HeightDelta + 2.0f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BackroomsCrouchClearance), false, this);
	if (CarryComponent && IsValid(CarryComponent->GetCarriedPieceActor()))
	{
		Params.AddIgnoredActor(CarryComponent->GetCarriedPieceActor());
	}

	return !World->OverlapBlockingTestByChannel(
		StandCenter, FQuat::Identity, ECC_WorldStatic,
		FCollisionShape::MakeCapsule(Radius, StandHH * 0.96f), Params);
}

void ABackroomsPlayerCharacter::TryRequestCrouch()
{
	if (bIsInStartMenu || bIsPaused || bHasEscaped || bIsDefeated || bIsDyingOrRespawning || UKeypadWidget::GetActiveKeypad(this))
	{
		return;
	}
	bWantsToUncrouch = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UncrouchRetryTimerHandle);
	}
	if (bIsSprinting)
	{
		bIsSprinting = false;
		bSprintHeld = false;
		RefreshMovementSpeed();
	}
	if (!bIsCrouched)
	{
		Crouch();
	}
}

void ABackroomsPlayerCharacter::TryRequestUncrouch(bool bForceInstant)
{
	if (bForceInstant)
	{
		bHoldCrouchActive = false;
		bWantsToUncrouch = false;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(UncrouchRetryTimerHandle);
			World->GetTimerManager().ClearTimer(CrouchCamTimerHandle);
		}
		if (bIsCrouched)
		{
			UnCrouch();
		}
		if (CachedCamera.IsValid())
		{
			CachedCamera->SetRelativeLocation(SavedCameraRelLoc);
			TargetCrouchCamRelZ = SavedCameraRelLoc.Z;
		}
		return;
	}

	if (!bIsCrouched)
	{
		return;
	}

	if (CanStandUp())
	{
		bWantsToUncrouch = false;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(UncrouchRetryTimerHandle);
		}
		UnCrouch();
	}
	else
	{
		bWantsToUncrouch = true;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				UncrouchRetryTimerHandle, this, &ABackroomsPlayerCharacter::RetryPendingUncrouch, 0.10f, true);
		}
	}
}

void ABackroomsPlayerCharacter::RetryPendingUncrouch()
{
	if (!bWantsToUncrouch || !bIsCrouched || bHoldCrouchActive || bIsDefeated || bIsDyingOrRespawning)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(UncrouchRetryTimerHandle);
		}
		return;
	}

	if (CanStandUp())
	{
		bWantsToUncrouch = false;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(UncrouchRetryTimerHandle);
		}
		UnCrouch();
	}
}

void ABackroomsPlayerCharacter::ToggleCrouch()
{
	if (bIsInStartMenu || bIsPaused || bHasEscaped || bIsDefeated || bIsDyingOrRespawning || UKeypadWidget::GetActiveKeypad(this))
	{
		return;
	}
	if (bIsCrouched && !bWantsToUncrouch)
	{
		TryRequestUncrouch(false);
	}
	else
	{
		TryRequestCrouch();
	}
}

void ABackroomsPlayerCharacter::StartHoldCrouch()
{
	if (bIsInStartMenu || bIsPaused || bHasEscaped || bIsDefeated || bIsDyingOrRespawning || UKeypadWidget::GetActiveKeypad(this))
	{
		return;
	}
	bHoldCrouchActive = true;
	TryRequestCrouch();
}

void ABackroomsPlayerCharacter::StopHoldCrouch()
{
	bHoldCrouchActive = false;
	TryRequestUncrouch(false);
}

void ABackroomsPlayerCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (!CachedCamera.IsValid() || bIsDyingOrRespawning || bIsDefeated)
	{
		return;
	}
	// Cancel instant capsule-center shift so world eye height eases smoothly over CrouchTransitionDuration.
	FVector RelLoc = CachedCamera->GetRelativeLocation();
	RelLoc.Z += ScaledHalfHeightAdjust;
	CachedCamera->SetRelativeLocation(RelLoc);

	const float TargetRelZ = SavedCameraRelLoc.Z + (ScaledHalfHeightAdjust - CrouchCameraDropZ);
	StartCrouchCameraInterp(TargetRelZ);
}

void ABackroomsPlayerCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (!CachedCamera.IsValid() || bIsDyingOrRespawning || bIsDefeated)
	{
		return;
	}
	FVector RelLoc = CachedCamera->GetRelativeLocation();
	RelLoc.Z -= ScaledHalfHeightAdjust;
	CachedCamera->SetRelativeLocation(RelLoc);

	StartCrouchCameraInterp(SavedCameraRelLoc.Z);
}

void ABackroomsPlayerCharacter::StartCrouchCameraInterp(float TargetRelZ)
{
	TargetCrouchCamRelZ = TargetRelZ;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			CrouchCamTimerHandle, this, &ABackroomsPlayerCharacter::StepCrouchCamera, 0.016f, true);
	}
}

void ABackroomsPlayerCharacter::StepCrouchCamera()
{
	if (!CachedCamera.IsValid() || bIsDyingOrRespawning || bIsDefeated)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(CrouchCamTimerHandle);
		}
		return;
	}

	constexpr float StepDelta = 0.016f;
	const float InterpSpeed = 4.0f / FMath::Max(0.05f, CrouchTransitionDuration);
	FVector RelLoc = CachedCamera->GetRelativeLocation();
	RelLoc.Z = FMath::FInterpTo(RelLoc.Z, TargetCrouchCamRelZ, StepDelta, InterpSpeed);
	if (FMath::Abs(RelLoc.Z - TargetCrouchCamRelZ) <= 0.15f)
	{
		RelLoc.Z = TargetCrouchCamRelZ;
		CachedCamera->SetRelativeLocation(RelLoc);
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(CrouchCamTimerHandle);
		}
		return;
	}
	CachedCamera->SetRelativeLocation(RelLoc);
}
