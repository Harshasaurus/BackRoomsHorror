#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "BackroomsUserSettingsSave.generated.h"

UCLASS()
class MYPROJECT2_API UBackroomsUserSettingsSave : public USaveGame
{
	GENERATED_BODY()

public:
	static constexpr const TCHAR* DefaultSlotName = TEXT("BackroomsSettings");
	static constexpr int32 DefaultUserIndex = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Backrooms|Settings")
	float SFXVolume = 0.85f;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Backrooms|Settings")
	float MusicVolume = 0.65f;

	// 0 = LOW, 1 = MEDIUM, 2 = HIGH
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Backrooms|Settings")
	int32 GraphicsPresetIndex = 2;
};
