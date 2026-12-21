#include "BackroomsStartMenuWidget.h"
#include "BackroomsUIStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"

namespace StartMenuVCR
{
	FLinearColor Hex(uint8 R, uint8 G, uint8 B, float A = 1.0f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(R, G, B, 255));
		C.A = A;
		return C;
	}

	const FLinearColor PhosphorWhite = Hex(0xF0, 0xEE, 0xE6, 1.00f);
	const FLinearColor PhosphorMuted = Hex(0xC5, 0xC2, 0xB8, 0.92f);
	const FLinearColor BracketWhite = Hex(0xF0, 0xEE, 0xE6, 0.78f);
	const FLinearColor MeterDotColor = Hex(0xF0, 0xEE, 0xE6, 0.52f);
	const FLinearColor InvertedBlack = Hex(0x0A, 0x0A, 0x08, 1.00f);
	const FLinearColor SubtleDim(0.0f, 0.0f, 0.0f, 0.16f);
	const FLinearColor DropShadow(0.0f, 0.0f, 0.0f, 0.85f);

	constexpr float LabelColumnWidth = 220.0f;
	constexpr float MeterTickWidth = 3.0f;
	constexpr float MeterTickHeight = 20.0f;
	constexpr float MeterDotSize = 4.0f;
	constexpr float MeterStepPitch = 19.0f;

	FSlateFontInfo MakeMonoFont(int32 Size, int32 LetterSpacing = 60)
	{
		return BackroomsUIStyle::MakeVCRFont(Size, LetterSpacing);
	}

	void StyleText(UTextBlock* Text, int32 Size, const FLinearColor& Color, int32 LetterSpacing = 60, bool bShadow = true)
	{
		if (!Text)
		{
			return;
		}
		Text->SetFont(MakeMonoFont(Size, LetterSpacing));
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetShadowOffset(bShadow ? FVector2D(2.0f, 2.0f) : FVector2D::ZeroVector);
		Text->SetShadowColorAndOpacity(bShadow ? DropShadow : FLinearColor::Transparent);
	}

	FSlateBrush MakeSolidBrush(const FLinearColor& Color)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::Box;
		Brush.SetResourceObject(nullptr);
		Brush.ImageSize = FVector2D(8.0f, 8.0f);
		Brush.TintColor = FSlateColor(Color);
		return Brush;
	}

	FSlateBrush MakeEmptyBrush()
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::NoDrawType;
		return Brush;
	}

	FButtonStyle MakeTransparentButtonStyle()
	{
		FButtonStyle Style;
		const FSlateBrush Empty = MakeEmptyBrush();
		Style.SetNormal(Empty);
		Style.SetHovered(Empty);
		Style.SetPressed(Empty);
		Style.SetDisabled(Empty);
		Style.SetNormalPadding(FMargin(0.0f));
		Style.SetPressedPadding(FMargin(0.0f));
		return Style;
	}
}

UBackroomsStartMenuWidget::UBackroomsStartMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

TSharedRef<SWidget> UBackroomsStartMenuWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	return Super::RebuildWidget();
}

void UBackroomsStartMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	ShowSettingsPanel(false);
}

FReply UBackroomsStartMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (bInSettings && Key == EKeys::Escape)
	{
		OnBackClicked();
		return FReply::Handled();
	}
	if (!bInSettings && Key == EKeys::Enter)
	{
		OnPlayClicked();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UBackroomsStartMenuWidget::BuildDefaultLayout()
{
	using namespace StartMenuVCR;

	SFXStepBoxes.Empty();
	SFXStepBars.Empty();
	MusicStepBoxes.Empty();
	MusicStepBars.Empty();
	GraphicsBtnBgs.Empty();
	GraphicsBtnTexts.Empty();
	GraphicsButtons.Empty();

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("StartMenuRoot"));
	WidgetTree->RootWidget = Root;

	// Zero blur, zero modal box — light atmospheric dim so live GPU VHS/OldTV corridor shines through.
	UBorder* Dim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("StartDim"));
	Dim->SetBrush(MakeSolidBrush(SubtleDim));
	Dim->SetBrushColor(FLinearColor::White);
	if (UCanvasPanelSlot* DSlot = Root->AddChildToCanvas(Dim))
	{
		DSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		DSlot->SetOffsets(FMargin(0.0f));
	}

	// 4 ultra-thin phosphor-white viewfinder corner brackets (42px arms, 2px stroke).
	auto AddBracket = [&](const TCHAR* Name, const FAnchors& Anchor, const FVector2D& Align, const FVector2D& Pos, const FVector2D& Size)
	{
		UBorder* Strip = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		Strip->SetBrush(MakeSolidBrush(BracketWhite));
		Strip->SetBrushColor(FLinearColor::White);
		Strip->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Strip))
		{
			S->SetAnchors(Anchor);
			S->SetAlignment(Align);
			S->SetPosition(Pos);
			S->SetSize(Size);
		}
	};

	constexpr float Arm = 42.0f;
	constexpr float Thick = 2.0f;
	constexpr float Inset = 24.0f;
	AddBracket(TEXT("SmTL_H"), FAnchors(0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(Inset, Inset), FVector2D(Arm, Thick));
	AddBracket(TEXT("SmTL_V"), FAnchors(0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(Inset, Inset), FVector2D(Thick, Arm));
	AddBracket(TEXT("SmTR_H"), FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-Inset, Inset), FVector2D(Arm, Thick));
	AddBracket(TEXT("SmTR_V"), FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-Inset, Inset), FVector2D(Thick, Arm));
	AddBracket(TEXT("SmBL_H"), FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(Inset, -Inset), FVector2D(Arm, Thick));
	AddBracket(TEXT("SmBL_V"), FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(Inset, -Inset), FVector2D(Thick, Arm));
	AddBracket(TEXT("SmBR_H"), FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-Inset, -Inset), FVector2D(Arm, Thick));
	AddBracket(TEXT("SmBR_V"), FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-Inset, -Inset), FVector2D(Thick, Arm));

	// Top-left header: TAPE 01
	UTextBlock* TapeHeader = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TapeHeader"));
	TapeHeader->SetText(FText::FromString(TEXT("TAPE 01")));
	StyleText(TapeHeader, 28, PhosphorWhite, 150, true);
	TapeHeader->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* HSlot = Root->AddChildToCanvas(TapeHeader))
	{
		HSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		HSlot->SetPosition(FVector2D(56.0f, 48.0f));
		HSlot->SetAutoSize(true);
	}

	auto AddMenuBtn = [&](UVerticalBox* Parent, const TCHAR* Prefix, const TCHAR* Label,
		TObjectPtr<UBorder>& OutBg, TObjectPtr<UTextBlock>& OutTxt, TObjectPtr<UButton>& OutBtn,
		bool bDefaultInverted, float BottomPad)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UVerticalBoxSlot* RSlot = Parent->AddChildToVerticalBox(Row))
		{
			RSlot->SetHorizontalAlignment(HAlign_Left);
			RSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, BottomPad));
		}

		OutBg = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *FString::Printf(TEXT("%sBg"), Prefix));
		OutBg->SetBrush(MakeSolidBrush(bDefaultInverted ? PhosphorWhite : FLinearColor::Transparent));
		OutBg->SetBrushColor(FLinearColor::White);
		OutBg->SetPadding(FMargin(14.0f, 8.0f));

		OutBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), *FString::Printf(TEXT("%sBtn"), Prefix));
		OutBtn->SetStyle(MakeTransparentButtonStyle());

		OutTxt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("%sTxt"), Prefix));
		OutTxt->SetText(FText::FromString(Label));
		StyleText(OutTxt, 25, bDefaultInverted ? InvertedBlack : PhosphorWhite, 140, !bDefaultInverted);

		OutBtn->SetContent(OutTxt);
		OutBg->SetContent(OutBtn);
		Row->AddChildToHorizontalBox(OutBg);
	};

	// --- MAIN PANEL (left third, vertically centered) ---
	MainPanel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainPanel"));
	if (UCanvasPanelSlot* MSlot = Root->AddChildToCanvas(MainPanel))
	{
		MSlot->SetAnchors(FAnchors(0.09f, 0.5f));
		MSlot->SetAlignment(FVector2D(0.0f, 0.5f));
		MSlot->SetAutoSize(true);
	}

	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("StartTitle"));
	Title->SetText(FText::FromString(TEXT("BACKROOMS")));
	StyleText(Title, 52, PhosphorWhite, 160, true);
	if (UVerticalBoxSlot* TSlot = MainPanel->AddChildToVerticalBox(Title))
	{
		TSlot->SetHorizontalAlignment(HAlign_Left);
		TSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 36.0f));
	}

	AddMenuBtn(MainPanel, TEXT("Play"), TEXT("PLAY"), PlayBg, PlayText, PlayButton, true, 18.0f);
	PlayButton->OnClicked.AddDynamic(this, &UBackroomsStartMenuWidget::OnPlayClicked);
	PlayButton->OnHovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnPlayHovered);
	PlayButton->OnUnhovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnPlayUnhovered);

	AddMenuBtn(MainPanel, TEXT("Settings"), TEXT("SETTINGS"), SettingsBg, SettingsText, SettingsButton, false, 18.0f);
	SettingsButton->OnClicked.AddDynamic(this, &UBackroomsStartMenuWidget::OnSettingsClicked);
	SettingsButton->OnHovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnSettingsHovered);
	SettingsButton->OnUnhovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnSettingsUnhovered);

	AddMenuBtn(MainPanel, TEXT("Quit"), TEXT("QUIT"), QuitBg, QuitText, QuitButton, false, 0.0f);
	QuitButton->OnClicked.AddDynamic(this, &UBackroomsStartMenuWidget::OnQuitClicked);
	QuitButton->OnHovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnQuitHovered);
	QuitButton->OnUnhovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnQuitUnhovered);

	// --- IN-PLACE SETTINGS PANEL (shares exact left-aligned borderless VCR OSD look) ---
	SettingsPanel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SettingsPanel"));
	SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* SSlot = Root->AddChildToCanvas(SettingsPanel))
	{
		SSlot->SetAnchors(FAnchors(0.09f, 0.5f));
		SSlot->SetAlignment(FVector2D(0.0f, 0.5f));
		SSlot->SetAutoSize(true);
	}

	UTextBlock* SettingsTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SettingsTitle"));
	SettingsTitle->SetText(FText::FromString(TEXT("SETTINGS")));
	StyleText(SettingsTitle, 44, PhosphorWhite, 150, true);
	if (UVerticalBoxSlot* STSlot = SettingsPanel->AddChildToVerticalBox(SettingsTitle))
	{
		STSlot->SetHorizontalAlignment(HAlign_Left);
		STSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 34.0f));
	}

	auto AddVCRMeterRow = [&](const TCHAR* NamePrefix, const TCHAR* LabelStr,
		TArray<TObjectPtr<USizeBox>>& OutBoxes, TArray<TObjectPtr<UBorder>>& OutBars,
		TObjectPtr<USlider>& OutSlider, float BottomPad)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UVerticalBoxSlot* RSlot = SettingsPanel->AddChildToVerticalBox(Row))
		{
			RSlot->SetHorizontalAlignment(HAlign_Left);
			RSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, BottomPad));
		}

		USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		LabelBox->SetWidthOverride(LabelColumnWidth);
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Label->SetText(FText::FromString(LabelStr));
		StyleText(Label, 24, PhosphorWhite, 130, true);
		LabelBox->AddChild(Label);
		if (UHorizontalBoxSlot* LSlot = Row->AddChildToHorizontalBox(LabelBox))
		{
			LSlot->SetVerticalAlignment(VAlign_Center);
		}

		USizeBox* MeterSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		MeterSize->SetWidthOverride(MeterStepPitch * NumSliderSegments);
		MeterSize->SetHeightOverride(30.0f);

		UOverlay* MeterOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		MeterSize->AddChild(MeterOverlay);

		UHorizontalBox* StepsRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UOverlaySlot* StepOv = MeterOverlay->AddChildToOverlay(StepsRow))
		{
			StepOv->SetHorizontalAlignment(HAlign_Fill);
			StepOv->SetVerticalAlignment(VAlign_Center);
		}

		for (int32 i = 0; i < NumSliderSegments; ++i)
		{
			USizeBox* Cell = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			Cell->SetWidthOverride(MeterStepPitch);
			Cell->SetHeightOverride(MeterTickHeight);

			UOverlay* CellOv = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
			Cell->AddChild(CellOv);

			USizeBox* BarSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			BarSize->SetWidthOverride(MeterTickWidth);
			BarSize->SetHeightOverride(MeterTickHeight);

			UBorder* Bar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			Bar->SetBrush(MakeSolidBrush(PhosphorWhite));
			Bar->SetBrushColor(FLinearColor::White);
			BarSize->AddChild(Bar);

			if (UOverlaySlot* BarOv = CellOv->AddChildToOverlay(BarSize))
			{
				BarOv->SetHorizontalAlignment(HAlign_Center);
				BarOv->SetVerticalAlignment(VAlign_Center);
			}
			StepsRow->AddChildToHorizontalBox(Cell);
			OutBoxes.Add(BarSize);
			OutBars.Add(Bar);
		}

		OutSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), *FString::Printf(TEXT("%sSlider"), NamePrefix));
		OutSlider->SetMinValue(0.0f);
		OutSlider->SetMaxValue(1.0f);
		OutSlider->SetStepSize(1.0f / static_cast<float>(NumSliderSegments));
		OutSlider->MouseUsesStep = false;
		OutSlider->IsFocusable = true;

		FSliderStyle SliderStyle;
		const FSlateBrush Empty = MakeEmptyBrush();
		SliderStyle.SetNormalBarImage(Empty);
		SliderStyle.SetHoveredBarImage(Empty);
		SliderStyle.SetDisabledBarImage(Empty);
		SliderStyle.SetNormalThumbImage(Empty);
		SliderStyle.SetHoveredThumbImage(Empty);
		SliderStyle.SetDisabledThumbImage(Empty);
		OutSlider->SetWidgetStyle(SliderStyle);
		OutSlider->SetRenderOpacity(0.0f);

		if (UOverlaySlot* SlOv = MeterOverlay->AddChildToOverlay(OutSlider))
		{
			SlOv->SetHorizontalAlignment(HAlign_Fill);
			SlOv->SetVerticalAlignment(VAlign_Fill);
		}
		if (UHorizontalBoxSlot* MSlot = Row->AddChildToHorizontalBox(MeterSize))
		{
			MSlot->SetVerticalAlignment(VAlign_Center);
		}
	};

	AddVCRMeterRow(TEXT("StartSFX"), TEXT("SFX"), SFXStepBoxes, SFXStepBars, SFXSlider, 20.0f);
	SFXSlider->OnValueChanged.AddDynamic(this, &UBackroomsStartMenuWidget::OnSFXSliderChanged);

	AddVCRMeterRow(TEXT("StartMusic"), TEXT("MUSIC"), MusicStepBoxes, MusicStepBars, MusicSlider, 26.0f);
	MusicSlider->OnValueChanged.AddDynamic(this, &UBackroomsStartMenuWidget::OnMusicSliderChanged);

	// Graphics row: LOW / MEDIUM / HIGH
	UHorizontalBox* GfxRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (UVerticalBoxSlot* GSlot = SettingsPanel->AddChildToVerticalBox(GfxRow))
	{
		GSlot->SetHorizontalAlignment(HAlign_Left);
		GSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 32.0f));
	}
	USizeBox* GfxLblBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	GfxLblBox->SetWidthOverride(LabelColumnWidth);
	UTextBlock* GfxLbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	GfxLbl->SetText(FText::FromString(TEXT("GRAPHICS")));
	StyleText(GfxLbl, 24, PhosphorWhite, 130, true);
	GfxLblBox->AddChild(GfxLbl);
	if (UHorizontalBoxSlot* GL = GfxRow->AddChildToHorizontalBox(GfxLblBox))
	{
		GL->SetVerticalAlignment(VAlign_Center);
	}

	const TCHAR* PresetNames[3] = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH") };
	for (int32 i = 0; i < 3; ++i)
	{
		UBorder* Bg = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Bg->SetBrush(MakeSolidBrush(FLinearColor::Transparent));
		Bg->SetBrushColor(FLinearColor::White);
		Bg->SetPadding(FMargin(14.0f, 6.0f));

		UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		Btn->SetStyle(MakeTransparentButtonStyle());

		UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Txt->SetText(FText::FromString(PresetNames[i]));
		StyleText(Txt, 21, PhosphorMuted, 110, true);
		Btn->SetContent(Txt);
		Bg->SetContent(Btn);

		if (UHorizontalBoxSlot* BSlot = GfxRow->AddChildToHorizontalBox(Bg))
		{
			BSlot->SetVerticalAlignment(VAlign_Center);
			BSlot->SetPadding(FMargin(0.0f, 0.0f, (i < 2) ? 14.0f : 0.0f, 0.0f));
		}

		GraphicsBtnBgs.Add(Bg);
		GraphicsBtnTexts.Add(Txt);
		GraphicsButtons.Add(Btn);
	}

	GraphicsButtons[0]->OnClicked.AddDynamic(this, &UBackroomsStartMenuWidget::OnLowClicked);
	GraphicsButtons[1]->OnClicked.AddDynamic(this, &UBackroomsStartMenuWidget::OnMedClicked);
	GraphicsButtons[2]->OnClicked.AddDynamic(this, &UBackroomsStartMenuWidget::OnHighClicked);
	GraphicsButtons[0]->OnHovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnLowHovered);
	GraphicsButtons[1]->OnHovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnMedHovered);
	GraphicsButtons[2]->OnHovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnHighHovered);
	GraphicsButtons[0]->OnUnhovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnGraphicsUnhovered);
	GraphicsButtons[1]->OnUnhovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnGraphicsUnhovered);
	GraphicsButtons[2]->OnUnhovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnGraphicsUnhovered);

	AddMenuBtn(SettingsPanel, TEXT("Back"), TEXT("BACK"), BackBg, BackText, BackButton, true, 0.0f);
	BackButton->OnClicked.AddDynamic(this, &UBackroomsStartMenuWidget::OnBackClicked);
	BackButton->OnHovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnBackHovered);
	BackButton->OnUnhovered.AddDynamic(this, &UBackroomsStartMenuWidget::OnBackUnhovered);
}

void UBackroomsStartMenuWidget::ShowSettingsPanel(bool bShowSettings)
{
	bInSettings = bShowSettings;
	if (MainPanel)
	{
		MainPanel->SetVisibility(bShowSettings ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
	if (SettingsPanel)
	{
		SettingsPanel->SetVisibility(bShowSettings ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (!bShowSettings)
	{
		SetInvertedVisual(PlayBg, PlayText, true);
		SetInvertedVisual(SettingsBg, SettingsText, false);
		SetInvertedVisual(QuitBg, QuitText, false);
	}
	else
	{
		SetInvertedVisual(BackBg, BackText, true);
	}
}

void UBackroomsStartMenuWidget::SyncSettingsState(float SFXVolume, float MusicVolume, int32 GraphicsPresetIndex)
{
	bSuppressCallbacks = true;
	const float Sfx = FMath::Clamp(SFXVolume, 0.0f, 1.0f);
	const float Mus = FMath::Clamp(MusicVolume, 0.0f, 1.0f);
	CurrentGraphicsPreset = FMath::Clamp(GraphicsPresetIndex, 0, 2);

	if (SFXSlider)
	{
		SFXSlider->SetValue(Sfx);
	}
	if (MusicSlider)
	{
		MusicSlider->SetValue(Mus);
	}
	RefreshMeterSteps(SFXStepBoxes, SFXStepBars, Sfx);
	RefreshMeterSteps(MusicStepBoxes, MusicStepBars, Mus);
	LastSFXStep = FMath::RoundToInt(Sfx * NumSliderSegments);
	LastMusicStep = FMath::RoundToInt(Mus * NumSliderSegments);
	RefreshGraphicsButtons(CurrentGraphicsPreset);
	bSuppressCallbacks = false;
}

void UBackroomsStartMenuWidget::RefreshMeterSteps(const TArray<TObjectPtr<USizeBox>>& StepBoxes, const TArray<TObjectPtr<UBorder>>& StepBars, float Volume01)
{
	using namespace StartMenuVCR;
	const int32 FilledCount = FMath::Clamp(FMath::RoundToInt(Volume01 * NumSliderSegments), 0, NumSliderSegments);
	for (int32 i = 0; i < StepBoxes.Num() && i < StepBars.Num(); ++i)
	{
		const bool bFilled = i < FilledCount;
		if (StepBoxes[i])
		{
			StepBoxes[i]->SetWidthOverride(bFilled ? MeterTickWidth : MeterDotSize);
			StepBoxes[i]->SetHeightOverride(bFilled ? MeterTickHeight : MeterDotSize);
		}
		if (StepBars[i])
		{
			StepBars[i]->SetBrush(MakeSolidBrush(bFilled ? PhosphorWhite : MeterDotColor));
		}
	}
}

void UBackroomsStartMenuWidget::RefreshGraphicsButtons(int32 ActivePreset)
{
	for (int32 i = 0; i < GraphicsBtnBgs.Num(); ++i)
	{
		const bool bInverted = (i == ActivePreset) || (i == HoveredGraphicsIndex);
		SetInvertedVisual(GraphicsBtnBgs[i], GraphicsBtnTexts[i], bInverted, true);
	}
}

void UBackroomsStartMenuWidget::SetInvertedVisual(UBorder* Bg, UTextBlock* Label, bool bInverted, bool bMutedWhenUnselected)
{
	using namespace StartMenuVCR;
	if (Bg)
	{
		Bg->SetBrush(MakeSolidBrush(bInverted ? PhosphorWhite : FLinearColor::Transparent));
		Bg->SetBrushColor(FLinearColor::White);
	}
	if (Label)
	{
		const FLinearColor Unsel = bMutedWhenUnselected ? PhosphorMuted : PhosphorWhite;
		Label->SetColorAndOpacity(FSlateColor(bInverted ? InvertedBlack : Unsel));
		Label->SetShadowOffset(bInverted ? FVector2D::ZeroVector : FVector2D(2.0f, 2.0f));
		Label->SetShadowColorAndOpacity(bInverted ? FLinearColor::Transparent : DropShadow);
	}
}

void UBackroomsStartMenuWidget::PlayFeedbackSound(float VolumeScale, float Pitch)
{
	if (!UIClickSound)
	{
		return;
	}
	if (USoundClass* SFXClass = LoadObject<USoundClass>(nullptr, TEXT("/Game/Sound/Mix/SC_SFX.SC_SFX")))
	{
		if (UIClickSound->SoundClassObject != SFXClass)
		{
			UIClickSound->SoundClassObject = SFXClass;
		}
	}
	UGameplayStatics::PlaySound2D(this, UIClickSound, VolumeScale, Pitch, 0.0f, nullptr, nullptr, true);
}

void UBackroomsStartMenuWidget::OnPlayClicked()
{
	PlayFeedbackSound(0.32f, 1.0f);
	OnPlayRequested.Broadcast();
}
void UBackroomsStartMenuWidget::OnPlayHovered()
{
	SetInvertedVisual(PlayBg, PlayText, true);
	SetInvertedVisual(SettingsBg, SettingsText, false);
	SetInvertedVisual(QuitBg, QuitText, false);
	PlayFeedbackSound(0.12f, 1.15f);
}
void UBackroomsStartMenuWidget::OnPlayUnhovered() { SetInvertedVisual(PlayBg, PlayText, true); }

void UBackroomsStartMenuWidget::OnSettingsClicked()
{
	PlayFeedbackSound(0.28f, 1.0f);
	ShowSettingsPanel(true);
}
void UBackroomsStartMenuWidget::OnSettingsHovered()
{
	SetInvertedVisual(PlayBg, PlayText, false);
	SetInvertedVisual(SettingsBg, SettingsText, true);
	SetInvertedVisual(QuitBg, QuitText, false);
	PlayFeedbackSound(0.12f, 1.15f);
}
void UBackroomsStartMenuWidget::OnSettingsUnhovered()
{
	SetInvertedVisual(SettingsBg, SettingsText, false);
	SetInvertedVisual(PlayBg, PlayText, true);
}

void UBackroomsStartMenuWidget::OnQuitClicked()
{
	PlayFeedbackSound(0.28f, 0.85f);
	OnQuitRequested.Broadcast();
}
void UBackroomsStartMenuWidget::OnQuitHovered()
{
	SetInvertedVisual(PlayBg, PlayText, false);
	SetInvertedVisual(SettingsBg, SettingsText, false);
	SetInvertedVisual(QuitBg, QuitText, true);
	PlayFeedbackSound(0.12f, 1.10f);
}
void UBackroomsStartMenuWidget::OnQuitUnhovered()
{
	SetInvertedVisual(QuitBg, QuitText, false);
	SetInvertedVisual(PlayBg, PlayText, true);
}

void UBackroomsStartMenuWidget::OnBackClicked()
{
	PlayFeedbackSound(0.25f, 0.92f);
	ShowSettingsPanel(false);
}
void UBackroomsStartMenuWidget::OnBackHovered() { SetInvertedVisual(BackBg, BackText, true); }
void UBackroomsStartMenuWidget::OnBackUnhovered() { SetInvertedVisual(BackBg, BackText, true); }

void UBackroomsStartMenuWidget::OnSFXSliderChanged(float Value)
{
	const float Clamped = FMath::Clamp(Value, 0.0f, 1.0f);
	RefreshMeterSteps(SFXStepBoxes, SFXStepBars, Clamped);
	if (bSuppressCallbacks)
	{
		return;
	}
	const int32 Step = FMath::RoundToInt(Clamped * NumSliderSegments);
	if (Step != LastSFXStep)
	{
		LastSFXStep = Step;
		PlayFeedbackSound(0.14f, 0.85f + Clamped * 0.35f);
	}
	OnSFXVolumeChanged.Broadcast(Clamped);
}

void UBackroomsStartMenuWidget::OnMusicSliderChanged(float Value)
{
	const float Clamped = FMath::Clamp(Value, 0.0f, 1.0f);
	RefreshMeterSteps(MusicStepBoxes, MusicStepBars, Clamped);
	if (bSuppressCallbacks)
	{
		return;
	}
	const int32 Step = FMath::RoundToInt(Clamped * NumSliderSegments);
	if (Step != LastMusicStep)
	{
		LastMusicStep = Step;
		PlayFeedbackSound(0.14f, 0.85f + Clamped * 0.35f);
	}
	OnMusicVolumeChanged.Broadcast(Clamped);
}

void UBackroomsStartMenuWidget::OnLowClicked() { CurrentGraphicsPreset = 0; RefreshGraphicsButtons(0); PlayFeedbackSound(0.25f, 0.95f); OnGraphicsPresetChanged.Broadcast(0); }
void UBackroomsStartMenuWidget::OnMedClicked() { CurrentGraphicsPreset = 1; RefreshGraphicsButtons(1); PlayFeedbackSound(0.25f, 1.00f); OnGraphicsPresetChanged.Broadcast(1); }
void UBackroomsStartMenuWidget::OnHighClicked() { CurrentGraphicsPreset = 2; RefreshGraphicsButtons(2); PlayFeedbackSound(0.25f, 1.05f); OnGraphicsPresetChanged.Broadcast(2); }
void UBackroomsStartMenuWidget::OnLowHovered() { HoveredGraphicsIndex = 0; RefreshGraphicsButtons(CurrentGraphicsPreset); }
void UBackroomsStartMenuWidget::OnMedHovered() { HoveredGraphicsIndex = 1; RefreshGraphicsButtons(CurrentGraphicsPreset); }
void UBackroomsStartMenuWidget::OnHighHovered() { HoveredGraphicsIndex = 2; RefreshGraphicsButtons(CurrentGraphicsPreset); }
void UBackroomsStartMenuWidget::OnGraphicsUnhovered() { HoveredGraphicsIndex = -1; RefreshGraphicsButtons(CurrentGraphicsPreset); }
