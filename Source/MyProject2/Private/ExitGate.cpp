#include "ExitGate.h"
#include "BackroomsGameManager.h"
#include "BackroomsPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AExitGate::AExitGate()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	GateFrameMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GateFrameMesh"));
	GateFrameMesh->SetupAttachment(Root);
	GateFrameMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 250.0f));
	GateFrameMesh->SetRelativeScale3D(FVector(0.35f, 2.4f, 0.35f));

	GateDoorPivot = CreateDefaultSubobject<USceneComponent>(TEXT("GateDoorPivot"));
	GateDoorPivot->SetupAttachment(Root);
	GateDoorPivot->SetRelativeLocation(FVector(0.0f, 0.0f, 125.0f));

	GateDoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GateDoorMesh"));
	GateDoorMesh->SetupAttachment(GateDoorPivot);
	GateDoorMesh->SetRelativeScale3D(FVector(0.20f, 2.2f, 2.4f));

	WinTriggerVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("WinTriggerVolume"));
	WinTriggerVolume->SetupAttachment(Root);
	// +X is the far (exit) side beyond the doorway plane.
	WinTriggerVolume->SetRelativeLocation(FVector(100.0f, 0.0f, 118.8f));
	WinTriggerVolume->SetBoxExtent(FVector(100.0f, 110.0f, 130.0f));
	WinTriggerVolume->SetCollisionProfileName(TEXT("Trigger"));
	WinTriggerVolume->SetGenerateOverlapEvents(true);

	IndicatorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("IndicatorLight"));
	IndicatorLight->SetupAttachment(Root);
	IndicatorLight->SetCastShadows(false);
	IndicatorLight->SetIntensity(1200.0f);
	IndicatorLight->SetAttenuationRadius(420.0f);
	IndicatorLight->SetLightColor(FLinearColor(1.0f, 0.12f, 0.10f));
	// -X is the player approach side so the red->green unlock light is visible before opening.
	IndicatorLight->SetRelativeLocation(FVector(-45.0f, 0.0f, 262.59f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultCube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (DefaultCube.Succeeded())
	{
		GateFrameMesh->SetStaticMesh(DefaultCube.Object);
		GateDoorMesh->SetStaticMesh(DefaultCube.Object);
	}
}

void AExitGate::BeginPlay()
{
	Super::BeginPlay();

	if (GateDoorPivot)
	{
		ClosedLoc = GateDoorPivot->GetRelativeLocation();
		ClosedRot = GateDoorPivot->GetRelativeRotation();
	}

	if (WinTriggerVolume)
	{
		WinTriggerVolume->OnComponentBeginOverlap.RemoveAll(this);
		WinTriggerVolume->OnComponentBeginOverlap.AddDynamic(this, &AExitGate::HandleWinTriggerOverlap);
	}

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->RegisterExitGateActor(this);
		Manager->OnExitGateOpened.RemoveAll(this);
		Manager->OnExitGateOpened.AddDynamic(this, &AExitGate::HandleExitGateOpened);
		if (Manager->IsExitGateOpen())
		{
			OpenGate();
		}
	}
}

void AExitGate::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GateAnimTimerHandle);
	}
	if (WinTriggerVolume)
	{
		WinTriggerVolume->OnComponentBeginOverlap.RemoveAll(this);
	}
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->OnExitGateOpened.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AExitGate::HandleExitGateOpened()
{
	OpenGate();
}

void AExitGate::OpenGate()
{
	if (bIsOpen)
	{
		return;
	}
	bIsOpen = true;

	if (IndicatorLight)
	{
		IndicatorLight->SetLightColor(FLinearColor(0.2f, 1.0f, 0.35f));
	}

	if (GateOpenSound)
	{
		UGameplayStatics::PlaySound2D(this, GateOpenSound, 0.85f);
	}

	TargetLoc = ClosedLoc + GateOpenLocationOffset;
	TargetRot = ClosedRot + GateOpenRotationOffset;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(GateAnimTimerHandle, this, &AExitGate::StepGateAnimation, 0.016f, true);
	}

	OnGateOpenedBP();
}

void AExitGate::StepGateAnimation()
{
	if (!GateDoorPivot)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(GateAnimTimerHandle);
		}
		return;
	}

	constexpr float StepDelta = 0.016f;
	if (bUseSlideAnimation)
	{
		const FVector NextLoc = FMath::VInterpTo(GateDoorPivot->GetRelativeLocation(), TargetLoc, StepDelta, GateOpenInterpSpeed);
		GateDoorPivot->SetRelativeLocation(NextLoc);
		if (NextLoc.Equals(TargetLoc, 1.0f))
		{
			GateDoorPivot->SetRelativeLocation(TargetLoc);
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().ClearTimer(GateAnimTimerHandle);
			}
		}
	}
	else
	{
		const FRotator NextRot = FMath::RInterpTo(GateDoorPivot->GetRelativeRotation(), TargetRot, StepDelta, GateOpenInterpSpeed);
		GateDoorPivot->SetRelativeRotation(NextRot);
		if (NextRot.Equals(TargetRot, 0.75f))
		{
			GateDoorPivot->SetRelativeRotation(TargetRot);
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().ClearTimer(GateAnimTimerHandle);
			}
		}
	}
}

void AExitGate::HandleWinTriggerOverlap(UPrimitiveComponent* /*OverlappedComp*/, AActor* OtherActor, UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/, bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	if (!bIsOpen || bWinTriggered || !IsValid(OtherActor))
	{
		return;
	}

	ACharacter* PlayerChar = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (OtherActor != PlayerChar)
	{
		return;
	}

	bWinTriggered = true;

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->NotifyPlayerEscaped();
	}

	if (ABackroomsPlayerCharacter* BackroomsPlayer = Cast<ABackroomsPlayerCharacter>(PlayerChar))
	{
		BackroomsPlayer->HandlePlayerEscaped();
	}
	else if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		FInputModeUIOnly Mode;
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}

	OnPlayerEscapedBP();
}

bool AExitGate::CanInteract_Implementation(AActor* /*Interactor*/) const
{
	return false;
}

FText AExitGate::GetInteractionPrompt_Implementation(AActor* /*Interactor*/) const
{
	if (bIsOpen)
	{
		return FText::FromString(TEXT("EXIT OPEN - Go through the gate!"));
	}

	int32 Placed = 0;
	int32 Total = 4;
	if (const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Placed = Manager->GetPlacedPieceCount();
		Total = Manager->GetTotalRequiredPieces();
	}
	return FText::FromString(FString::Printf(TEXT("Locked - Fix the Photo Frame (%d/%d pieces)"), Placed, Total));
}

void AExitGate::Interact_Implementation(AActor* /*Interactor*/)
{
}
