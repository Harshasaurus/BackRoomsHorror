#include "PhotoFrameHub.h"
#include "BackroomsGameManager.h"
#include "BackroomsInteractionHUDWidget.h"
#include "BackroomsPlayerCharacter.h"
#include "CarryComponent.h"
#include "MyProject2.h"
#include "PhotoPieceActor.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Calibrated to photo_frame_2.glb at scale 0.0365 (outer 139.8w x 117.5h x 8.2d cm, back flush at X=0).
	constexpr float FrameCenterZ = 155.0f;
	constexpr float InnerHalfW = 48.38f;
	constexpr float InnerHalfH = 41.61f;
	constexpr float QuarterW = InnerHalfW * 0.5f;   // 24.19 cm
	constexpr float QuarterH = InnerHalfH * 0.5f;   // 20.805 cm
	// Expanded 0.54 UV overscan slots so interlocking rip curves swing smoothly across the center without clipping.
	constexpr float TornSlotCenterFactor = 0.46f;
	constexpr float TornSlotScaleFactor = 1.08f;
	// photo_frame_2's baked inner painting plane sits flat at X=3.836 cm; outer molding reaches X=8.22 cm.
	constexpr float SlotPlaneX = 5.05f;
	constexpr float GuidePlaneX = 4.65f;
	constexpr float BackingBoardX = 4.25f;
}

APhotoFrameHub::APhotoFrameHub()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	// Upright plane facing +X with non-mirrored UVs (U runs +Y->-Y, V runs +Z->-Z).
	const FRotator WallFacingPlaneRot = FRotationMatrix::MakeFromXY(
		FVector(0.0f, -1.0f, 0.0f),
		FVector(0.0f, 0.0f, -1.0f)).Rotator();

	FrameMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FrameMesh"));
	FrameMesh->SetupAttachment(Root);
	FrameMesh->SetRelativeLocation(FVector(0.0f, 0.0f, FrameCenterZ));
	FrameMesh->SetRelativeScale3D(FVector(0.0365f));
	FrameMesh->SetCollisionProfileName(TEXT("BlockAll"));

	BackingBoardMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BackingBoardMesh"));
	BackingBoardMesh->SetupAttachment(Root);
	BackingBoardMesh->SetRelativeLocation(FVector(BackingBoardX, 0.0f, FrameCenterZ));
	BackingBoardMesh->SetRelativeRotation(WallFacingPlaneRot);
	BackingBoardMesh->SetRelativeScale3D(FVector((InnerHalfW * 2.0f + 4.0f) / 100.0f, (InnerHalfH * 2.0f + 4.0f) / 100.0f, 1.0f));
	BackingBoardMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BackingBoardMesh->SetCastShadow(false);

	auto MakeQuadPlane = [&](const TCHAR* Name, const FVector& RelLoc, bool bVisible, float ScaleMargin) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(Root);
		Comp->SetRelativeLocation(RelLoc);
		Comp->SetRelativeRotation(WallFacingPlaneRot);
		Comp->SetRelativeScale3D(FVector((InnerHalfW * ScaleMargin) / 100.0f, (InnerHalfH * ScaleMargin) / 100.0f, 1.0f));
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetVisibility(bVisible);
		return Comp;
	};

	// When facing the wall from +X toward -X: Left=+Y, Right=-Y, Top=+Z, Bottom=-Z.
	// Tiny X micro-offsets (+0.02 cm) avoid any overlap-strip depth fighting even when masked.
	Slot1Mesh = MakeQuadPlane(TEXT("Slot1Mesh"), FVector(SlotPlaneX + 0.00f, +InnerHalfW * TornSlotCenterFactor, FrameCenterZ + InnerHalfH * TornSlotCenterFactor), false, TornSlotScaleFactor);
	Slot2Mesh = MakeQuadPlane(TEXT("Slot2Mesh"), FVector(SlotPlaneX + 0.02f, -InnerHalfW * TornSlotCenterFactor, FrameCenterZ + InnerHalfH * TornSlotCenterFactor), false, TornSlotScaleFactor);
	Slot3Mesh = MakeQuadPlane(TEXT("Slot3Mesh"), FVector(SlotPlaneX + 0.04f, +InnerHalfW * TornSlotCenterFactor, FrameCenterZ - InnerHalfH * TornSlotCenterFactor), false, TornSlotScaleFactor);
	Slot4Mesh = MakeQuadPlane(TEXT("Slot4Mesh"), FVector(SlotPlaneX + 0.06f, -InnerHalfW * TornSlotCenterFactor, FrameCenterZ - InnerHalfH * TornSlotCenterFactor), false, TornSlotScaleFactor);

	// Slight margin on guides so thin dark seams visually separate empty 2x2 quadrants.
	Guide1Mesh = MakeQuadPlane(TEXT("Guide1Mesh"), FVector(GuidePlaneX, +QuarterW, FrameCenterZ + QuarterH), true, 0.94f);
	Guide2Mesh = MakeQuadPlane(TEXT("Guide2Mesh"), FVector(GuidePlaneX, -QuarterW, FrameCenterZ + QuarterH), true, 0.94f);
	Guide3Mesh = MakeQuadPlane(TEXT("Guide3Mesh"), FVector(GuidePlaneX, +QuarterW, FrameCenterZ - QuarterH), true, 0.94f);
	Guide4Mesh = MakeQuadPlane(TEXT("Guide4Mesh"), FVector(GuidePlaneX, -QuarterW, FrameCenterZ - QuarterH), true, 0.94f);

	HubLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("HubLight"));
	HubLight->SetupAttachment(Root);
	HubLight->SetCastShadows(false);
	HubLight->SetIntensity(900.0f);
	HubLight->SetAttenuationRadius(380.0f);
	HubLight->SetLightColor(FLinearColor(1.0f, 0.85f, 0.45f));
	HubLight->SetRelativeLocation(FVector(55.0f, 0.0f, FrameCenterZ + 55.0f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultPlane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (DefaultPlane.Succeeded())
	{
		BackingBoardMesh->SetStaticMesh(DefaultPlane.Object);
		Slot1Mesh->SetStaticMesh(DefaultPlane.Object);
		Slot2Mesh->SetStaticMesh(DefaultPlane.Object);
		Slot3Mesh->SetStaticMesh(DefaultPlane.Object);
		Slot4Mesh->SetStaticMesh(DefaultPlane.Object);
		Guide1Mesh->SetStaticMesh(DefaultPlane.Object);
		Guide2Mesh->SetStaticMesh(DefaultPlane.Object);
		Guide3Mesh->SetStaticMesh(DefaultPlane.Object);
		Guide4Mesh->SetStaticMesh(DefaultPlane.Object);
	}
}

void APhotoFrameHub::BeginPlay()
{
	Super::BeginPlay();
	RefreshSlotMaterials();

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->RegisterHubActor(this);
	}

	UE_LOG(LogBackrooms, Log, TEXT("PhotoFrameHub quadrant->HUD map (viewer front-facing TL=0,TR=1,BL=2,BR=3): P1=%d P2=%d P3=%d P4=%d"),
		GetHUDQuadrantIndexForPiece(EPhotoPieceID::Piece1),
		GetHUDQuadrantIndexForPiece(EPhotoPieceID::Piece2),
		GetHUDQuadrantIndexForPiece(EPhotoPieceID::Piece3),
		GetHUDQuadrantIndexForPiece(EPhotoPieceID::Piece4));

	PushFrameProgressToHUD();
}

void APhotoFrameHub::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SnapAnimTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void APhotoFrameHub::RefreshSlotMaterials()
{
	if (BackingBoardMesh && BackingBoardMaterial)
	{
		BackingBoardMesh->SetMaterial(0, BackingBoardMaterial);
	}

	if (PlaceholderGuideMaterial)
	{
		Guide1Mesh->SetMaterial(0, PlaceholderGuideMaterial);
		Guide2Mesh->SetMaterial(0, PlaceholderGuideMaterial);
		Guide3Mesh->SetMaterial(0, PlaceholderGuideMaterial);
		Guide4Mesh->SetMaterial(0, PlaceholderGuideMaterial);
	}

	if (!PhotoQuadrantBaseMaterial)
	{
		return;
	}

	SlotMIDs.Empty();
	const EPhotoPieceID IDs[4] = {
		EPhotoPieceID::Piece1,
		EPhotoPieceID::Piece2,
		EPhotoPieceID::Piece3,
		EPhotoPieceID::Piece4
	};

	for (const EPhotoPieceID ID : IDs)
	{
		UStaticMeshComponent* Slot = GetSlotMesh(ID);
		if (!Slot)
		{
			continue;
		}
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(PhotoQuadrantBaseMaterial, this);
		if (!MID)
		{
			continue;
		}
		if (FullPhotoTexture)
		{
			MID->SetTextureParameterValue(TEXT("PhotoTexture"), FullPhotoTexture);
		}
		const FVector2D Offset = APhotoPieceActor::GetUVOffsetForPiece(ID);
		MID->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(APhotoPieceActor::QuadrantUVScale, APhotoPieceActor::QuadrantUVScale, 0.0f, 0.0f));
		MID->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(Offset.X, Offset.Y, 0.0f, 0.0f));

		const int32 QIdx = APhotoPieceActor::GetQuadrantIndexForPiece(ID);
		UTexture2D* TearMask = TearMaskTextures.IsValidIndex(QIdx) ? TearMaskTextures[QIdx].Get() : nullptr;
		if (!TearMask)
		{
			const FString MaskPath = FString::Printf(TEXT("/Game/Assets/Props/PhotoMasks/T_PhotoTearMask_Q%d.T_PhotoTearMask_Q%d"), QIdx, QIdx);
			TearMask = LoadObject<UTexture2D>(nullptr, *MaskPath);
		}
		if (TearMask)
		{
			MID->SetTextureParameterValue(TEXT("TearMask"), TearMask);
		}

		UTexture2D* TearRim = TearRimTextures.IsValidIndex(QIdx) ? TearRimTextures[QIdx].Get() : nullptr;
		if (!TearRim)
		{
			const FString RimPath = FString::Printf(TEXT("/Game/Assets/Props/PhotoMasks/T_PhotoTearRim_Q%d.T_PhotoTearRim_Q%d"), QIdx, QIdx);
			TearRim = LoadObject<UTexture2D>(nullptr, *RimPath);
		}
		if (TearRim)
		{
			MID->SetTextureParameterValue(TEXT("TearRimMask"), TearRim);
		}

		Slot->SetMaterial(0, MID);
		SlotMIDs.Add(MID);
	}
}

UStaticMeshComponent* APhotoFrameHub::GetSlotMesh(EPhotoPieceID PieceID) const
{
	switch (PieceID)
	{
	case EPhotoPieceID::Piece1: return Slot1Mesh;
	case EPhotoPieceID::Piece2: return Slot2Mesh;
	case EPhotoPieceID::Piece3: return Slot3Mesh;
	case EPhotoPieceID::Piece4: return Slot4Mesh;
	default: return nullptr;
	}
}

UStaticMeshComponent* APhotoFrameHub::GetGuideMesh(EPhotoPieceID PieceID) const
{
	switch (PieceID)
	{
	case EPhotoPieceID::Piece1: return Guide1Mesh;
	case EPhotoPieceID::Piece2: return Guide2Mesh;
	case EPhotoPieceID::Piece3: return Guide3Mesh;
	case EPhotoPieceID::Piece4: return Guide4Mesh;
	default: return nullptr;
	}
}

bool APhotoFrameHub::CanInteract_Implementation(AActor* Interactor) const
{
	if (!IsValid(Interactor))
	{
		return false;
	}
	const UCarryComponent* Carry = Interactor->FindComponentByClass<UCarryComponent>();
	return Carry && Carry->IsCarrying();
}

FText APhotoFrameHub::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	const int32 Placed = Manager ? Manager->GetPlacedPieceCount() : 0;
	const int32 Total = Manager ? Manager->GetTotalRequiredPieces() : 4;

	if (Placed >= Total)
	{
		return FText::FromString(TEXT("Photo Frame complete - Exit Gate is OPEN!"));
	}

	if (const UCarryComponent* Carry = IsValid(Interactor) ? Interactor->FindComponentByClass<UCarryComponent>() : nullptr)
	{
		if (Carry->IsCarrying())
		{
			return FText::FromString(FString::Printf(TEXT("[E] Snap Photo Piece %d into Frame (%d/%d)"),
				static_cast<int32>(Carry->GetCarriedPieceID()), Placed, Total));
		}
	}

	return FText::FromString(FString::Printf(TEXT("Photo Frame (%d/%d) - Bring a photo piece"), Placed, Total));
}

void APhotoFrameHub::Interact_Implementation(AActor* Interactor)
{
	if (!IsValid(Interactor))
	{
		return;
	}

	UCarryComponent* Carry = Interactor->FindComponentByClass<UCarryComponent>();
	if (!Carry || !Carry->IsCarrying())
	{
		return;
	}

	AActor* HeldActor = nullptr;
	EPhotoPieceID PieceID = EPhotoPieceID::None;
	if (!Carry->ConsumeCarriedPiece(HeldActor, PieceID))
	{
		return;
	}

	UStaticMeshComponent* SlotMesh = GetSlotMesh(PieceID);
	if (IsValid(HeldActor) && SlotMesh && GetWorld())
	{
		FActivePieceSnapAnim Anim;
		Anim.PieceActor = HeldActor;
		Anim.PieceID = PieceID;
		Anim.TargetWorldLocation = SlotMesh->GetComponentLocation();
		Anim.TargetWorldRotation = SlotMesh->GetComponentRotation();
		Anim.ElapsedSeconds = 0.0f;
		ActiveSnapAnims.Add(Anim);

		if (!GetWorld()->GetTimerManager().IsTimerActive(SnapAnimTimerHandle))
		{
			GetWorld()->GetTimerManager().SetTimer(
				SnapAnimTimerHandle, this, &APhotoFrameHub::StepSnapAnimations, 0.016f, true);
		}
	}
	else
	{
		FinalizePiecePlacement(PieceID, HeldActor);
	}
}

void APhotoFrameHub::StepSnapAnimations()
{
	constexpr float StepDelta = 0.016f;
	for (int32 i = ActiveSnapAnims.Num() - 1; i >= 0; --i)
	{
		FActivePieceSnapAnim& Anim = ActiveSnapAnims[i];
		Anim.ElapsedSeconds += StepDelta;

		AActor* Piece = Anim.PieceActor.Get();
		if (!IsValid(Piece))
		{
			FinalizePiecePlacement(Anim.PieceID, nullptr);
			ActiveSnapAnims.RemoveAt(i);
			continue;
		}

		const FVector NextLoc = FMath::VInterpTo(Piece->GetActorLocation(), Anim.TargetWorldLocation, StepDelta, SnapInterpSpeed);
		const FRotator NextRot = FMath::RInterpTo(Piece->GetActorRotation(), Anim.TargetWorldRotation, StepDelta, SnapInterpSpeed);
		Piece->SetActorLocationAndRotation(NextLoc, NextRot);

		const bool bReached = NextLoc.Equals(Anim.TargetWorldLocation, 0.5f) && NextRot.Equals(Anim.TargetWorldRotation, 1.0f);
		if (bReached || Anim.ElapsedSeconds >= SnapDurationSeconds)
		{
			FinalizePiecePlacement(Anim.PieceID, Piece);
			ActiveSnapAnims.RemoveAt(i);
		}
	}

	if (ActiveSnapAnims.Num() == 0 && GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(SnapAnimTimerHandle);
	}
}

int32 APhotoFrameHub::GetHUDQuadrantIndexForPiece(EPhotoPieceID PieceID) const
{
	UStaticMeshComponent* TargetSlot = GetSlotMesh(PieceID);
	if (!TargetSlot)
	{
		return INDEX_NONE;
	}

	// Compute average slot center in world space so mapping stays exact under any frame transform.
	FVector Center = FVector::ZeroVector;
	int32 ValidCount = 0;
	const EPhotoPieceID AllIDs[4] = {
		EPhotoPieceID::Piece1, EPhotoPieceID::Piece2, EPhotoPieceID::Piece3, EPhotoPieceID::Piece4
	};
	for (const EPhotoPieceID ID : AllIDs)
	{
		if (const UStaticMeshComponent* Slot = GetSlotMesh(ID))
		{
			Center += Slot->GetComponentLocation();
			++ValidCount;
		}
	}
	if (ValidCount > 0)
	{
		Center /= static_cast<float>(ValidCount);
	}

	// Frame front faces +ActorForward; a player standing in front looks along -ActorForward.
	// In Unreal's left-handed coords, Cross(Up, -Forward) = viewer's screen-right (-ActorRight).
	const FVector FrameFront = GetActorForwardVector().GetSafeNormal();
	const FVector FrameUp = GetActorUpVector().GetSafeNormal();
	const FVector ViewerRight = FVector::CrossProduct(FrameUp, -FrameFront).GetSafeNormal();

	const FVector Offset = TargetSlot->GetComponentLocation() - Center;
	const bool bIsRight = (FVector::DotProduct(Offset, ViewerRight) >= 0.0f);
	const bool bIsTop = (FVector::DotProduct(Offset, FrameUp) >= 0.0f);

	// 0 = Top-Left, 1 = Top-Right, 2 = Bottom-Left, 3 = Bottom-Right.
	return (bIsTop ? 0 : 2) + (bIsRight ? 1 : 0);
}

uint8 APhotoFrameHub::GetFilledQuadrantMask() const
{
	uint8 Mask = 0;
	const EPhotoPieceID AllIDs[4] = {
		EPhotoPieceID::Piece1, EPhotoPieceID::Piece2, EPhotoPieceID::Piece3, EPhotoPieceID::Piece4
	};
	for (const EPhotoPieceID ID : AllIDs)
	{
		const UStaticMeshComponent* Slot = GetSlotMesh(ID);
		if (Slot && Slot->IsVisible())
		{
			const int32 HUDIdx = GetHUDQuadrantIndexForPiece(ID);
			if (HUDIdx >= 0 && HUDIdx < 4)
			{
				Mask |= static_cast<uint8>(1u << HUDIdx);
			}
		}
	}
	return Mask;
}

int32 APhotoFrameHub::GetPlacedQuadrantCount() const
{
	const uint8 Mask = GetFilledQuadrantMask();
	int32 Count = 0;
	for (int32 Bit = 0; Bit < 4; ++Bit)
	{
		if ((Mask & static_cast<uint8>(1u << Bit)) != 0)
		{
			++Count;
		}
	}
	return Count;
}

void APhotoFrameHub::PushFrameProgressToHUD() const
{
	const ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	const int32 Total = Manager ? Manager->GetTotalRequiredPieces() : 4;
	const bool bGateOpen = Manager ? Manager->IsExitGateOpen() : false;
	const uint8 Mask = GetFilledQuadrantMask();
	const int32 Placed = GetPlacedQuadrantCount();

	if (ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		if (UBackroomsInteractionHUDWidget* HUD = Player->GetHUDWidget())
		{
			HUD->UpdateFrameProgress(Placed, Mask, Total, bGateOpen);
		}
	}
}

void APhotoFrameHub::FinalizePiecePlacement(EPhotoPieceID PieceID, AActor* HeldActor)
{
	if (IsValid(HeldActor))
	{
		HeldActor->Destroy();
	}

	if (UStaticMeshComponent* SlotMesh = GetSlotMesh(PieceID))
	{
		SlotMesh->SetVisibility(true);
	}
	if (UStaticMeshComponent* GuideMesh = GetGuideMesh(PieceID))
	{
		GuideMesh->SetVisibility(false);
	}

	// Update HUD immediately using exact 4-bit mask after physical slot becomes visible.
	PushFrameProgressToHUD();

	if (PlacePieceSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, PlacePieceSound, GetActorLocation());
	}

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->RegisterPhotoPiecePlaced(PieceID);
		const int32 Placed = Manager->GetPlacedPieceCount();
		OnPiecePlacedBP(PieceID, Placed);

		if (Manager->IsExitGateOpen())
		{
			if (HubLight)
			{
				HubLight->SetLightColor(FLinearColor(0.2f, 1.0f, 0.35f));
			}
			if (FrameCompletedSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, FrameCompletedSound, GetActorLocation());
			}
			OnFrameRepairedBP();
		}
	}
}
