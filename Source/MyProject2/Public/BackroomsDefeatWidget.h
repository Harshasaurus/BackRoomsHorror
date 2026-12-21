#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BackroomsDefeatWidget.generated.h"

class UBorder;
class UButton;
class USoundBase;
class UTextBlock;

// Borderless 1990s VCR OSD Defeat screen ("NO SIGNAL" / "SIGNAL LOST") over live GPU dead-tape shader (zero Tick).
UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API UBackroomsDefeatWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UBackroomsDefeatWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Defeat")
	void SetRunStats(float ElapsedSeconds, int32 PlacedCount, int32 TotalCount = 4);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Defeat")
	void SetUIClickSound(USoundBase* InSound) { UIClickSound = InSound; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void BuildDefaultLayout();
	void SetInvertedVisual(UBorder* Bg, UTextBlock* Label, bool bInverted);
	void PlayFeedbackSound(float VolumeScale = 0.25f, float Pitch = 1.0f);

	UFUNCTION() void OnRestartClicked();
	UFUNCTION() void OnRestartHovered();
	UFUNCTION() void OnRestartUnhovered();
	UFUNCTION() void OnQuitClicked();
	UFUNCTION() void OnQuitHovered();
	UFUNCTION() void OnQuitUnhovered();

	UPROPERTY(Transient) TObjectPtr<UTextBlock> TimeStatText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FrameStatText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UBorder> RestartBg = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> RestartText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> RestartButton = nullptr;
	UPROPERTY(Transient) TObjectPtr<UBorder> QuitBg = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> QuitText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> QuitButton = nullptr;
	UPROPERTY(Transient) TObjectPtr<USoundBase> UIClickSound = nullptr;

	float CachedElapsedSeconds = 0.0f;
	int32 CachedPlacedCount = 0;
	int32 CachedTotalCount = 4;
};
