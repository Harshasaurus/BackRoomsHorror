#include "SoundBoxTrigger.h"
#include "BackroomsPlayerCharacter.h"
#include "MyProject2.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"

ASoundBoxTrigger::ASoundBoxTrigger()
{
	PrimaryActorTick.bCanEverTick = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	RootComponent = TriggerBox;
	TriggerBox->SetBoxExtent(FVector(50.0f, 300.0f, 120.0f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->SetGenerateOverlapEvents(true);
	TriggerBox->SetCanEverAffectNavigation(false);
}

void ASoundBoxTrigger::BeginPlay()
{
	Super::BeginPlay();

	if (const UWorld* World = GetWorld())
	{
		// Ensure first player overlap always fires immediately regardless of world start time.
		LastTriggerTime = World->GetTimeSeconds() - static_cast<double>(FMath::Max(0.0f, CooldownDuration));
	}

	if (!TargetSoundClass)
	{
		TargetSoundClass = LoadObject<USoundClass>(nullptr, TEXT("/Game/Sound/Mix/SC_SFX.SC_SFX"));
	}

	if (TriggerBox)
	{
		TriggerBox->OnComponentBeginOverlap.RemoveAll(this);
		TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ASoundBoxTrigger::HandleBeginOverlap);
	}
}

void ASoundBoxTrigger::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (TriggerBox)
	{
		TriggerBox->OnComponentBeginOverlap.RemoveAll(this);
	}
	if (IsValid(ActiveAudioComp))
	{
		ActiveAudioComp->Stop();
		ActiveAudioComp = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

float ASoundBoxTrigger::GetRemainingCooldown() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.0f;
	}
	const double Elapsed = World->GetTimeSeconds() - LastTriggerTime;
	return FMath::Max(0.0f, CooldownDuration - static_cast<float>(Elapsed));
}

void ASoundBoxTrigger::HandleBeginOverlap(
	UPrimitiveComponent* /*OverlappedComp*/,
	AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/,
	int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/,
	const FHitResult& /*SweepResult*/)
{
	// 1. Player-only trigger: enemy or props never burn the cooldown.
	if (!Cast<ABackroomsPlayerCharacter>(OtherActor))
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || !SoundToPlay)
	{
		return;
	}

	// 2. Per-instance timestamp cooldown gate.
	const double Now = World->GetTimeSeconds();
	if ((Now - LastTriggerTime) < static_cast<double>(FMath::Max(0.0f, CooldownDuration)))
	{
		return;
	}

	// 3. Do not stack if this instance's sound is still playing.
	if (IsValid(ActiveAudioComp) && ActiveAudioComp->IsPlaying())
	{
		return;
	}

	// 4. Route through SC_SFX so Pause Menu SFX slider controls playback cleanly.
	if (TargetSoundClass && SoundToPlay->SoundClassObject != TargetSoundClass)
	{
		SoundToPlay->SoundClassObject = TargetSoundClass;
	}

	LastTriggerTime = Now;
	if (bPlaySpatialAtLocation)
	{
		ActiveAudioComp = UGameplayStatics::SpawnSoundAtLocation(
			this, SoundToPlay, GetActorLocation(), FRotator::ZeroRotator,
			VolumeMultiplier, PitchMultiplier, 0.0f, nullptr, nullptr, true);
	}
	else
	{
		ActiveAudioComp = UGameplayStatics::SpawnSound2D(
			this, SoundToPlay, VolumeMultiplier, PitchMultiplier, 0.0f, nullptr, false, false);
	}

	UE_LOG(LogBackrooms, Log, TEXT("SoundBox '%s' triggered '%s' (Cooldown=%.1fs)"),
		*GetName(), *SoundToPlay->GetName(), CooldownDuration);
}
