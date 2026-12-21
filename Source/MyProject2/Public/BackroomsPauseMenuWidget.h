#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BackroomsPauseMenuWidget.generated.h"

class UBorder;
class UButton;
class USizeBox;
class USlider;
class USoundBase;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPauseMenuActionSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPauseMenuVolumeSignature, float, NewVolume);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPauseMenuGraphicsSignature, int32, PresetIndex);

// Raw 1990s VCR / camcorder OSD Pause Menu (pure C++ UMG, zero Tick, zero blur, zero modal box).
UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API UBackroomsPauseMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UBackroomsPauseMenuWidget(const FObjectInitializer& ObjectInitializer);

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Pause")
	FOnPauseMenuActionSignature OnResumeRequested;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Pause")
	FOnPauseMenuActionSignature OnQuitRequested;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Pause")
	FOnPauseMenuVolumeSignature OnSFXVolumeChanged;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Pause")
	FOnPauseMenuVolumeSignature OnMusicVolumeChanged;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|Pause")
	FOnPauseMenuGraphicsSignature OnGraphicsPresetChanged;

	// Syncs 16-step tick meters and active graphics option without triggering change delegates.
	UFUNCTION(BlueprintCallable, Category = "Backrooms|Pause")
	void SyncState(float SFXVolume, float MusicVolume, int32 GraphicsPresetIndex);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Pause")
	void SetUIClickSound(USoundBase* InSound) { UIClickSound = InSound; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	static constexpr int32 NumSliderSegments = 16;

	void BuildDefaultLayout();
	void RefreshMeterSteps(const TArray<TObjectPtr<USizeBox>>& StepBoxes, const TArray<TObjectPtr<UBorder>>& StepBars, float Volume01);
	void RefreshGraphicsButtons(int32 ActivePreset);
	void SetInvertedItemVisual(UBorder* BgBorder, UTextBlock* Label, bool bInverted, bool bMutedWhenUnselected = false);
	void PlayUIFeedbackSound(float VolumeScale = 0.22f, float Pitch = 1.0f);

	UFUNCTION() void OnResumeClicked();
	UFUNCTION() void OnResumeHovered();
	UFUNCTION() void OnResumeUnhovered();
	UFUNCTION() void OnQuitClicked();
	UFUNCTION() void OnQuitHovered();
	UFUNCTION() void OnQuitUnhovered();
	UFUNCTION() void OnSFXSliderValueChanged(float Value);
	UFUNCTION() void OnMusicSliderValueChanged(float Value);
	UFUNCTION() void OnGraphicsLowClicked();
	UFUNCTION() void OnGraphicsMediumClicked();
	UFUNCTION() void OnGraphicsHighClicked();
	UFUNCTION() void OnGraphicsLowHovered();
	UFUNCTION() void OnGraphicsMediumHovered();
	UFUNCTION() void OnGraphicsHighHovered();
	UFUNCTION() void OnGraphicsAnyUnhovered();

	UPROPERTY(Transient) TObjectPtr<UBorder> ResumeBg = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ResumeText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> ResumeButton = nullptr;

	UPROPERTY(Transient) TObjectPtr<UBorder> QuitBg = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> QuitText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> QuitButton = nullptr;

	UPROPERTY(Transient) TObjectPtr<USlider> SFXSlider = nullptr;
	UPROPERTY(Transient) TObjectPtr<USlider> MusicSlider = nullptr;
	UPROPERTY(Transient) TArray<TObjectPtr<USizeBox>> SFXStepBoxes;
	UPROPERTY(Transient) TArray<TObjectPtr<UBorder>> SFXStepBars;
	UPROPERTY(Transient) TArray<TObjectPtr<USizeBox>> MusicStepBoxes;
	UPROPERTY(Transient) TArray<TObjectPtr<UBorder>> MusicStepBars;

	UPROPERTY(Transient) TArray<TObjectPtr<UBorder>> GraphicsBtnBgs;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> GraphicsBtnTexts;
	UPROPERTY(Transient) TArray<TObjectPtr<UButton>> GraphicsButtons;

	UPROPERTY(Transient) TObjectPtr<USoundBase> UIClickSound = nullptr;

	bool bSuppressCallbacks = false;
	bool bResumeDefaultInverted = true;
	int32 HoveredGraphicsIndex = -1;
	int32 LastSFXStep = -1;
	int32 LastMusicStep = -1;
	int32 CurrentGraphicsPreset = 2;
};
