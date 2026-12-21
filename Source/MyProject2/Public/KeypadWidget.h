#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KeypadWidget.generated.h"

class ALockedCage;
class UBorder;
class UButton;
class USoundBase;
class USoundClass;
class UTextBlock;

// Borderless 1990s VCR/CRT "LOCK ACCESS" keypad overlay (100% C++ UMG, zero Tick).
UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API UKeypadWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Returns the currently open keypad widget in the given world (used by Phase 5 Horror Event Director).
	UFUNCTION(BlueprintPure, Category = "Backrooms|Keypad", meta = (WorldContext = "WorldContextObject"))
	static UKeypadWidget* GetActiveKeypad(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Keypad")
	void InitializeForCage(ALockedCage* InTargetCage);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Keypad")
	void AppendDigit(const FString& Digit);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Keypad")
	void Backspace();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Keypad")
	void ClearInput();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Keypad")
	void SubmitCode();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Keypad")
	void CloseKeypad();

	// 2-second visual static/glitch disruption (does not lock input permanently).
	UFUNCTION(BlueprintCallable, Category = "Backrooms|Keypad")
	void TriggerStaticInterference(float DurationSeconds = 2.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Keypad|Audio")
	TObjectPtr<USoundBase> KeypressSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Keypad|Audio")
	TObjectPtr<USoundBase> StaticGlitchSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Keypad|Audio")
	TObjectPtr<USoundClass> SFXSoundClass = nullptr;

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|Keypad")
	void OnStaticInterferenceStarted(float DurationSeconds);

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|Keypad")
	void OnCodeFeedback(bool bCorrect);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|Keypad")
	TObjectPtr<UTextBlock> TitleText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|Keypad")
	TObjectPtr<UTextBlock> CodeDisplayText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|Keypad")
	TObjectPtr<UTextBlock> StatusText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|Keypad")
	TObjectPtr<UBorder> StaticOverlayBorder = nullptr;

private:
	struct FKeyVisual
	{
		TWeakObjectPtr<UButton> Button;
		TWeakObjectPtr<UBorder> Background;
		TWeakObjectPtr<UTextBlock> Label;
	};

	void BuildDefaultLayout();
	void RebuildDigitSlots();
	void RefreshDisplay();
	void RefreshButtonHighlights();
	void SetSlotColors(const FLinearColor& DigitColor, const FLinearColor& UnderlineColor);
	void ResetErrorFlash();
	void UpdateStaticGlitchFrame();
	void EndStaticInterference();
	void RestoreGameplayInput();
	void SetGameplayHUDPromptHidden(bool bHide);
	void PlayUISound(USoundBase* Sound, float Volume);
	void HandleKeyPressedVisual(int32 VisualIndex);
	void ClearPressedVisual();

	UFUNCTION() void OnBtn0();
	UFUNCTION() void OnBtn1();
	UFUNCTION() void OnBtn2();
	UFUNCTION() void OnBtn3();
	UFUNCTION() void OnBtn4();
	UFUNCTION() void OnBtn5();
	UFUNCTION() void OnBtn6();
	UFUNCTION() void OnBtn7();
	UFUNCTION() void OnBtn8();
	UFUNCTION() void OnBtn9();
	UFUNCTION() void OnBtnClear();
	UFUNCTION() void OnBtnSubmit();

	UFUNCTION() void OnHoverBtn0();
	UFUNCTION() void OnHoverBtn1();
	UFUNCTION() void OnHoverBtn2();
	UFUNCTION() void OnHoverBtn3();
	UFUNCTION() void OnHoverBtn4();
	UFUNCTION() void OnHoverBtn5();
	UFUNCTION() void OnHoverBtn6();
	UFUNCTION() void OnHoverBtn7();
	UFUNCTION() void OnHoverBtn8();
	UFUNCTION() void OnHoverBtn9();
	UFUNCTION() void OnHoverBtnClear();
	UFUNCTION() void OnHoverBtnSubmit();
	UFUNCTION() void OnUnhoverAny();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> DigitSlotTexts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> DigitSlotUnderlines;

	UPROPERTY(Transient)
	TObjectPtr<class UHorizontalBox> DigitSlotsRow = nullptr;

	TArray<FKeyVisual> KeyVisuals; // indices: 0-9 = digits '0'..'9', 10 = CLR, 11 = OK
	int32 HoveredKeyIndex = INDEX_NONE;
	int32 PressedKeyIndex = INDEX_NONE;
	bool bShowingError = false;
	bool bGameplayHUDHiddenByUs = false;

	TWeakObjectPtr<ALockedCage> TargetCage;
	FString CurrentInput;
	int32 ExpectedCodeLength = 4;
	bool bInputLockedForUnlock = false;
	float StaticTimeRemaining = 0.0f;

	FTimerHandle CloseDelayTimerHandle;
	FTimerHandle ErrorFlashTimerHandle;
	FTimerHandle StaticTickTimerHandle;
	FTimerHandle PressFlashTimerHandle;

	static TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<UKeypadWidget>> ActiveKeypadsByWorld;
};
