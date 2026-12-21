#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SoundBoxTrigger.generated.h"

class UAudioComponent;
class UBoxComponent;
class USoundBase;
class USoundClass;

// Player-only sound trigger volume with per-instance cooldown & anti-stacking guard (zero Tick).
UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API ASoundBoxTrigger : public AActor
{
	GENERATED_BODY()

public:
	ASoundBoxTrigger();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|SoundBox")
	TObjectPtr<UBoxComponent> TriggerBox = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|SoundBox")
	TObjectPtr<USoundBase> SoundToPlay = nullptr;

	// Independent per-instance cooldown in seconds; initialized so first player overlap always fires.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|SoundBox", meta = (ClampMin = "0.0"))
	float CooldownDuration = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|SoundBox", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|SoundBox", meta = (ClampMin = "0.1"))
	float PitchMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|SoundBox")
	bool bPlaySpatialAtLocation = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|SoundBox")
	TObjectPtr<USoundClass> TargetSoundClass = nullptr;

	UFUNCTION(BlueprintPure, Category = "Backrooms|SoundBox")
	float GetRemainingCooldown() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleBeginOverlap(
		UPrimitiveComponent* OverlappedComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	double LastTriggerTime = -100000.0;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveAudioComp = nullptr;
};
