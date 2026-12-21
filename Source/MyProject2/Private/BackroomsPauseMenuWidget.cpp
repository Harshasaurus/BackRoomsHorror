#include "BackroomsPauseMenuWidget.h"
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
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"

namespace BackroomsVCRPalette
{
	FLinearColor Hex(uint8 R, uint8 G, uint8 B, float A = 1.0f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(R, G, B, 255));
		C.A = A;
		return C;
	}

	const FLinearColor PhosphorWhite = Hex(0xF0, 0xEE, 0xE6, 1.00f);
	const FLinearColor PhosphorMuted = Hex(0xC5, 0xC2, 0xB8, 0.92f);
	const FLinearColor BracketWhite = Hex(0xF0, 0xEE, 0xE6, 0.75f);
	const FLinearColor MeterDotColor = Hex(0xF0, 0xEE, 0xE6, 0.52f);
	const FLinearColor InvertedBlack = Hex(0x0A, 0x0A, 0x08, 1.00f);
	const FLinearColor BackdropDim(0.0f, 0.0f, 0.0f, 0.22f);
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

	void StyleOSDText(UTextBlock* Text, int32 Size, const FLinearColor& Color, int32 LetterSpacing = 60, bool bShadow = true)
	{
		if (!Text)
		{
			return;
		}
		Text->SetFont(MakeMonoFont(Size, LetterSpacing));
		Text->SetColorAndOpacity(FSlateColor(Color));
		if (bShadow)
		{
			Text->SetShadowOffset(FVector2D(2.0f, 2.0f));
			Text->SetShadowColorAndOpacity(DropShadow);
		}
		else
		{
			Text->SetShadowOffset(FVector2D::ZeroVector);
			Text->SetShadowColorAndOpacity(FLinearColor::Transparent);
		}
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

	FSlateBrush MakeInvisibleBrush()
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::NoDrawType;
		return Brush;
	}

	FButtonStyle MakeTransparentButtonStyle()
	{
		FButtonStyle Style;
		const FSlateBrush Empty = MakeInvisibleBrush();
		Style.SetNormal(Empty);
		Style.SetHovered(Empty);
		Style.SetPressed(Empty);
		Style.SetDisabled(Empty);
		Style.SetNormalPadding(FMargin(0.0f));
		Style.SetPressedPadding(FMargin(0.0f));
		return Style;
	}
}

UBackroomsPauseMenuWidget::UBackroomsPauseMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

TSharedRef<SWidget> UBackroomsPauseMenuWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	return Super::RebuildWidget();
}

void UBackroomsPauseMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	// Default VCR cursor highlight sits on RESUME when paused.
	bResumeDefaultInverted = true;
	HoveredGraphicsIndex = -1;
	SetInvertedItemVisual(ResumeBg, ResumeText, true);
	SetInvertedItemVisual(QuitBg, QuitText, false);
}

FReply UBackroomsPauseMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::P)
	{
		OnResumeClicked();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UBackroomsPauseMenuWidget::BuildDefaultLayout()
{
	using namespace BackroomsVCRPalette;

	SFXStepBoxes.Empty();
	SFXStepBars.Empty();
	MusicStepBoxes.Empty();
	MusicStepBars.Empty();
	GraphicsBtnBgs.Empty();
	GraphicsBtnTexts.Empty();
	GraphicsButtons.Empty();

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("PauseRoot"));
	WidgetTree->RootWidget = Root;

	// 1. Zero blur — light fullscreen dim RGBA(0, 0, 0, 0.22) so paused corridor + GPU CRT/VHS stay sharp behind OSD text.
	UBorder* Dim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PauseDim"));
	Dim->SetBrush(MakeSolidBrush(BackdropDim));
	Dim->SetBrushColor(FLinearColor::White);
	if (UCanvasPanelSlot* DimSlot = Root->AddChildToCanvas(Dim))
	{
		DimSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		DimSlot->SetOffsets(FMargin(0.0f));
	}

	// 2. Outer viewfinder L-corner brackets (phosphor white #F0EEE6, Alpha 0.75, 42 px arms, 2 px stroke)
	auto AddViewportBracket = [&](const TCHAR* Name, const FAnchors& Anchor, const FVector2D& Align, const FVector2D& Pos, const FVector2D& Size)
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
	AddViewportBracket(TEXT("VpTL_H"), FAnchors(0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(Inset, Inset), FVector2D(Arm, Thick));
	AddViewportBracket(TEXT("VpTL_V"), FAnchors(0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(Inset, Inset), FVector2D(Thick, Arm));
	AddViewportBracket(TEXT("VpTR_H"), FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-Inset, Inset), FVector2D(Arm, Thick));
	AddViewportBracket(TEXT("VpTR_V"), FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-Inset, Inset), FVector2D(Thick, Arm));
	AddViewportBracket(TEXT("VpBL_H"), FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(Inset, -Inset), FVector2D(Arm, Thick));
	AddViewportBracket(TEXT("VpBL_V"), FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(Inset, -Inset), FVector2D(Thick, Arm));
	AddViewportBracket(TEXT("VpBR_H"), FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-Inset, -Inset), FVector2D(Arm, Thick));
	AddViewportBracket(TEXT("VpBR_V"), FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-Inset, -Inset), FVector2D(Thick, Arm));

	// 3. Top-Left Header: raw blocky uppercase monospace II PAUSE (32 pt, (2,2) dark shadow)
	UTextBlock* Header = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PauseHeader"));
	Header->SetText(FText::FromString(TEXT("II  PAUSE")));
	StyleOSDText(Header, 32, PhosphorWhite, 150, true);
	Header->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* HSlot = Root->AddChildToCanvas(Header))
	{
		HSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		HSlot->SetPosition(FVector2D(46.0f, 40.0f));
		HSlot->SetAutoSize(true);
	}

	// 4. Left-aligned borderless VCR menu list (~9% left margin, vertically centered)
	UVerticalBox* MenuList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VCRMenuList"));
	if (UCanvasPanelSlot* MSlot = Root->AddChildToCanvas(MenuList))
	{
		MSlot->SetAnchors(FAnchors(0.09f, 0.5f));
		MSlot->SetAlignment(FVector2D(0.0f, 0.5f));
		MSlot->SetPosition(FVector2D::ZeroVector);
		MSlot->SetAutoSize(true);
	}

	auto AddInvertedButtonRow = [&](const TCHAR* NamePrefix, const TCHAR* LabelStr, TObjectPtr<UBorder>& OutBg, TObjectPtr<UTextBlock>& OutTxt, TObjectPtr<UButton>& OutBtn, bool bDefaultInverted, float BottomPad)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UVerticalBoxSlot* RSlot = MenuList->AddChildToVerticalBox(Row))
		{
			RSlot->SetHorizontalAlignment(HAlign_Left);
			RSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, BottomPad));
		}

		OutBg = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *FString::Printf(TEXT("%sBg"), NamePrefix));
		OutBg->SetBrush(MakeSolidBrush(bDefaultInverted ? PhosphorWhite : FLinearColor::Transparent));
		OutBg->SetBrushColor(FLinearColor::White);
		OutBg->SetPadding(FMargin(12.0f, 8.0f));

		OutBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), *FString::Printf(TEXT("%sButton"), NamePrefix));
		OutBtn->SetStyle(MakeTransparentButtonStyle());

		OutTxt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("%sLabel"), NamePrefix));
		OutTxt->SetText(FText::FromString(LabelStr));
		StyleOSDText(OutTxt, 25, bDefaultInverted ? InvertedBlack : PhosphorWhite, 140, !bDefaultInverted);
		OutBtn->SetContent(OutTxt);
		OutBg->SetContent(OutBtn);
		Row->AddChildToHorizontalBox(OutBg);
	};

	// Row 1: RESUME (starts inverted phosphor-white block with black text)
	AddInvertedButtonRow(TEXT("Resume"), TEXT("RESUME"), ResumeBg, ResumeText, ResumeButton, true, 26.0f);
	ResumeButton->OnClicked.AddDynamic(this, &UBackroomsPauseMenuWidget::OnResumeClicked);
	ResumeButton->OnHovered.AddDynamic(this, &UBackroomsPauseMenuWidget::OnResumeHovered);
	ResumeButton->OnUnhovered.AddDynamic(this, &UBackroomsPauseMenuWidget::OnResumeUnhovered);

	// Helper to build a raw 16-step VCR tick/dot meter (||||||||........) with invisible USlider overlay
	auto AddVCRMeterRow = [&](const TCHAR* NamePrefix, const TCHAR* LabelStr, TArray<TObjectPtr<USizeBox>>& OutBoxes, TArray<TObjectPtr<UBorder>>& OutBars, TObjectPtr<USlider>& OutSlider, float BottomPad)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UVerticalBoxSlot* RSlot = MenuList->AddChildToVerticalBox(Row))
		{
			RSlot->SetHorizontalAlignment(HAlign_Left);
			RSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, BottomPad));
		}

		// Fixed left label column aligned with GRAPHICS
		USizeBox* LblCol = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		LblCol->SetWidthOverride(LabelColumnWidth);
		UTextBlock* Lbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("%sLabel"), NamePrefix));
		Lbl->SetText(FText::FromString(LabelStr));
		StyleOSDText(Lbl, 24, PhosphorWhite, 130, true);
		Lbl->SetMargin(FMargin(12.0f, 0.0f, 0.0f, 0.0f));
		LblCol->AddChild(Lbl);
		if (UHorizontalBoxSlot* LS = Row->AddChildToHorizontalBox(LblCol))
		{
			LS->SetVerticalAlignment(VAlign_Center);
		}

		// Right column: 16-step tick/dot visual overlaid by transparent USlider
		const float MeterWidth = MeterStepPitch * static_cast<float>(NumSliderSegments);
		USizeBox* MeterArea = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		MeterArea->SetWidthOverride(MeterWidth);
		MeterArea->SetHeightOverride(28.0f);

		UOverlay* MeterOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		MeterArea->AddChild(MeterOverlay);

		UHorizontalBox* StepRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		StepRow->SetVisibility(ESlateVisibility::HitTestInvisible);
		for (int32 i = 0; i < NumSliderSegments; ++i)
		{
			USizeBox* Cell = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			Cell->SetWidthOverride(MeterStepPitch);
			Cell->SetHeightOverride(28.0f);

			UOverlay* CellCenter = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
			Cell->AddChild(CellCenter);

			USizeBox* GlyphBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			GlyphBox->SetWidthOverride(MeterTickWidth);
			GlyphBox->SetHeightOverride(MeterTickHeight);

			UBorder* Bar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			Bar->SetBrush(MakeSolidBrush(PhosphorWhite));
			Bar->SetBrushColor(FLinearColor::White);
			GlyphBox->AddChild(Bar);

			if (UOverlaySlot* GS = CellCenter->AddChildToOverlay(GlyphBox))
			{
				GS->SetHorizontalAlignment(HAlign_Center);
				GS->SetVerticalAlignment(VAlign_Center);
			}

			StepRow->AddChildToHorizontalBox(Cell);
			OutBoxes.Add(GlyphBox);
			OutBars.Add(Bar);
		}
		if (UOverlaySlot* SOverlay = MeterOverlay->AddChildToOverlay(StepRow))
		{
			SOverlay->SetHorizontalAlignment(HAlign_Fill);
			SOverlay->SetVerticalAlignment(VAlign_Fill);
		}

		OutSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), *FString::Printf(TEXT("%sSlider"), NamePrefix));
		FSliderStyle SliderStyle = OutSlider->GetWidgetStyle();
		const FSlateBrush Invisible = MakeInvisibleBrush();
		SliderStyle.SetNormalBarImage(Invisible);
		SliderStyle.SetHoveredBarImage(Invisible);
		SliderStyle.SetDisabledBarImage(Invisible);
		SliderStyle.SetNormalThumbImage(Invisible);
		SliderStyle.SetHoveredThumbImage(Invisible);
		SliderStyle.SetDisabledThumbImage(Invisible);
		SliderStyle.SetBarThickness(28.0f);
		OutSlider->SetWidgetStyle(SliderStyle);
		OutSlider->SetMinValue(0.0f);
		OutSlider->SetMaxValue(1.0f);
		OutSlider->SetStepSize(1.0f / static_cast<float>(NumSliderSegments));
		OutSlider->MouseUsesStep = false;
		OutSlider->IsFocusable = true;
		OutSlider->SetValue(1.0f);
		if (UOverlaySlot* SlSlot = MeterOverlay->AddChildToOverlay(OutSlider))
		{
			SlSlot->SetHorizontalAlignment(HAlign_Fill);
			SlSlot->SetVerticalAlignment(VAlign_Fill);
		}

		if (UHorizontalBoxSlot* MS = Row->AddChildToHorizontalBox(MeterArea))
		{
			MS->SetVerticalAlignment(VAlign_Center);
		}
	};

	// Row 2: SFX 16-step retro meter
	AddVCRMeterRow(TEXT("SFX"), TEXT("SFX"), SFXStepBoxes, SFXStepBars, SFXSlider, 22.0f);
	SFXSlider->OnValueChanged.AddDynamic(this, &UBackroomsPauseMenuWidget::OnSFXSliderValueChanged);

	// Row 3: MUSIC 16-step retro meter
	AddVCRMeterRow(TEXT("Music"), TEXT("MUSIC"), MusicStepBoxes, MusicStepBars, MusicSlider, 24.0f);
	MusicSlider->OnValueChanged.AddDynamic(this, &UBackroomsPauseMenuWidget::OnMusicSliderValueChanged);

	// Row 4: GRAPHICS — inline LOW   MEDIUM   HIGH (active = inverted solid phosphor-white block + black text)
	UHorizontalBox* GfxRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("GraphicsRow"));
	if (UVerticalBoxSlot* GSlot = MenuList->AddChildToVerticalBox(GfxRow))
	{
		GSlot->SetHorizontalAlignment(HAlign_Left);
		GSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 30.0f));
	}

	USizeBox* GfxLblCol = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	GfxLblCol->SetWidthOverride(LabelColumnWidth);
	UTextBlock* GfxLbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("GraphicsLabel"));
	GfxLbl->SetText(FText::FromString(TEXT("GRAPHICS")));
	StyleOSDText(GfxLbl, 24, PhosphorWhite, 130, true);
	GfxLbl->SetMargin(FMargin(12.0f, 0.0f, 0.0f, 0.0f));
	GfxLblCol->AddChild(GfxLbl);
	if (UHorizontalBoxSlot* GLSlot = GfxRow->AddChildToHorizontalBox(GfxLblCol))
	{
		GLSlot->SetVerticalAlignment(VAlign_Center);
	}

	const TCHAR* PresetLabels[3] = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH") };
	for (int32 i = 0; i < 3; ++i)
	{
		UBorder* Bg = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *FString::Printf(TEXT("GfxBg%d"), i));
		Bg->SetBrush(MakeSolidBrush(FLinearColor::Transparent));
		Bg->SetBrushColor(FLinearColor::White);
		Bg->SetPadding(FMargin(10.0f, 6.0f));

		UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), *FString::Printf(TEXT("GfxBtn%d"), i));
		Btn->SetStyle(MakeTransparentButtonStyle());

		UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("GfxTxt%d"), i));
		Txt->SetText(FText::FromString(PresetLabels[i]));
		StyleOSDText(Txt, 22, PhosphorMuted, 120, true);
		Btn->SetContent(Txt);
		Bg->SetContent(Btn);

		if (UHorizontalBoxSlot* GS = GfxRow->AddChildToHorizontalBox(Bg))
		{
			GS->SetVerticalAlignment(VAlign_Center);
			GS->SetPadding(FMargin(0.0f, 0.0f, (i < 2) ? 24.0f : 0.0f, 0.0f));
		}

		GraphicsBtnBgs.Add(Bg);
		GraphicsBtnTexts.Add(Txt);
		GraphicsButtons.Add(Btn);
	}

	GraphicsButtons[0]->OnClicked.AddDynamic(this, &UBackroomsPauseMenuWidget::OnGraphicsLowClicked);
	GraphicsButtons[1]->OnClicked.AddDynamic(this, &UBackroomsPauseMenuWidget::OnGraphicsMediumClicked);
	GraphicsButtons[2]->OnClicked.AddDynamic(this, &UBackroomsPauseMenuWidget::OnGraphicsHighClicked);
	GraphicsButtons[0]->OnHovered.AddDynamic(this, &UBackroomsPauseMenuWidget::OnGraphicsLowHovered);
	GraphicsButtons[1]->OnHovered.AddDynamic(this, &UBackroomsPauseMenuWidget::OnGraphicsMediumHovered);
	GraphicsButtons[2]->OnHovered.AddDynamic(this, &UBackroomsPauseMenuWidget::OnGraphicsHighHovered);
	GraphicsButtons[0]->OnUnhovered.AddDynamic(this, &UBackroomsPauseMenuWidget::OnGraphicsAnyUnhovered);
	GraphicsButtons[1]->OnUnhovered.AddDynamic(this, &UBackroomsPauseMenuWidget::OnGraphicsAnyUnhovered);
	GraphicsButtons[2]->OnUnhovered.AddDynamic(this, &UBackroomsPauseMenuWidget::OnGraphicsAnyUnhovered);

	// Row 5: QUIT (plain phosphor white; flips to solid inverted block on hover)
	AddInvertedButtonRow(TEXT("Quit"), TEXT("QUIT"), QuitBg, QuitText, QuitButton, false, 0.0f);
	QuitButton->OnClicked.AddDynamic(this, &UBackroomsPauseMenuWidget::OnQuitClicked);
	QuitButton->OnHovered.AddDynamic(this, &UBackroomsPauseMenuWidget::OnQuitHovered);
	QuitButton->OnUnhovered.AddDynamic(this, &UBackroomsPauseMenuWidget::OnQuitUnhovered);

	RefreshGraphicsButtons(CurrentGraphicsPreset);
}

void UBackroomsPauseMenuWidget::SyncState(float SFXVolume, float MusicVolume, int32 GraphicsPresetIndex)
{
	bSuppressCallbacks = true;

	const float ClampedSFX = FMath::Clamp(SFXVolume, 0.0f, 1.0f);
	const float ClampedMusic = FMath::Clamp(MusicVolume, 0.0f, 1.0f);
	LastSFXStep = FMath::RoundToInt(ClampedSFX * static_cast<float>(NumSliderSegments));
	LastMusicStep = FMath::RoundToInt(ClampedMusic * static_cast<float>(NumSliderSegments));

	const float QuantSFX = static_cast<float>(LastSFXStep) / static_cast<float>(NumSliderSegments);
	const float QuantMusic = static_cast<float>(LastMusicStep) / static_cast<float>(NumSliderSegments);

	if (SFXSlider)
	{
		SFXSlider->SetValue(QuantSFX);
	}
	if (MusicSlider)
	{
		MusicSlider->SetValue(QuantMusic);
	}

	RefreshMeterSteps(SFXStepBoxes, SFXStepBars, QuantSFX);
	RefreshMeterSteps(MusicStepBoxes, MusicStepBars, QuantMusic);

	CurrentGraphicsPreset = FMath::Clamp(GraphicsPresetIndex, 0, 2);
	HoveredGraphicsIndex = -1;
	RefreshGraphicsButtons(CurrentGraphicsPreset);

	bResumeDefaultInverted = true;
	SetInvertedItemVisual(ResumeBg, ResumeText, true);
	SetInvertedItemVisual(QuitBg, QuitText, false);

	bSuppressCallbacks = false;
}

void UBackroomsPauseMenuWidget::RefreshMeterSteps(const TArray<TObjectPtr<USizeBox>>& StepBoxes, const TArray<TObjectPtr<UBorder>>& StepBars, float Volume01)
{
	using namespace BackroomsVCRPalette;

	const int32 FilledCount = FMath::Clamp(FMath::RoundToInt(Volume01 * static_cast<float>(NumSliderSegments)), 0, NumSliderSegments);
	const int32 Count = FMath::Min(StepBoxes.Num(), StepBars.Num());
	for (int32 i = 0; i < Count; ++i)
	{
		const bool bFilled = (i < FilledCount);
		if (StepBoxes[i])
		{
			StepBoxes[i]->SetWidthOverride(bFilled ? MeterTickWidth : MeterDotSize);
			StepBoxes[i]->SetHeightOverride(bFilled ? MeterTickHeight : MeterDotSize);
		}
		if (StepBars[i])
		{
			StepBars[i]->SetBrush(MakeSolidBrush(bFilled ? PhosphorWhite : MeterDotColor));
			StepBars[i]->SetBrushColor(FLinearColor::White);
		}
	}
}

void UBackroomsPauseMenuWidget::SetInvertedItemVisual(UBorder* BgBorder, UTextBlock* Label, bool bInverted, bool bMutedWhenUnselected)
{
	using namespace BackroomsVCRPalette;

	if (BgBorder)
	{
		BgBorder->SetBrush(MakeSolidBrush(bInverted ? PhosphorWhite : FLinearColor::Transparent));
		BgBorder->SetBrushColor(FLinearColor::White);
	}
	if (Label)
	{
		if (bInverted)
		{
			Label->SetColorAndOpacity(FSlateColor(InvertedBlack));
			Label->SetShadowOffset(FVector2D::ZeroVector);
			Label->SetShadowColorAndOpacity(FLinearColor::Transparent);
		}
		else
		{
			Label->SetColorAndOpacity(FSlateColor(bMutedWhenUnselected ? PhosphorMuted : PhosphorWhite));
			Label->SetShadowOffset(FVector2D(2.0f, 2.0f));
			Label->SetShadowColorAndOpacity(DropShadow);
		}
	}
}

void UBackroomsPauseMenuWidget::RefreshGraphicsButtons(int32 ActivePreset)
{
	for (int32 i = 0; i < 3; ++i)
	{
		const bool bActive = (i == ActivePreset);
		const bool bHovered = (i == HoveredGraphicsIndex);
		UBorder* Bg = GraphicsBtnBgs.IsValidIndex(i) ? GraphicsBtnBgs[i].Get() : nullptr;
		UTextBlock* Txt = GraphicsBtnTexts.IsValidIndex(i) ? GraphicsBtnTexts[i].Get() : nullptr;
		SetInvertedItemVisual(Bg, Txt, bActive, !bHovered);
	}
}

void UBackroomsPauseMenuWidget::PlayUIFeedbackSound(float VolumeScale, float Pitch)
{
	if (UIClickSound)
	{
		UGameplayStatics::PlaySound2D(this, UIClickSound, VolumeScale, Pitch, 0.0f, nullptr, nullptr, true);
	}
}

void UBackroomsPauseMenuWidget::OnResumeClicked()
{
	PlayUIFeedbackSound(0.24f, 1.05f);
	OnResumeRequested.Broadcast();
}

void UBackroomsPauseMenuWidget::OnResumeHovered()
{
	bResumeDefaultInverted = true;
	SetInvertedItemVisual(ResumeBg, ResumeText, true);
}

void UBackroomsPauseMenuWidget::OnResumeUnhovered()
{
	bResumeDefaultInverted = false;
	SetInvertedItemVisual(ResumeBg, ResumeText, false);
}

void UBackroomsPauseMenuWidget::OnQuitClicked()
{
	PlayUIFeedbackSound(0.24f, 0.85f);
	OnQuitRequested.Broadcast();
}

void UBackroomsPauseMenuWidget::OnQuitHovered()
{
	SetInvertedItemVisual(QuitBg, QuitText, true);
	SetInvertedItemVisual(ResumeBg, ResumeText, false);
}

void UBackroomsPauseMenuWidget::OnQuitUnhovered()
{
	SetInvertedItemVisual(QuitBg, QuitText, false);
	if (bResumeDefaultInverted)
	{
		SetInvertedItemVisual(ResumeBg, ResumeText, true);
	}
}

void UBackroomsPauseMenuWidget::OnSFXSliderValueChanged(float Value)
{
	if (bSuppressCallbacks)
	{
		return;
	}
	const int32 Step = FMath::Clamp(FMath::RoundToInt(Value * static_cast<float>(NumSliderSegments)), 0, NumSliderSegments);
	const float Quant = static_cast<float>(Step) / static_cast<float>(NumSliderSegments);
	RefreshMeterSteps(SFXStepBoxes, SFXStepBars, Quant);
	if (Step != LastSFXStep)
	{
		LastSFXStep = Step;
		OnSFXVolumeChanged.Broadcast(Quant);
		PlayUIFeedbackSound(0.18f, 0.90f + Quant * 0.30f);
	}
}

void UBackroomsPauseMenuWidget::OnMusicSliderValueChanged(float Value)
{
	if (bSuppressCallbacks)
	{
		return;
	}
	const int32 Step = FMath::Clamp(FMath::RoundToInt(Value * static_cast<float>(NumSliderSegments)), 0, NumSliderSegments);
	const float Quant = static_cast<float>(Step) / static_cast<float>(NumSliderSegments);
	RefreshMeterSteps(MusicStepBoxes, MusicStepBars, Quant);
	if (Step != LastMusicStep)
	{
		LastMusicStep = Step;
		OnMusicVolumeChanged.Broadcast(Quant);
		PlayUIFeedbackSound(0.15f, 0.88f + Quant * 0.25f);
	}
}

void UBackroomsPauseMenuWidget::OnGraphicsLowClicked()
{
	CurrentGraphicsPreset = 0;
	RefreshGraphicsButtons(CurrentGraphicsPreset);
	PlayUIFeedbackSound(0.22f, 0.92f);
	OnGraphicsPresetChanged.Broadcast(0);
}

void UBackroomsPauseMenuWidget::OnGraphicsMediumClicked()
{
	CurrentGraphicsPreset = 1;
	RefreshGraphicsButtons(CurrentGraphicsPreset);
	PlayUIFeedbackSound(0.22f, 1.00f);
	OnGraphicsPresetChanged.Broadcast(1);
}

void UBackroomsPauseMenuWidget::OnGraphicsHighClicked()
{
	CurrentGraphicsPreset = 2;
	RefreshGraphicsButtons(CurrentGraphicsPreset);
	PlayUIFeedbackSound(0.22f, 1.10f);
	OnGraphicsPresetChanged.Broadcast(2);
}

void UBackroomsPauseMenuWidget::OnGraphicsLowHovered()
{
	HoveredGraphicsIndex = 0;
	RefreshGraphicsButtons(CurrentGraphicsPreset);
	SetInvertedItemVisual(ResumeBg, ResumeText, false);
}

void UBackroomsPauseMenuWidget::OnGraphicsMediumHovered()
{
	HoveredGraphicsIndex = 1;
	RefreshGraphicsButtons(CurrentGraphicsPreset);
	SetInvertedItemVisual(ResumeBg, ResumeText, false);
}

void UBackroomsPauseMenuWidget::OnGraphicsHighHovered()
{
	HoveredGraphicsIndex = 2;
	RefreshGraphicsButtons(CurrentGraphicsPreset);
	SetInvertedItemVisual(ResumeBg, ResumeText, false);
}

void UBackroomsPauseMenuWidget::OnGraphicsAnyUnhovered()
{
	HoveredGraphicsIndex = -1;
	RefreshGraphicsButtons(CurrentGraphicsPreset);
	if (bResumeDefaultInverted)
	{
		SetInvertedItemVisual(ResumeBg, ResumeText, true);
	}
}
