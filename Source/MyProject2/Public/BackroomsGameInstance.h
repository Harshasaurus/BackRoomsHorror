#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "BackroomsGameInstance.generated.h"

// Persistent cross-level game instance state (handles skipping Start Menu / intro handoff on RESTART / PLAY AGAIN).
UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API UBackroomsGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	// Set true before OpenLevel when clicking RESTART or PLAY AGAIN so gameplay starts immediately.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Flow")
	bool bSkipStartMenuOnce = false;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Flow")
	void RequestSkipStartMenuOnce();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Flow")
	bool ConsumeSkipStartMenuOnce();
};
