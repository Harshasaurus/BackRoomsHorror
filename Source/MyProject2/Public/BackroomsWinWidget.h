#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BackroomsWinWidget.generated.h"

class UBorder;
class UButton;
class USoundBase;
class UTextBlock;

// Borderless 1990s VCR OSD Win screen ("END OF TAPE" / "TAPE RECOVERED") over live exit doorway feed (zero Tick).
UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API UBackroomsWinWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UBackroomsWinWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Win")
	void SetRunStats(float ElapsedSeconds, int32 PlacedCount, int32 TotalCount, int32 RemainingLives, int32 MaxLives = 3);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Win")
	void SetUIClickSound(USoundBase* InSound) { UIClickSound = InSound; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void BuildDefaultLayout();
	void SetInvertedVisual(UBorder* Bg, UTextBlock* Label, bool bInverted);
	void PlayFeedbackSound(float VolumeScale = 0.25f, float Pitch = 1.0f);

	UFUNCTION() void OnPlayAgainClicked();
	UFUNCTION() void OnPlayAgainHovered();
	UFUNCTION() void OnPlayAgainUnhovered();
	UFUNCTION() void OnQuitClicked();
	UFUNCTION() void OnQuitHovered();
	UFUNCTION() void OnQuitUnhovered();

	UPROPERTY(Transient) TObjectPtr<UTextBlock> TimeStatText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FrameStatText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LivesStatText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UBorder> PlayAgainBg = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PlayAgainText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> PlayAgainButton = nullptr;
	UPROPERTY(Transient) TObjectPtr<UBorder> QuitBg = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> QuitText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> QuitButton = nullptr;
	UPROPERTY(Transient) TObjectPtr<USoundBase> UIClickSound = nullptr;

	float CachedElapsedSeconds = 0.0f;
	int32 CachedPlacedCount = 4;
	int32 CachedTotalCount = 4;
	int32 CachedRemainingLives = 3;
	int32 CachedMaxLives = 3;
};
