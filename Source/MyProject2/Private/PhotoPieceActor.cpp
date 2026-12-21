#include "PhotoPieceActor.h"
#include "CarryComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

APhotoPieceActor::APhotoPieceActor()
{
	PrimaryActorTick.bCanEverTick = false;

	PieceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PieceMesh"));
	RootComponent = PieceMesh;
	PieceMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	PieceMesh->SetSimulatePhysics(false);
	// Plane oriented facing +X with upright, non-mirrored UVs at ~48x41cm (matching frame quadrant).
	PieceMesh->SetRelativeScale3D(FVector(0.42f, 0.36f, 1.0f));
	PieceMesh->SetRelativeRotation(FRotationMatrix::MakeFromXY(FVector(0.0f, -1.0f, 0.0f), FVector(0.0f, 0.0f, -1.0f)).Rotator());

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultPlane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (DefaultPlane.Succeeded())
	{
		PieceMesh->SetStaticMesh(DefaultPlane.Object);
	}

	WorldWhisperAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("WorldWhisperAudio"));
	WorldWhisperAudio->SetupAttachment(PieceMesh);
	WorldWhisperAudio->bAutoActivate = false;
	WorldWhisperAudio->VolumeMultiplier = WhisperVolume;
}

void APhotoPieceActor::BeginPlay()
{
	Super::BeginPlay();
	ApplyQuadrantMaterial();

	if (WorldWhisperAudio)
	{
		WorldWhisperAudio->SetVolumeMultiplier(WhisperVolume);
		if (WhisperSound)
		{
			WorldWhisperAudio->SetSound(WhisperSound);
			if (!bLockedInCage)
			{
				WorldWhisperAudio->Play();
			}
		}
	}
}

FVector2D APhotoPieceActor::GetUVOffsetForPiece(EPhotoPieceID InPieceID)
{
	switch (InPieceID)
	{
	case EPhotoPieceID::Piece1: return FVector2D(0.0f, 0.0f); // Top-Left
	case EPhotoPieceID::Piece2: return FVector2D(0.5f, 0.0f); // Top-Right
	case EPhotoPieceID::Piece3: return FVector2D(0.0f, 0.5f); // Bottom-Left
	case EPhotoPieceID::Piece4: return FVector2D(0.5f, 0.5f); // Bottom-Right
	default: return FVector2D(0.0f, 0.0f);
	}
}

void APhotoPieceActor::SetPieceID(EPhotoPieceID NewPieceID)
{
	PieceID = NewPieceID;
	ApplyQuadrantMaterial();
}

void APhotoPieceActor::SetLockedInCage(bool bNewLocked)
{
	bLockedInCage = bNewLocked;
	if (WorldWhisperAudio && WhisperSound)
	{
		if (bLockedInCage)
		{
			WorldWhisperAudio->Stop();
		}
		else if (!WorldWhisperAudio->IsPlaying())
		{
			WorldWhisperAudio->Play();
		}
	}
}

void APhotoPieceActor::ApplyQuadrantMaterial()
{
	if (!PieceMesh || !PhotoQuadrantBaseMaterial)
	{
		return;
	}

	if (!QuadrantMID)
	{
		QuadrantMID = UMaterialInstanceDynamic::Create(PhotoQuadrantBaseMaterial, this);
		PieceMesh->SetMaterial(0, QuadrantMID);
	}

	if (QuadrantMID)
	{
		if (FullPhotoTexture)
		{
			QuadrantMID->SetTextureParameterValue(TEXT("PhotoTexture"), FullPhotoTexture);
		}
		const FVector2D Offset = GetUVOffsetForPiece(PieceID);
		QuadrantMID->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(0.5f, 0.5f, 0.0f, 0.0f));
		QuadrantMID->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(Offset.X, Offset.Y, 0.0f, 0.0f));
	}
}

bool APhotoPieceActor::CanInteract_Implementation(AActor* /*Interactor*/) const
{
	return !bLockedInCage && PieceID != EPhotoPieceID::None;
}

FText APhotoPieceActor::GetInteractionPrompt_Implementation(AActor* /*Interactor*/) const
{
	if (bLockedInCage)
	{
		return FText::FromString(TEXT("Locked inside cage"));
	}
	return FText::FromString(FString::Printf(TEXT("[E] Pick Up Photo Piece %d"), static_cast<int32>(PieceID)));
}

void APhotoPieceActor::Interact_Implementation(AActor* Interactor)
{
	if (bLockedInCage || !IsValid(Interactor))
	{
		return;
	}

	UCarryComponent* Carry = Interactor->FindComponentByClass<UCarryComponent>();
	if (!Carry)
	{
		return;
	}

	if (Carry->TryPickupPiece(this, PieceID))
	{
		if (WorldWhisperAudio)
		{
			WorldWhisperAudio->Stop();
		}
		if (WhisperSound)
		{
			Carry->StartWhisperAudio(WhisperSound);
		}
	}
}
