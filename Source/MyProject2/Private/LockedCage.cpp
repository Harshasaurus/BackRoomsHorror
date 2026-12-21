#include "LockedCage.h"
#include "BackroomsGameManager.h"
#include "KeypadWidget.h"
#include "MyProject2.h"
#include "PhotoPieceActor.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ALockedCage::ALockedCage()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	CageBodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CageBodyMesh"));
	CageBodyMesh->SetupAttachment(Root);
	CageBodyMesh->SetRelativeLocation(FVector(-62.0f, 0.0f, 90.0f));
	CageBodyMesh->SetRelativeScale3D(FVector(0.18f, 1.4f, 1.8f));

	DoorPivot = CreateDefaultSubobject<USceneComponent>(TEXT("DoorPivot"));
	DoorPivot->SetupAttachment(Root);
	DoorPivot->SetRelativeLocation(FVector(72.0f, -60.0f, 90.0f));

	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
	DoorMesh->SetupAttachment(DoorPivot);
	DoorMesh->SetRelativeLocation(FVector(0.0f, 60.0f, 0.0f));
	DoorMesh->SetRelativeScale3D(FVector(0.08f, 1.2f, 1.75f));
	// Prevent swinging door leaf from shoving the player capsule on unlock; CageDoorBlocker enforces locked blocking.
	DoorMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	KeypadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("KeypadMesh"));
	KeypadMesh->SetupAttachment(Root);
	KeypadMesh->SetRelativeLocation(FVector(82.0f, 75.0f, 125.0f));
	KeypadMesh->SetRelativeScale3D(FVector(0.08f, 0.25f, 0.35f));

	KeypadScreenMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("KeypadScreenMesh"));
	KeypadScreenMesh->SetupAttachment(KeypadMesh);
	KeypadScreenMesh->SetRelativeLocation(FVector::ZeroVector);
	KeypadScreenMesh->SetRelativeRotation(FRotator::ZeroRotator);
	KeypadScreenMesh->SetRelativeScale3D(FVector::OneVector);
	KeypadScreenMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	KeypadScreenMesh->SetCastShadow(false);

	PieceSpawnPoint = CreateDefaultSubobject<USceneComponent>(TEXT("PieceSpawnPoint"));
	PieceSpawnPoint->SetupAttachment(Root);
	PieceSpawnPoint->SetRelativeLocation(FVector(0.0f, 0.0f, 65.0f));

	StatusLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("StatusLight"));
	StatusLight->SetupAttachment(KeypadMesh);
	StatusLight->SetCastShadows(false);
	StatusLight->SetIntensity(800.0f);
	StatusLight->SetAttenuationRadius(260.0f);
	StatusLight->SetRelativeLocation(FVector(25.0f, 0.0f, 20.0f));

	// Covers the full cage footprint/openings while locked so players cannot enter or grab the piece early.
	CageDoorBlocker = CreateDefaultSubobject<UBoxComponent>(TEXT("CageDoorBlocker"));
	CageDoorBlocker->SetupAttachment(Root);
	CageDoorBlocker->SetRelativeLocation(FVector(0.0f, 0.0f, 58.0f));
	CageDoorBlocker->SetBoxExtent(FVector(86.0f, 62.0f, 60.0f));
	CageDoorBlocker->SetCollisionProfileName(TEXT("BlockAll"));
	CageDoorBlocker->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CageDoorBlocker->SetGenerateOverlapEvents(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultCube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (DefaultCube.Succeeded())
	{
		CageBodyMesh->SetStaticMesh(DefaultCube.Object);
		DoorMesh->SetStaticMesh(DefaultCube.Object);
		KeypadMesh->SetStaticMesh(DefaultCube.Object);
	}

	KeypadWidgetClass = UKeypadWidget::StaticClass();
	PhotoPieceClass = APhotoPieceActor::StaticClass();
}

void ALockedCage::BeginPlay()
{
	Super::BeginPlay();

	if (DoorPivot)
	{
		DoorClosedLoc = DoorPivot->GetRelativeLocation();
		DoorClosedRot = DoorPivot->GetRelativeRotation();
	}

	if (DoorMesh)
	{
		DoorMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}

	if (CageDoorBlocker)
	{
		if (bIsUnlocked)
		{
			CageDoorBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			CageDoorBlocker->SetCollisionResponseToAllChannels(ECR_Ignore);
		}
		else
		{
			CageDoorBlocker->SetCollisionProfileName(TEXT("BlockAll"));
			CageDoorBlocker->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
	}

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->RegisterCageActor(CageID, this);
		Manager->OnRunRandomized.RemoveAll(this);
		Manager->OnRunRandomized.AddDynamic(this, &ALockedCage::HandleRunRandomized);
		if (Manager->IsRunInitialized())
		{
			SyncWithGameManager();
		}
	}
}

void ALockedCage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DoorAnimTimerHandle);
	}
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->OnRunRandomized.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ALockedCage::HandleRunRandomized()
{
	SyncWithGameManager();
}

void ALockedCage::SyncWithGameManager()
{
	ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	if (!Manager)
	{
		return;
	}

	FCageConfig Config;
	if (Manager->GetCageConfig(CageID, Config))
	{
		CachedDisplayLabel = Config.DisplayLabel;
		CachedIndicatorColor = Config.IndicatorColor;
		CachedCodeLength = FMath::Clamp(Config.CodeLength, 3, 8);
		if (StatusLight)
		{
			StatusLight->SetLightColor(CachedIndicatorColor);
		}
	}

	const EPhotoPieceID AssignedPiece = Manager->GetAssignedPieceForCage(CageID);
	if (AssignedPiece == EPhotoPieceID::None)
	{
		return;
	}

	if (!LinkedPhotoPiece && PhotoPieceClass && PieceSpawnPoint)
	{
		if (UWorld* World = GetWorld())
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			LinkedPhotoPiece = World->SpawnActor<APhotoPieceActor>(
				PhotoPieceClass,
				PieceSpawnPoint->GetComponentLocation(),
				PieceSpawnPoint->GetComponentRotation(),
				Params);
		}
	}

	if (LinkedPhotoPiece)
	{
		LinkedPhotoPiece->SetPieceID(AssignedPiece);
		LinkedPhotoPiece->SetLockedInCage(!bIsUnlocked);
	}
}

bool ALockedCage::CanInteract_Implementation(AActor* /*Interactor*/) const
{
	return !bIsUnlocked;
}

FText ALockedCage::GetInteractionPrompt_Implementation(AActor* /*Interactor*/) const
{
	if (bIsUnlocked)
	{
		return FText::GetEmpty();
	}
	return FText::FromString(TEXT("[E] UNLOCK PADLOCK"));
}

void ALockedCage::Interact_Implementation(AActor* Interactor)
{
	if (bIsUnlocked || !IsValid(Interactor))
	{
		return;
	}

	const APawn* Pawn = Cast<APawn>(Interactor);
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC)
	{
		return;
	}

	if (UKeypadWidget::GetActiveKeypad(this))
	{
		return;
	}

	TSubclassOf<UKeypadWidget> WidgetCls = KeypadWidgetClass
		? KeypadWidgetClass
		: TSubclassOf<UKeypadWidget>(UKeypadWidget::StaticClass());

	if (UKeypadWidget* Keypad = CreateWidget<UKeypadWidget>(PC, WidgetCls))
	{
		Keypad->AddToViewport(10);
		Keypad->InitializeForCage(this);
	}
}

bool ALockedCage::TrySubmitCode(const FString& EnteredCode)
{
	if (bIsUnlocked)
	{
		return false;
	}

	ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	if (!Manager)
	{
		UE_LOG(LogBackrooms, Warning, TEXT("ALockedCage::TrySubmitCode failed: no ABackroomsGameManager in world"));
		return false;
	}

	if (Manager->ValidateCageCode(CageID, EnteredCode))
	{
		OpenCage();
		return true;
	}

	if (ErrorSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ErrorSound, GetActorLocation());
	}
	return false;
}

void ALockedCage::OpenCage()
{
	if (bIsUnlocked)
	{
		return;
	}
	bIsUnlocked = true;

	if (UnlockSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, UnlockSound, GetActorLocation());
	}

	if (StatusLight)
	{
		StatusLight->SetLightColor(FLinearColor(0.2f, 1.0f, 0.35f));
	}

	if (DoorMesh)
	{
		DoorMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}

	if (CageDoorBlocker)
	{
		CageDoorBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CageDoorBlocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	}

	if (LinkedPhotoPiece)
	{
		LinkedPhotoPiece->SetLockedInCage(false);
	}

	DoorTargetLoc = DoorClosedLoc + DoorOpenLocationOffset;
	DoorTargetRot = DoorClosedRot + DoorOpenRotationOffset;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(DoorAnimTimerHandle, this, &ALockedCage::StepDoorAnimation, 0.016f, true);
	}

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->UnlockCage(CageID);
	}

	OnCageOpenedBP();
}

void ALockedCage::StepDoorAnimation()
{
	if (!DoorPivot)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(DoorAnimTimerHandle);
		}
		return;
	}

	constexpr float StepDelta = 0.016f;
	if (bUseSlideAnimation)
	{
		const FVector NextLoc = FMath::VInterpTo(DoorPivot->GetRelativeLocation(), DoorTargetLoc, StepDelta, DoorOpenInterpSpeed);
		DoorPivot->SetRelativeLocation(NextLoc);
		if (NextLoc.Equals(DoorTargetLoc, 1.0f))
		{
			DoorPivot->SetRelativeLocation(DoorTargetLoc);
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().ClearTimer(DoorAnimTimerHandle);
			}
		}
	}
	else
	{
		const FRotator NextRot = FMath::RInterpTo(DoorPivot->GetRelativeRotation(), DoorTargetRot, StepDelta, DoorOpenInterpSpeed);
		DoorPivot->SetRelativeRotation(NextRot);
		if (NextRot.Equals(DoorTargetRot, 0.75f))
		{
			DoorPivot->SetRelativeRotation(DoorTargetRot);
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().ClearTimer(DoorAnimTimerHandle);
			}
		}
	}
}
