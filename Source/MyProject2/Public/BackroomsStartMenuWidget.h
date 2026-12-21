#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BackroomsStartMenuWidget.generated.h"

class UBorder;
class UButton;
class USizeBox;
class USlider;
class USoundBase;
class UTextBlock;
class UVerticalBox;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStartMenuActionSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStartMenuVolumeSignature, float, NewVolume);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStartMenuGraphicsSignature, int32, PresetIndex);

// Borderless 1990s VCR OSD Start Menu ("TAPE 01" / "BACKROOMS") with in-place Settings (zero Tick, zero modal box).
UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API UBackroomsStartMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UBackroomsStartMenuWidget(const FObjectInitializer& ObjectInitializer);

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|StartMenu")
	FOnStartMenuActionSignature OnPlayRequested;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|StartMenu")
	FOnStartMenuActionSignature OnQuitRequested;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|StartMenu")
	FOnStartMenuVolumeSignature OnSFXVolumeChanged;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|StartMenu")
	FOnStartMenuVolumeSignature OnMusicVolumeChanged;

	UPROPERTY(BlueprintAssignable, Category = "Backrooms|StartMenu")
	FOnStartMenuGraphicsSignature OnGraphicsPresetChanged;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|StartMenu")
	void SyncSettingsState(float SFXVolume, float MusicVolume, int32 GraphicsPresetIndex);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|StartMenu")
	void SetUIClickSound(USoundBase* InSound) { UIClickSound = InSound; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	static constexpr int32 NumSliderSegments = 16;

	void BuildDefaultLayout();
	void ShowSettingsPanel(bool bShowSettings);
	void RefreshMeterSteps(const TArray<TObjectPtr<USizeBox>>& StepBoxes, const TArray<TObjectPtr<UBorder>>& StepBars, float Volume01);
	void RefreshGraphicsButtons(int32 ActivePreset);
	void SetInvertedVisual(UBorder* Bg, UTextBlock* Label, bool bInverted, bool bMutedWhenUnselected = false);
	void PlayFeedbackSound(float VolumeScale = 0.24f, float Pitch = 1.0f);

	UFUNCTION() void OnPlayClicked();
	UFUNCTION() void OnPlayHovered();
	UFUNCTION() void OnPlayUnhovered();
	UFUNCTION() void OnSettingsClicked();
	UFUNCTION() void OnSettingsHovered();
	UFUNCTION() void OnSettingsUnhovered();
	UFUNCTION() void OnQuitClicked();
	UFUNCTION() void OnQuitHovered();
	UFUNCTION() void OnQuitUnhovered();
	UFUNCTION() void OnBackClicked();
	UFUNCTION() void OnBackHovered();
	UFUNCTION() void OnBackUnhovered();
	UFUNCTION() void OnSFXSliderChanged(float Value);
	UFUNCTION() void OnMusicSliderChanged(float Value);
	UFUNCTION() void OnLowClicked();
	UFUNCTION() void OnMedClicked();
	UFUNCTION() void OnHighClicked();
	UFUNCTION() void OnLowHovered();
	UFUNCTION() void OnMedHovered();
	UFUNCTION() void OnHighHovered();
	UFUNCTION() void OnGraphicsUnhovered();

	UPROPERTY(Transient) TObjectPtr<UVerticalBox> MainPanel = nullptr;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> SettingsPanel = nullptr;

	UPROPERTY(Transient) TObjectPtr<UBorder> PlayBg = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PlayText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> PlayButton = nullptr;

	UPROPERTY(Transient) TObjectPtr<UBorder> SettingsBg = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SettingsText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> SettingsButton = nullptr;

	UPROPERTY(Transient) TObjectPtr<UBorder> QuitBg = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> QuitText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> QuitButton = nullptr;

	UPROPERTY(Transient) TObjectPtr<UBorder> BackBg = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BackText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BackButton = nullptr;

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
	bool bInSettings = false;
	int32 HoveredGraphicsIndex = -1;
	int32 LastSFXStep = -1;
	int32 LastMusicStep = -1;
	int32 CurrentGraphicsPreset = 2;
};
