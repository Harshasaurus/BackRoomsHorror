#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PhantomSilhouette.generated.h"

class USkeletalMeshComponent;
class USoundBase;

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API APhantomSilhouette : public AActor
{
	GENERATED_BODY()

public:
	APhantomSilhouette();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Phantom")
	TObjectPtr<USceneComponent> Root = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Phantom")
	TObjectPtr<USkeletalMeshComponent> SilhouetteMesh = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Phantom", meta = (ClampMin = "100.0"))
	float VanishDistance = 700.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Phantom", meta = (ClampMin = "0.5", ClampMax = "0.999"))
	float LookAtDotThreshold = 0.92f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Phantom", meta = (ClampMin = "0.05"))
	float LookAtVanishSeconds = 0.40f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Phantom", meta = (ClampMin = "1.0"))
	float MaxLifetimeSeconds = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Phantom", meta = (ClampMin = "0.05"))
	float CheckInterval = 0.10f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Phantom|Audio")
	TObjectPtr<USoundBase> VanishStingSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Phantom|Audio", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float VanishStingVolume = 0.55f;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Phantom")
	void Vanish();

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|Phantom")
	void OnSilhouetteVanishedBP();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void EvaluateVanishConditions();

	bool bVanished = false;
	float ElapsedLifetime = 0.0f;
	float AccumulatedLookTime = 0.0f;

	FTimerHandle CheckTimerHandle;
};
