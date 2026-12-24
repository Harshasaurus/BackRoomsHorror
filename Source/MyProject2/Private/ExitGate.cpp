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
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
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

	// Legacy point light retained disabled so existing Blueprint serialization remains intact without double lighting.
	IndicatorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("IndicatorLight"));
	IndicatorLight->SetupAttachment(Root);
	IndicatorLight->SetCastShadows(false);
	IndicatorLight->SetIntensity(0.0f);
	IndicatorLight->SetVisibility(false);
	IndicatorLight->SetHiddenInGame(true);
	IndicatorLight->SetAttenuationRadius(100.0f);
	IndicatorLight->SetLightColor(FLinearColor(1.0f, 0.06f, 0.04f));
	IndicatorLight->SetRelativeLocation(FVector(-45.0f, 0.0f, 262.59f));

	IndicatorLightMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("IndicatorLightMesh"));
	IndicatorLightMesh->SetupAttachment(Root);
	IndicatorLightMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	IndicatorLightMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	IndicatorLightMesh->SetGenerateOverlapEvents(false);
	IndicatorLightMesh->SetCastShadow(false);
	// Default transform calibrated later in BP_ExitGate / Backrooms placement to account for mesh pivot offset.
	IndicatorLightMesh->SetRelativeLocation(FVector(-7.0f, 0.0f, 260.0f));
	IndicatorLightMesh->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	IndicatorLightMesh->SetRelativeScale3D(FVector(2.0f, 2.0f, 2.0f));

	IndicatorPointLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("IndicatorPointLight"));
	IndicatorPointLight->SetupAttachment(Root);
	IndicatorPointLight->SetCastShadows(false);
	IndicatorPointLight->SetIntensity(LockedPointLightIntensity);
	IndicatorPointLight->SetAttenuationRadius(420.0f);
	IndicatorPointLight->SetLightColor(LockedLightColor);
	// Slightly in front of the glass dome on the -X approach side for a grounded doorframe wash.
	IndicatorPointLight->SetRelativeLocation(FVector(-26.0f, 0.0f, 260.0f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultLightFixture(TEXT("/Game/Assets/Props/ExitIndicatorLight/outdor_ceiling_light.outdor_ceiling_light"));
	if (DefaultLightFixture.Succeeded())
	{
		IndicatorLightMesh->SetStaticMesh(DefaultLightFixture.Object);
	}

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

	// Cache dynamic lens MID (prefer configured slot, fallback to scanning for M_ExitIndicatorLens / LightColor param).
	IndicatorLightMID = nullptr;
	if (IndicatorLightMesh)
	{
		const int32 NumMats = IndicatorLightMesh->GetNumMaterials();
		int32 ResolvedSlot = INDEX_NONE;
		if (IndicatorLensMaterialSlot >= 0 && IndicatorLensMaterialSlot < NumMats)
		{
			if (UMaterialInterface* Candidate = IndicatorLightMesh->GetMaterial(IndicatorLensMaterialSlot))
			{
				FLinearColor DummyColor;
				if (Candidate->GetName().Contains(TEXT("ExitIndicatorLens")) ||
					Candidate->GetVectorParameterValue(FMaterialParameterInfo(TEXT("LightColor")), DummyColor))
				{
					ResolvedSlot = IndicatorLensMaterialSlot;
				}
			}
		}
		if (ResolvedSlot == INDEX_NONE)
		{
			for (int32 SlotIdx = 0; SlotIdx < NumMats; ++SlotIdx)
			{
				if (UMaterialInterface* Candidate = IndicatorLightMesh->GetMaterial(SlotIdx))
				{
					FLinearColor DummyColor;
					if (Candidate->GetName().Contains(TEXT("ExitIndicatorLens")) ||
						Candidate->GetVectorParameterValue(FMaterialParameterInfo(TEXT("LightColor")), DummyColor))
					{
						ResolvedSlot = SlotIdx;
						break;
					}
				}
			}
		}
		if (ResolvedSlot != INDEX_NONE)
		{
			if (UMaterialInterface* LensBaseMat = IndicatorLightMesh->GetMaterial(ResolvedSlot))
			{
				IndicatorLightMID = UMaterialInstanceDynamic::Create(LensBaseMat, this);
				if (IndicatorLightMID)
				{
					IndicatorLightMesh->SetMaterial(ResolvedSlot, IndicatorLightMID);
				}
			}
		}
	}

	// Default to Industrial Red (locked) on every run / restart.
	UpdateIndicatorLightState(false);

	if (IndicatorLight)
	{
		IndicatorLight->SetIntensity(0.0f);
		IndicatorLight->SetVisibility(false);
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

void AExitGate::UpdateIndicatorLightState(bool bUnlocked)
{
	const FLinearColor TargetColor = bUnlocked ? UnlockedLightColor : LockedLightColor;
	const float TargetEmissive = bUnlocked ? UnlockedEmissiveStrength : LockedEmissiveStrength;
	const float TargetPointIntensity = bUnlocked ? UnlockedPointLightIntensity : LockedPointLightIntensity;

	if (IndicatorLightMID)
	{
		IndicatorLightMID->SetVectorParameterValue(TEXT("LightColor"), TargetColor);
		IndicatorLightMID->SetScalarParameterValue(TEXT("EmissiveStrength"), TargetEmissive);
	}

	if (IndicatorPointLight)
	{
		IndicatorPointLight->SetLightColor(TargetColor);
		IndicatorPointLight->SetIntensity(TargetPointIntensity);
		IndicatorPointLight->SetVisibility(true);
	}
}

void AExitGate::OpenGate()
{
	if (bIsOpen)
	{
		return;
	}
	bIsOpen = true;

	UpdateIndicatorLightState(true);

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

	// Cache dynamic lens MID (prefer configured slot, fallback to scanning for M_ExitIndicatorLens / LightColor param).
	IndicatorLightMID = nullptr;
	if (IndicatorLightMesh)
	{
		const int32 NumMats = IndicatorLightMesh->GetNumMaterials();
		int32 ResolvedSlot = INDEX_NONE;
		if (IndicatorLensMaterialSlot >= 0 && IndicatorLensMaterialSlot < NumMats)
		{
			if (UMaterialInterface* Candidate = IndicatorLightMesh->GetMaterial(IndicatorLensMaterialSlot))
			{
				FLinearColor DummyColor;
				if (Candidate->GetName().Contains(TEXT("ExitIndicatorLens")) ||
					Candidate->GetVectorParameterValue(FMaterialParameterInfo(TEXT("LightColor")), DummyColor))
				{
					ResolvedSlot = IndicatorLensMaterialSlot;
				}
			}
		}
		if (ResolvedSlot == INDEX_NONE)
		{
			for (int32 SlotIdx = 0; SlotIdx < NumMats; ++SlotIdx)
			{
				if (UMaterialInterface* Candidate = IndicatorLightMesh->GetMaterial(SlotIdx))
				{
					FLinearColor DummyColor;
					if (Candidate->GetName().Contains(TEXT("ExitIndicatorLens")) ||
						Candidate->GetVectorParameterValue(FMaterialParameterInfo(TEXT("LightColor")), DummyColor))
					{
						ResolvedSlot = SlotIdx;
						break;
					}
				}
			}
		}
		if (ResolvedSlot != INDEX_NONE)
		{
			if (UMaterialInterface* LensBaseMat = IndicatorLightMesh->GetMaterial(ResolvedSlot))
			{
				IndicatorLightMID = UMaterialInstanceDynamic::Create(LensBaseMat, this);
				if (IndicatorLightMID)
				{
					IndicatorLightMesh->SetMaterial(ResolvedSlot, IndicatorLightMID);
				}
			}
		}
	}

	// Default to Industrial Red (locked) on every run / restart.
	UpdateIndicatorLightState(false);

	if (IndicatorLight)
	{
		IndicatorLight->SetIntensity(0.0f);
		IndicatorLight->SetVisibility(false);
	}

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
