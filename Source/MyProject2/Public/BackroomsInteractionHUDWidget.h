#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BackroomsTypes.h"
#include "BackroomsInteractionHUDWidget.generated.h"

class UBorder;
class UPanelWidget;
class UProgressBar;
class UTextBlock;

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API UBackroomsInteractionHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void SetInteractionPrompt(const FText& Prompt);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void SetHeldPiece(EPhotoPieceID PieceID);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void ShowToastMessage(const FText& Message, float DurationSeconds = 3.0f);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void UpdateFrameProgress(int32 PlacedCount, uint8 FilledQuadrantMask, int32 TotalCount = 4, bool bGateOpen = false);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void UpdateObjectiveProgress(int32 PlacedCount, int32 TotalCount, bool bGateOpen);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void UpdateStamina(float NormalizedStamina, bool bExhausted, bool bStaminaFrozen);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void SetActiveDebuffText(const FText& DebuffLabel);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void UpdateHealth(float NormalizedHealth);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void UpdateLives(int32 RemainingLives, int32 MaxLives);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void SetRecDotOpacity(float Opacity01);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void SetGameplayHUDVisible(bool bVisible);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void SetCrosshairVisible(bool bVisible);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void SetSignalBlackout(float Alpha01, const FText& StatusText, float TextOpacity01);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void HideSignalBlackout();

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void TriggerDamageFlash(float StartAlpha = 0.42f);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|HUD")
	void UpdateHorrorEventCountdown(float TimeRemainingSeconds, bool bEventActive, const FText& EventDisplayName);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> InteractionPromptText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> InteractionPromptCard = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> PromptKeycapBorder = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> PromptKeycapText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> PromptUnderline = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> ObjectiveText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> RecDotBorder = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> HeldItemText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> HeldItemSubText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UPanelWidget> HeldItemCard = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> ToastText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> ToastCard = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UProgressBar> StaminaBar = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> DebuffText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> DebuffCard = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> CrosshairDot = nullptr;

	// Legacy optional bindings kept for custom Blueprint overrides.
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UProgressBar> HealthBar = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> HealthText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> DamageFlashBorder = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UPanelWidget> EventCountdownPanel = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> AnomalyDotBorder = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> EventCountdownText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> EventCountdownUnderline = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> LivesText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UPanelWidget> GameplayHUDGroup = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UBorder> SignalBlackoutOverlay = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|HUD")
	TObjectPtr<UTextBlock> SignalBlackoutText = nullptr;

private:
	void BuildDefaultLayout();
	void ClearToast();
	void StepDamageFlash();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> FrameSlotOuters;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> FrameSlotFills;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> HealthSegOuters;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> HealthSegFills;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> LifePipOuters;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> LifePipFills;

	float DamageFlashAlpha = 0.0f;
	bool bEventPulsePhase = false;
	int32 RecBlinkTickCounter = 0;

	FTimerHandle ToastTimerHandle;
	FTimerHandle DamageFlashTimerHandle;
};
