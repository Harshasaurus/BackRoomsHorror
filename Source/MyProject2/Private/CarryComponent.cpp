#include "CarryComponent.h"
#include "BackroomsGameManager.h"
#include "MyProject2.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

UCarryComponent::UCarryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCarryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopWhisperAudio();
	Super::EndPlay(EndPlayReason);
}

bool UCarryComponent::TryPickupPiece(AActor* PieceActor, EPhotoPieceID PieceID)
{
	if (!IsValid(PieceActor) || PieceID == EPhotoPieceID::None)
	{
		return false;
	}

	// Enforce strict 1-item carry limit.
	if (IsCarrying())
	{
		OnCarryFeedback.Broadcast(HandsFullMessage);
		UE_LOG(LogBackrooms, Log, TEXT("Pickup blocked: already carrying piece %d"), static_cast<int32>(CarriedPieceID));
		return false;
	}

	CarriedPieceActor = PieceActor;
	CarriedPieceID = PieceID;

	SetPiecePhysicsEnabled(PieceActor, false);
	AttachPieceToOwner(PieceActor);
	StartWhisperAudio(HeldWhisperSound);

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->NotifyPieceCollected(PieceID);
	}

	UE_LOG(LogBackrooms, Log, TEXT("Picked up photo piece %d (%s)"), static_cast<int32>(PieceID), *PieceActor->GetName());
	OnCarriedPieceChanged.Broadcast(PieceActor, PieceID);
	return true;
}

bool UCarryComponent::DropCarriedPiece()
{
	if (!IsCarrying())
	{
		return false;
	}

	AActor* Owner = GetOwner();
	AActor* Piece = CarriedPieceActor.Get();
	if (!Owner || !IsValid(Piece))
	{
		CarriedPieceActor.Reset();
		CarriedPieceID = EPhotoPieceID::None;
		StopWhisperAudio();
		OnCarriedPieceChanged.Broadcast(nullptr, EPhotoPieceID::None);
		return false;
	}

	FVector ViewLoc = Owner->GetActorLocation();
	FRotator ViewRot = Owner->GetActorRotation();
	if (const UCameraComponent* Cam = Owner->FindComponentByClass<UCameraComponent>())
	{
		ViewLoc = Cam->GetComponentLocation();
		ViewRot = Cam->GetComponentRotation();
	}

	const FVector Forward = ViewRot.Vector().GetSafeNormal();
	const FVector DesiredLoc = ViewLoc + Forward * DropForwardDistance + FVector(0.0f, 0.0f, DropUpOffset);

	FVector FinalDropLoc = DesiredLoc;
	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(CarryDropTrace), false, Owner);
		Params.AddIgnoredActor(Piece);
		if (World->LineTraceSingleByChannel(Hit, ViewLoc, DesiredLoc, ECC_Visibility, Params))
		{
			FinalDropLoc = Hit.Location - Forward * 22.0f;
		}
	}

	Piece->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Piece->SetActorLocationAndRotation(FinalDropLoc, FRotator(0.0f, ViewRot.Yaw, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);
	SetPiecePhysicsEnabled(Piece, true);

	const EPhotoPieceID DroppedID = CarriedPieceID;
	CarriedPieceActor.Reset();
	CarriedPieceID = EPhotoPieceID::None;
	StopWhisperAudio();

	UE_LOG(LogBackrooms, Log, TEXT("Dropped photo piece %d at %s"), static_cast<int32>(DroppedID), *FinalDropLoc.ToString());
	OnCarriedPieceChanged.Broadcast(nullptr, EPhotoPieceID::None);
	return true;
}

bool UCarryComponent::ConsumeCarriedPiece(AActor*& OutPieceActor, EPhotoPieceID& OutPieceID)
{
	OutPieceActor = nullptr;
	OutPieceID = EPhotoPieceID::None;

	if (!IsCarrying())
	{
		return false;
	}

	OutPieceActor = CarriedPieceActor.Get();
	OutPieceID = CarriedPieceID;

	if (IsValid(OutPieceActor))
	{
		OutPieceActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}

	CarriedPieceActor.Reset();
	CarriedPieceID = EPhotoPieceID::None;
	StopWhisperAudio();

	OnCarriedPieceChanged.Broadcast(nullptr, EPhotoPieceID::None);
	return true;
}

void UCarryComponent::AttachPieceToOwner(AActor* PieceActor)
{
	AActor* Owner = GetOwner();
	if (!Owner || !IsValid(PieceActor))
	{
		return;
	}

	// Prefer explicit hand socket if present; otherwise attach cleanly to camera for reliable FP framing.
	if (const ACharacter* Character = Cast<ACharacter>(Owner))
	{
		if (USkeletalMeshComponent* Mesh = Character->GetMesh())
		{
			if (!HoldSocketName.IsNone() && Mesh->DoesSocketExist(HoldSocketName))
			{
				PieceActor->AttachToComponent(Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, HoldSocketName);
				return;
			}
		}
	}

	if (UCameraComponent* Cam = Owner->FindComponentByClass<UCameraComponent>())
	{
		PieceActor->AttachToComponent(Cam, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		PieceActor->SetActorRelativeLocation(CameraHoldOffset);
		PieceActor->SetActorRelativeRotation(CameraHoldRotation);
		return;
	}

	PieceActor->AttachToActor(Owner, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	PieceActor->SetActorRelativeLocation(CameraHoldOffset);
}

void UCarryComponent::SetPiecePhysicsEnabled(AActor* PieceActor, bool bEnabled) const
{
	if (!IsValid(PieceActor))
	{
		return;
	}

	PieceActor->SetActorEnableCollision(bEnabled);

	TInlineComponentArray<UPrimitiveComponent*> Primitives(PieceActor);
	for (UPrimitiveComponent* Prim : Primitives)
	{
		if (!Prim)
		{
			continue;
		}
		if (bEnabled)
		{
			Prim->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Prim->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			if (Prim == PieceActor->GetRootComponent())
			{
				Prim->SetSimulatePhysics(true);
			}
		}
		else
		{
			Prim->SetSimulatePhysics(false);
			Prim->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
			Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}

void UCarryComponent::StartWhisperAudio(USoundBase* OverrideWhisper)
{
	StopWhisperAudio();

	USoundBase* SoundToPlay = OverrideWhisper ? OverrideWhisper : HeldWhisperSound.Get();
	AActor* Owner = GetOwner();
	if (!SoundToPlay || !Owner)
	{
		return;
	}

	ActiveWhisperComponent = UGameplayStatics::SpawnSoundAttached(
		SoundToPlay,
		Owner->GetRootComponent(),
		NAME_None,
		FVector::ZeroVector,
		EAttachLocation::KeepRelativeOffset,
		true,
		HeldWhisperVolume,
		1.0f,
		0.0f,
		nullptr,
		nullptr,
		false);
}

void UCarryComponent::StopWhisperAudio()
{
	if (IsValid(ActiveWhisperComponent))
	{
		ActiveWhisperComponent->Stop();
		ActiveWhisperComponent->DestroyComponent();
	}
	ActiveWhisperComponent = nullptr;
}
