#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HintSpawnPoint.generated.h"

class AHintActor;

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API AHintSpawnPoint : public AActor
{
	GENERATED_BODY()

public:
	AHintSpawnPoint();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hint")
	TSubclassOf<AHintActor> HintActorClass;

	UFUNCTION(BlueprintPure, Category = "Backrooms|Hint")
	int32 GetAssignedSlotIndex() const { return RegisteredSlotIndex; }

	UFUNCTION(BlueprintPure, Category = "Backrooms|Hint")
	AHintActor* GetSpawnedHint() const { return SpawnedHint.Get(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleRunRandomized();

	void RefreshHintActor();

	int32 RegisteredSlotIndex = INDEX_NONE;
	TWeakObjectPtr<AHintActor> SpawnedHint;
};
