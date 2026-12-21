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
	// Plane oriented facing +X with upright, non-mirrored UVs scaled by 1.08x to match interlocking 0.54 UV overscan.
	PieceMesh->SetRelativeScale3D(FVector(0.4536f, 0.3888f, 1.0f));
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

int32 APhotoPieceActor::GetQuadrantIndexForPiece(EPhotoPieceID InPieceID)
{
	switch (InPieceID)
	{
	case EPhotoPieceID::Piece1: return 0; // Top-Left (Q0)
	case EPhotoPieceID::Piece2: return 1; // Top-Right (Q1)
	case EPhotoPieceID::Piece3: return 2; // Bottom-Left (Q2)
	case EPhotoPieceID::Piece4: return 3; // Bottom-Right (Q3)
	default: return 0;
	}
}

FVector2D APhotoPieceActor::GetUVOffsetForPiece(EPhotoPieceID InPieceID)
{
	switch (InPieceID)
	{
	case EPhotoPieceID::Piece1: return FVector2D(0.00f, 0.00f); // Top-Left [0.00..0.54, 0.00..0.54]
	case EPhotoPieceID::Piece2: return FVector2D(0.46f, 0.00f); // Top-Right [0.46..1.00, 0.00..0.54]
	case EPhotoPieceID::Piece3: return FVector2D(0.00f, 0.46f); // Bottom-Left [0.00..0.54, 0.46..1.00]
	case EPhotoPieceID::Piece4: return FVector2D(0.46f, 0.46f); // Bottom-Right [0.46..1.00, 0.46..1.00]
	default: return FVector2D(0.00f, 0.00f);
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
		QuadrantMID->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(QuadrantUVScale, QuadrantUVScale, 0.0f, 0.0f));
		QuadrantMID->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(Offset.X, Offset.Y, 0.0f, 0.0f));

		const int32 QIdx = GetQuadrantIndexForPiece(PieceID);
		UTexture2D* TearMask = TearMaskTextures.IsValidIndex(QIdx) ? TearMaskTextures[QIdx].Get() : nullptr;
		if (!TearMask)
		{
			const FString MaskPath = FString::Printf(TEXT("/Game/Assets/Props/PhotoMasks/T_PhotoTearMask_Q%d.T_PhotoTearMask_Q%d"), QIdx, QIdx);
			TearMask = LoadObject<UTexture2D>(nullptr, *MaskPath);
		}
		if (TearMask)
		{
			QuadrantMID->SetTextureParameterValue(TEXT("TearMask"), TearMask);
		}

		UTexture2D* TearRim = TearRimTextures.IsValidIndex(QIdx) ? TearRimTextures[QIdx].Get() : nullptr;
		if (!TearRim)
		{
			const FString RimPath = FString::Printf(TEXT("/Game/Assets/Props/PhotoMasks/T_PhotoTearRim_Q%d.T_PhotoTearRim_Q%d"), QIdx, QIdx);
			TearRim = LoadObject<UTexture2D>(nullptr, *RimPath);
		}
		if (TearRim)
		{
			QuadrantMID->SetTextureParameterValue(TEXT("TearRimMask"), TearRim);
		}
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
