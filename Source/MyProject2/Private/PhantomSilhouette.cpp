#include "PhantomSilhouette.h"
#include "MyProject2.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

APhantomSilhouette::APhantomSilhouette()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	SilhouetteMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SilhouetteMesh"));
	SilhouetteMesh->SetupAttachment(Root);
	SilhouetteMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SilhouetteMesh->SetCastShadow(false);
	SilhouetteMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -90.0f));
	SilhouetteMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
}

void APhantomSilhouette::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			CheckTimerHandle, this, &APhantomSilhouette::EvaluateVanishConditions, CheckInterval, true);
	}
}

void APhantomSilhouette::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void APhantomSilhouette::EvaluateVanishConditions()
{
	if (bVanished)
	{
		return;
	}

	ElapsedLifetime += CheckInterval;
	if (ElapsedLifetime >= MaxLifetimeSeconds)
	{
		Vanish();
		return;
	}

	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Player)
	{
		return;
	}

	const float Dist = FVector::Dist(Player->GetActorLocation(), GetActorLocation());
	if (Dist <= VanishDistance)
	{
		Vanish();
		return;
	}

	FVector CamLoc = Player->GetActorLocation();
	FVector CamForward = Player->GetActorForwardVector();
	if (const UCameraComponent* Cam = Player->FindComponentByClass<UCameraComponent>())
	{
		CamLoc = Cam->GetComponentLocation();
		CamForward = Cam->GetForwardVector();
	}
	else if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		FRotator Rot;
		PC->GetPlayerViewPoint(CamLoc, Rot);
		CamForward = Rot.Vector();
	}

	const FVector TargetTorso = GetActorLocation() + FVector(0.0f, 0.0f, 40.0f);
	const FVector ToSilhouette = (TargetTorso - CamLoc).GetSafeNormal();
	const float Dot = FVector::DotProduct(CamForward, ToSilhouette);

	if (Dot > LookAtDotThreshold)
	{
		bool bHasLOS = true;
		if (UWorld* World = GetWorld())
		{
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PhantomLOSTrace), false, Player);
			Params.AddIgnoredActor(this);
			if (World->LineTraceSingleByChannel(Hit, CamLoc, TargetTorso, ECC_Visibility, Params))
			{
				bHasLOS = false;
			}
		}

		if (bHasLOS)
		{
			AccumulatedLookTime += CheckInterval;
			if (AccumulatedLookTime >= LookAtVanishSeconds)
			{
				Vanish();
				return;
			}
		}
		else
		{
			AccumulatedLookTime = FMath::Max(0.0f, AccumulatedLookTime - CheckInterval * 0.5f);
		}
	}
	else
	{
		AccumulatedLookTime = 0.0f;
	}
}

void APhantomSilhouette::Vanish()
{
	if (bVanished)
	{
		return;
	}
	bVanished = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimerHandle);
	}

	if (VanishStingSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, VanishStingSound, GetActorLocation(), VanishStingVolume);
	}

	UE_LOG(LogBackrooms, Log, TEXT("Phantom Silhouette vanished (Age=%.2fs, LookTime=%.2fs)"),
		ElapsedLifetime, AccumulatedLookTime);

	OnSilhouetteVanishedBP();
	Destroy();
}
