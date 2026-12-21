#include "HintSpawnPoint.h"
#include "BackroomsGameManager.h"
#include "HintActor.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

AHintSpawnPoint::AHintSpawnPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	HintActorClass = AHintActor::StaticClass();
}

void AHintSpawnPoint::BeginPlay()
{
	Super::BeginPlay();

	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		RegisteredSlotIndex = Manager->RegisterHintSpawnPoint(this);
		Manager->OnRunRandomized.RemoveAll(this);
		Manager->OnRunRandomized.AddDynamic(this, &AHintSpawnPoint::HandleRunRandomized);
		if (Manager->IsRunInitialized())
		{
			RefreshHintActor();
		}
	}
}

void AHintSpawnPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this))
	{
		Manager->OnRunRandomized.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AHintSpawnPoint::HandleRunRandomized()
{
	RefreshHintActor();
}

void AHintSpawnPoint::RefreshHintActor()
{
	ABackroomsGameManager* Manager = ABackroomsGameManager::Get(this);
	if (!Manager || RegisteredSlotIndex == INDEX_NONE)
	{
		return;
	}

	FHintData Data;
	const bool bHasHint = Manager->GetHintForSpawnPointIndex(RegisteredSlotIndex, Data);

	if (!bHasHint)
	{
		if (SpawnedHint.IsValid())
		{
			SpawnedHint->Destroy();
			SpawnedHint.Reset();
		}
		return;
	}

	if (!SpawnedHint.IsValid() && HintActorClass && GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnedHint = GetWorld()->SpawnActor<AHintActor>(HintActorClass, GetActorLocation(), GetActorRotation(), Params);
	}

	if (SpawnedHint.IsValid())
	{
		SpawnedHint->ApplyHintData(Data);
	}
}
