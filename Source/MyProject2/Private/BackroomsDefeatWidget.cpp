#include "BackroomsDefeatWidget.h"
#include "BackroomsGameInstance.h"
#include "BackroomsUIStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"

namespace DefeatVCR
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
	const FLinearColor DriedCrimson = Hex(0x9E, 0x2A, 0x2B, 1.00f);
	const FLinearColor InvertedBlack = Hex(0x0A, 0x0A, 0x08, 1.00f);
	const FLinearColor DropShadow(0.0f, 0.0f, 0.0f, 0.85f);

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

	FButtonStyle MakeTransparentButtonStyle()
	{
		FSlateBrush Empty;
		Empty.DrawAs = ESlateBrushDrawType::NoDrawType;
		FButtonStyle Style;
		Style.SetNormal(Empty);
		Style.SetHovered(Empty);
		Style.SetPressed(Empty);
		Style.SetDisabled(Empty);
		Style.SetNormalPadding(FMargin(0.0f));
		Style.SetPressedPadding(FMargin(0.0f));
		return Style;
	}
}

UBackroomsDefeatWidget::UBackroomsDefeatWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

TSharedRef<SWidget> UBackroomsDefeatWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	return Super::RebuildWidget();
}

void UBackroomsDefeatWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	SetInvertedVisual(RestartBg, RestartText, true);
	SetInvertedVisual(QuitBg, QuitText, false);
	SetRunStats(CachedElapsedSeconds, CachedPlacedCount, CachedTotalCount);
}

FReply UBackroomsDefeatWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Enter)
	{
		OnRestartClicked();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UBackroomsDefeatWidget::BuildDefaultLayout()
{
	using namespace DefeatVCR;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("DefeatRoot"));
	WidgetTree->RootWidget = Root;

	// 100% transparent background (zero fill, zero blur) so live GPU dead-tape static snow stays fully visible behind text.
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
	AddBracket(TEXT("DfTL_H"), FAnchors(0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(Inset, Inset), FVector2D(Arm, Thick));
	AddBracket(TEXT("DfTL_V"), FAnchors(0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(Inset, Inset), FVector2D(Thick, Arm));
	AddBracket(TEXT("DfTR_H"), FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-Inset, Inset), FVector2D(Arm, Thick));
	AddBracket(TEXT("DfTR_V"), FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-Inset, Inset), FVector2D(Thick, Arm));
	AddBracket(TEXT("DfBL_H"), FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(Inset, -Inset), FVector2D(Arm, Thick));
	AddBracket(TEXT("DfBL_V"), FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(Inset, -Inset), FVector2D(Thick, Arm));
	AddBracket(TEXT("DfBR_H"), FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-Inset, -Inset), FVector2D(Arm, Thick));
	AddBracket(TEXT("DfBR_V"), FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-Inset, -Inset), FVector2D(Thick, Arm));

	// Top-left "NO SIGNAL" in muted dried crimson (#9E2A2B)
	UTextBlock* TopLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("NoSignalHeader"));
	TopLabel->SetText(FText::FromString(TEXT("NO SIGNAL")));
	StyleText(TopLabel, 28, DriedCrimson, 150, true);
	TopLabel->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* HSlot = Root->AddChildToCanvas(TopLabel))
	{
		HSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		HSlot->SetPosition(FVector2D(56.0f, 48.0f));
		HSlot->SetAutoSize(true);
	}

	// Left-aligned vertical block (~9% left margin, vertically centered)
	UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DefeatColumn"));
	if (UCanvasPanelSlot* CSlot = Root->AddChildToCanvas(Col))
	{
		CSlot->SetAnchors(FAnchors(0.09f, 0.5f));
		CSlot->SetAlignment(FVector2D(0.0f, 0.5f));
		CSlot->SetAutoSize(true);
	}

	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DefeatTitle"));
	Title->SetText(FText::FromString(TEXT("SIGNAL LOST")));
	StyleText(Title, 46, PhosphorWhite, 80, true);
	if (UVerticalBoxSlot* TSlot = Col->AddChildToVerticalBox(Title))
	{
		TSlot->SetHorizontalAlignment(HAlign_Left);
		TSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 18.0f));
	}

	TimeStatText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TimeStatText"));
	TimeStatText->SetText(FText::FromString(TEXT("TIME   00:00")));
	StyleText(TimeStatText, 16, PhosphorMuted, 130, true);
	if (UVerticalBoxSlot* TmSlot = Col->AddChildToVerticalBox(TimeStatText))
	{
		TmSlot->SetHorizontalAlignment(HAlign_Left);
		TmSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	}

	FrameStatText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("FrameStatText"));
	FrameStatText->SetText(FText::FromString(TEXT("FRAME  0 / 4")));
	StyleText(FrameStatText, 16, PhosphorMuted, 130, true);
	if (UVerticalBoxSlot* FrSlot = Col->AddChildToVerticalBox(FrameStatText))
	{
		FrSlot->SetHorizontalAlignment(HAlign_Left);
		FrSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 34.0f));
	}

	auto AddBtn = [&](const TCHAR* Prefix, const TCHAR* Label, TObjectPtr<UBorder>& OutBg, TObjectPtr<UTextBlock>& OutTxt, TObjectPtr<UButton>& OutBtn, bool bDefaultInverted, float BottomPad)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UVerticalBoxSlot* RSlot = Col->AddChildToVerticalBox(Row))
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

	AddBtn(TEXT("Restart"), TEXT("RESTART"), RestartBg, RestartText, RestartButton, true, 18.0f);
	RestartButton->OnClicked.AddDynamic(this, &UBackroomsDefeatWidget::OnRestartClicked);
	RestartButton->OnHovered.AddDynamic(this, &UBackroomsDefeatWidget::OnRestartHovered);
	RestartButton->OnUnhovered.AddDynamic(this, &UBackroomsDefeatWidget::OnRestartUnhovered);

	AddBtn(TEXT("DefeatQuit"), TEXT("QUIT"), QuitBg, QuitText, QuitButton, false, 0.0f);
	QuitButton->OnClicked.AddDynamic(this, &UBackroomsDefeatWidget::OnQuitClicked);
	QuitButton->OnHovered.AddDynamic(this, &UBackroomsDefeatWidget::OnQuitHovered);
	QuitButton->OnUnhovered.AddDynamic(this, &UBackroomsDefeatWidget::OnQuitUnhovered);
}

void UBackroomsDefeatWidget::SetRunStats(float ElapsedSeconds, int32 PlacedCount, int32 TotalCount)
{
	CachedElapsedSeconds = ElapsedSeconds;
	CachedPlacedCount = PlacedCount;
	CachedTotalCount = FMath::Max(1, TotalCount);

	const int32 TotalSec = FMath::Max(0, FMath::FloorToInt(CachedElapsedSeconds));
	const int32 Mins = TotalSec / 60;
	const int32 Secs = TotalSec % 60;
	if (TimeStatText)
	{
		TimeStatText->SetText(FText::FromString(FString::Printf(TEXT("TIME   %02d:%02d"), Mins, Secs)));
	}
	if (FrameStatText)
	{
		FrameStatText->SetText(FText::FromString(FString::Printf(TEXT("FRAME  %d / %d"), CachedPlacedCount, CachedTotalCount)));
	}
}

void UBackroomsDefeatWidget::SetInvertedVisual(UBorder* Bg, UTextBlock* Label, bool bInverted)
{
	using namespace DefeatVCR;
	if (Bg)
	{
		Bg->SetBrush(MakeSolidBrush(bInverted ? PhosphorWhite : FLinearColor::Transparent));
		Bg->SetBrushColor(FLinearColor::White);
	}
	if (Label)
	{
		Label->SetColorAndOpacity(FSlateColor(bInverted ? InvertedBlack : PhosphorWhite));
		Label->SetShadowOffset(bInverted ? FVector2D::ZeroVector : FVector2D(2.0f, 2.0f));
		Label->SetShadowColorAndOpacity(bInverted ? FLinearColor::Transparent : DropShadow);
	}
}

void UBackroomsDefeatWidget::PlayFeedbackSound(float VolumeScale, float Pitch)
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

void UBackroomsDefeatWidget::OnRestartClicked()
{
	PlayFeedbackSound(0.30f, 1.0f);
	if (UBackroomsGameInstance* GI = Cast<UBackroomsGameInstance>(GetGameInstance()))
	{
		GI->RequestSkipStartMenuOnce();
	}
	UGameplayStatics::SetGamePaused(this, false);
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->bShowMouseCursor = false;
		FInputModeGameOnly Mode;
		PC->SetInputMode(Mode);
	}
	const FString LevelName = UGameplayStatics::GetCurrentLevelName(this, true);
	UGameplayStatics::OpenLevel(this, LevelName.IsEmpty() ? FName(TEXT("Backrooms")) : FName(*LevelName));
}

void UBackroomsDefeatWidget::OnRestartHovered()
{
	SetInvertedVisual(RestartBg, RestartText, true);
	SetInvertedVisual(QuitBg, QuitText, false);
	PlayFeedbackSound(0.12f, 1.15f);
}
void UBackroomsDefeatWidget::OnRestartUnhovered() { SetInvertedVisual(RestartBg, RestartText, true); }

void UBackroomsDefeatWidget::OnQuitClicked()
{
	PlayFeedbackSound(0.28f, 0.85f);
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}
void UBackroomsDefeatWidget::OnQuitHovered()
{
	SetInvertedVisual(RestartBg, RestartText, false);
	SetInvertedVisual(QuitBg, QuitText, true);
	PlayFeedbackSound(0.12f, 1.10f);
}
void UBackroomsDefeatWidget::OnQuitUnhovered()
{
	SetInvertedVisual(QuitBg, QuitText, false);
	SetInvertedVisual(RestartBg, RestartText, true);
}
