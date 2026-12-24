#include "EscapeHintNote.h"
#include "BackroomsPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

AEscapeHintNote::AEscapeHintNote()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	PaperMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PaperMesh"));
	PaperMesh->SetupAttachment(Root);
	PaperMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PaperMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	PaperMesh->SetGenerateOverlapEvents(false);
	PaperMesh->SetCastShadow(false);
	// Scaled from 600x600x72 cm source FBX down to ~22 x 30 x 2.1 cm dropped A4 sheet.
	PaperMesh->SetRelativeScale3D(FVector(0.037f, 0.050f, 0.030f));

	// Generous visibility-only hitbox so aiming down at the carpet note is effortless without snagging Pawn movement.
	InteractBox = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractBox"));
	InteractBox->SetupAttachment(Root);
	InteractBox->SetRelativeLocation(FVector(0.0f, 0.0f, 3.0f));
	InteractBox->SetBoxExtent(FVector(24.0f, 28.0f, 10.0f));
	InteractBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	InteractBox->SetGenerateOverlapEvents(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultPaper(TEXT("/Game/Assets/Props/EscapeHintNote/SM_EscapeHintNote.SM_EscapeHintNote"));
	if (DefaultPaper.Succeeded())
	{
		PaperMesh->SetStaticMesh(DefaultPaper.Object);
		EquippedNoteMeshAsset = DefaultPaper.Object;
	}
}

bool AEscapeHintNote::CanInteract_Implementation(AActor* /*Interactor*/) const
{
	return !bCollected;
}

FText AEscapeHintNote::GetInteractionPrompt_Implementation(AActor* /*Interactor*/) const
{
	return bCollected ? FText::GetEmpty() : PickupPrompt;
}

void AEscapeHintNote::Interact_Implementation(AActor* Interactor)
{
	if (bCollected || !IsValid(Interactor))
	{
		return;
	}

	ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(Interactor);
	if (!Player)
	{
		return;
	}

	bCollected = true;
	if (InteractBox)
	{
		InteractBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		InteractBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	}
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);

	UStaticMesh* MeshToEquip = EquippedNoteMeshAsset ? EquippedNoteMeshAsset.Get() : (PaperMesh ? PaperMesh->GetStaticMesh().Get() : nullptr);
	Player->PickupEscapeNote(MeshToEquip);
}
